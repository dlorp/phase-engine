/*
 * MIT License
 *
 * Copyright (c) 2026 dlorp
 *
 * Host Unit Test Suite: lib/motion/motion_gait.c
 * Verifies:
 *   1. Integer isqrt32 & atan2_deg (< 1 deg error across quadrants)
 *   2. van Hees HDCZA 5s arm-angle Sustained Inactivity Bout (SIB >= 5 min) at 1.6 Hz FIFO
 *   3. Persistence-gated walking bout & bounded step estimation at 25 Hz FIFO (120 spm)
 *   4. False-positive rejection on desk typing / irregular gestures (0 committed steps!)
 *   5. Adaptive auto-downshift after 45s stillness
 *   6. 7-day history rollup & CRC-8 integrity
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <assert.h>
#include "motion_gait.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static void test_integer_math(void) {
    assert(motion_isqrt32(0) == 0);
    assert(motion_isqrt32(1024u * 1024u) == 1024u);
    assert(motion_isqrt32(1000000u) == 1000u);

    for (int deg = -85; deg <= 85; deg += 5) {
        double rad = deg * M_PI / 180.0;
        int32_t y = (int32_t)llround(sin(rad) * 1024.0);
        int32_t x = (int32_t)llround(cos(rad) * 1024.0);
        int16_t est = motion_atan2_deg(y, x);
        assert(abs(est - deg) <= 1);
    }
    printf("[PASS] test_integer_math\n");
}

static void test_hdcza_sib_at_1_6hz(void) {
    motion_gait_state_t st;
    motion_gait_init(&st);

    // 6 minutes at 1.6 Hz (~576 samples = 19 FIFO drains of 30 samples) flat motionless
    motion_sample_t batch[30];
    for (int i = 0; i < 30; i++) {
        batch[i].x = (int16_t)(0 << 4);
        batch[i].y = (int16_t)(100 << 4);
        batch[i].z = (int16_t)(1019 << 4);
    }
    for (int b = 0; b < 20; b++) {
        motion_gait_process_batch(&st, batch, 30, MOTION_ODR_IDLE_1_6HZ);
    }
    assert(motion_gait_is_resting_sib(&st));
    assert(!st.want_high_rate);

    // Postural roll of 30 degrees breaks SIB cleanly
    for (int i = 0; i < 30; i++) {
        batch[i].x = (int16_t)(512 << 4);
        batch[i].y = (int16_t)(0 << 4);
        batch[i].z = (int16_t)(886 << 4);
    }
    motion_gait_process_batch(&st, batch, 30, MOTION_ODR_IDLE_1_6HZ);
    assert(!motion_gait_is_resting_sib(&st));
    printf("[PASS] test_hdcza_sib_at_1_6hz\n");
}

static void test_walking_bout_and_typing_rejection(void) {
    motion_gait_state_t st;
    motion_gait_init(&st);
    motion_gait_on_wakeup(&st);
    assert(st.want_high_rate);

    // 1. 30 seconds of desk typing & irregular wrist gestures at 25 Hz (750 samples)
    //    Should commit ZERO steps and ZERO walking bout minutes!
    motion_sample_t batch[25];
    uint32_t lcg = 12345u;
    for (int sec = 0; sec < 30; sec++) {
        for (int i = 0; i < 25; i++) {
            lcg = lcg * 1664525u + 1013904223u;
            int16_t jitter = (int16_t)((int32_t)((lcg >> 24) % 90u) - 45);
            // Inject occasional random non-periodic spike (mouse/cup reach)
            if ((sec % 5 == 0) && i == 7) jitter += 260;
            batch[i].x = (int16_t)(jitter << 4);
            batch[i].y = (int16_t)((jitter / 2) << 4);
            batch[i].z = (int16_t)((1024 + jitter) << 4);
        }
        motion_gait_process_batch(&st, batch, 25, MOTION_ODR_ACTIVE_25HZ);
    }
    assert(motion_gait_get_steps(&st) == 0u);
    assert(motion_gait_get_bout_minutes(&st) == 0u);

    // 2. 60 seconds of steady walking at 2.0 Hz (120 steps/min = 120 steps, 1 bout min)
    for (int sec = 0; sec < 60; sec++) {
        for (int i = 0; i < 25; i++) {
            double t = (double)(sec * 25 + i) / 25.0;
            int32_t dyn = (int32_t)llround(260.0 * sin(2.0 * M_PI * 2.0 * t));
            int32_t az = 1024 + dyn;
            batch[i].x = (int16_t)(0);
            batch[i].y = (int16_t)(0);
            batch[i].z = (int16_t)(az << 4);
        }
        motion_gait_process_batch(&st, batch, 25, MOTION_ODR_ACTIVE_25HZ);
    }
    uint32_t steps = motion_gait_get_steps(&st);
    uint8_t cad = motion_gait_get_cadence(&st);
    uint16_t bmin = motion_gait_get_bout_minutes(&st);
    printf("  steady 60s @ 120 spm -> steps=%lu, cadence=%u spm, bout_sec=%u (%u min)\n",
           (unsigned long)steps, (unsigned)cad, (unsigned)st.bout_seconds_today, (unsigned)bmin);
    assert(steps >= 110u && steps <= 125u);
    assert(cad >= 110u && cad <= 130u);
    assert(st.bout_seconds_today >= 55u);
    assert(st.want_high_rate);

    // 3. 50 seconds of stillness -> auto-downshift back to 1.6 Hz!
    for (int i = 0; i < 25; i++) {
        batch[i].x = 0;
        batch[i].y = 0;
        batch[i].z = (int16_t)(1024 << 4);
    }
    for (int sec = 0; sec < 50; sec++) {
        motion_gait_process_batch(&st, batch, 25, MOTION_ODR_ACTIVE_25HZ);
    }
    assert(!st.want_high_rate);
    assert(motion_gait_get_cadence(&st) == 0u);

    // 4. Midnight rollup into 7-day history + CRC-8 validation
    motion_gait_hist_t hist;
    motion_gait_hist_init(&hist);
    motion_gait_midnight_rollup(&st, &hist);
    assert(motion_gait_hist_validate(&hist));
    assert(hist.valid_days == 1u);
    assert(hist.daily_steps[0] == steps);
    assert(motion_gait_get_steps(&st) == 0u);
    printf("[PASS] test_walking_bout_and_typing_rejection\n");
}

int main(void) {
    test_integer_math();
    test_hdcza_sib_at_1_6hz();
    test_walking_bout_and_typing_rejection();
    printf("ALL MOTION GAIT TESTS PASSED!\n");
    return 0;
}
