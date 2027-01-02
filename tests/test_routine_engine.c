/*
 * MIT License
 *
 * Copyright (c) 2026 dlorp
 *
 * Host Unit Test Suite: lib/routine/routine_engine.c
 * Verifies:
 *   1. 5A vs 3A Auto-3 pillar derivation & TLV 0x08 pack/unpack
 *   2. 3-Phase Epistemic Bootstrap (Days 0..3 Cold Start -> Days 4..13 Calibration -> Day 14+ Locked)
 *   3. Single-outlier immunity (+180m spike -> C_plus = 45 < 60, ZERO nag)
 *   4. Multi-day drift detection (3 consecutive nights +35m -> exact Day 3 alarm)
 *   5. FIR headstart ack (h/2) and Sovereign Adopt New Baseline (rE-bL)
 *   6. Weekend / Free-Day isolation & Social Jetlag (JL)
 *   7. High-latitude 61N seasonal dawn deadband (<= 5 min directional slack)
 *   8. Van Someren integer NPCRA (IS, IV, RA, M10, L5) & Phillips SRI
 *   9. 12-Rail Ribbon Auto-Linear (00..24) vs Night-Shift (ER-anchored)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "routine_engine.h"

static void feed_synthetic_day(routine_live_t *live,
                               const routine_schedule_t *sched,
                               uint16_t wake_min,
                               uint16_t curfew_min,
                               bool is_free_day,
                               bool consolidated) {
    for (uint8_t h = 0; h < 24u; h++) {
        uint16_t hmin = (uint16_t)h * 60u;
        bool active_hr;
        if (wake_min < curfew_min) {
            active_hr = (hmin >= wake_min && hmin < curfew_min);
        } else {
            active_hr = (hmin >= wake_min || hmin < curfew_min);
        }
        for (uint8_t q = 0; q < 4u; q++) {
            uint8_t m = (uint8_t)(q * 15u);
            bool rest = consolidated ? !active_hr : ((h % 3u) == 0u);
            uint8_t mot = rest ? 0u : (consolidated ? 12u : 6u);
            bool bright = (!rest && h >= 5u && h <= 16u);
            uint8_t bmin = (!rest && h >= 5u && h <= 7u) ? 15u : 0u;
            routine_record_quarter_hour(live, sched, h, m, is_free_day, rest, mot, bright, bmin, false);
        }
    }
    routine_stamp_anchor(live, sched, ROUTINE_ANCHOR_ER, wake_min, is_free_day);
    routine_stamp_anchor(live, sched, ROUTINE_ANCHOR_SL, curfew_min, is_free_day);
}

static void test_schedule_and_tlv(void) {
    routine_schedule_t sc;
    routine_schedule_init_default(&sc, 16u, 92u); // 04:00 .. 23:00
    assert(routine_schedule_validate(&sc));
    assert(sc.wk_qh[ROUTINE_ANCHOR_ER] == 16u);
    assert(sc.wk_qh[ROUTINE_ANCHOR_SL] == 92u);

    // 3A Auto-3 mode derives SO = ER + 6 qh (05:30) and AC = midpoint (13:30 = 54 qh)
    sc.flags |= ROUTINE_FLAG_AUTO_3;
    sc.wk_qh[ROUTINE_ANCHOR_SO] = 40u; // ignored in 3A
    sc.wk_qh[ROUTINE_ANCHOR_AC] = 70u; // ignored in 3A
    assert(routine_schedule_effective_qh(&sc, ROUTINE_ANCHOR_SO, false) == 22u);
    assert(routine_schedule_effective_qh(&sc, ROUTINE_ANCHOR_AC, false) == 54u);

    // Free-day shift (+60m = +4 qh)
    sc.free_day_preset = ROUTINE_FREEDAY_SAT_SUN;
    sc.we_shift_qh = 4u;
    routine_schedule_seal(&sc);
    assert(routine_is_free_day(&sc, 5u));  // Sat
    assert(routine_is_free_day(&sc, 6u));  // Sun
    assert(!routine_is_free_day(&sc, 0u)); // Mon
    assert(routine_schedule_effective_qh(&sc, ROUTINE_ANCHOR_ER, true) == 20u); // 05:00

    // TLV 0x08 roundtrip
    uint8_t buf[12];
    assert(routine_schedule_to_tlv(&sc, buf) == 12u);
    routine_schedule_t decoded;
    assert(routine_schedule_from_tlv(buf, 12u, &decoded));
    assert(decoded.wk_qh[ROUTINE_ANCHOR_ER] == 16u);
    assert(decoded.wk_qh[ROUTINE_ANCHOR_SL] == 92u);
    assert(decoded.we_shift_qh == 4u);
    assert(decoded.free_day_preset == ROUTINE_FREEDAY_SAT_SUN);
    assert(decoded.flags == sc.flags);

    // Invalid TLV rejected
    buf[0] = 99u;
    assert(!routine_schedule_from_tlv(buf, 12u, &decoded));
    printf("[PASS] test_schedule_and_tlv\n");
}

static void test_bootstrap_outlier_and_cusum_drift(void) {
    routine_schedule_t sc;
    routine_schedule_init_default(&sc, 16u, 92u); // 04:00 (240m) .. 23:00 (1380m)
    routine_live_t live;
    routine_hist_t hist;
    routine_live_init(&live, &sc);
    routine_hist_init(&hist);

    // Phase 0: Days 1..3 Cold Start -> drift stays OFF even on huge spike
    for (int d = 0; d < 3; d++) {
        feed_synthetic_day(&live, &sc, 240u, 1380u, false, true);
        routine_midnight_rollup(&live, &hist, &sc, false, 0);
        assert(live.phase == ROUTINE_PHASE_COLD_START);
        bool alarm = true;
        assert(routine_get_primary_drift_min(&live, &alarm) == 0);
        assert(!alarm);
    }

    // Phase 1 -> Phase 2: Days 4..14 steady routine
    for (int d = 3; d < 14; d++) {
        feed_synthetic_day(&live, &sc, 240u, 1380u, false, true);
        routine_midnight_rollup(&live, &hist, &sc, false, 0);
    }
    assert(live.phase == ROUTINE_PHASE_LOCKED);
    assert(live.valid_days == 14u);
    assert(live.npcra_is >= 85u);
    assert(live.npcra_ra >= 80u);
    assert(live.sri_score >= 90u);

    // Single wild late night (+180 min curfew -> 02:00 = 120m): Winsorized to +60m -> C_plus = 45 < 60 -> ZERO NAG!
    feed_synthetic_day(&live, &sc, 240u, 120u, false, true);
    routine_midnight_rollup(&live, &hist, &sc, false, 0);
    bool alarm = false;
    (void)routine_get_primary_drift_min(&live, &alarm);
    assert(!alarm);
    assert(live.cusum_sl.c_plus == 45);
    assert(abs(routine_wrap_delta_min(live.median_min[ROUTINE_ANCHOR_SL], 1380u)) <= 5);

    // Return to normal for 3 nights -> C_plus decays 45 -> 30 -> 15 -> 0
    for (int d = 0; d < 3; d++) {
        feed_synthetic_day(&live, &sc, 240u, 1380u, false, true);
        routine_midnight_rollup(&live, &hist, &sc, false, 0);
    }
    assert(live.cusum_sl.c_plus == 0);

    // 3 consecutive nights drifting +35m later (curfew = 23:35 = 1415m):
    // Day 1: C_plus = 20 (silent), Day 2: 40 (silent), Day 3: 60 >= h (ALARM!)
    feed_synthetic_day(&live, &sc, 240u, 1415u, false, true);
    routine_midnight_rollup(&live, &hist, &sc, false, 0);
    assert(live.cusum_sl.c_plus == 20 && live.cusum_sl.alarm_active == 0);

    feed_synthetic_day(&live, &sc, 240u, 1415u, false, true);
    routine_midnight_rollup(&live, &hist, &sc, false, 0);
    assert(live.cusum_sl.c_plus == 40 && live.cusum_sl.alarm_active == 0);

    feed_synthetic_day(&live, &sc, 240u, 1415u, false, true);
    routine_midnight_rollup(&live, &hist, &sc, false, 0);
    assert(live.cusum_sl.c_plus == 60 && live.cusum_sl.alarm_active == 1);

    // Acknowledge sets FIR headstart = h/2 = 30
    routine_ack_drift(&live);
    assert(live.cusum_sl.alarm_active == 0 && live.cusum_sl.c_plus == 30);

    // Sovereign Adopt New Baseline (rE-bL) shifts schedule & clears CUSUM
    routine_adopt_baseline(&live, &sc);
    assert(live.cusum_sl.c_plus == 0 && live.cusum_sl.c_minus == 0);
    printf("[PASS] test_bootstrap_outlier_and_cusum_drift\n");
}

static void test_weekend_isolation_and_61n_seasonal_deadband(void) {
    routine_schedule_t sc;
    routine_schedule_init_default(&sc, 16u, 92u);
    sc.free_day_preset = ROUTINE_FREEDAY_SAT_SUN;
    sc.we_shift_qh = 6u; // +90m weekend shift
    routine_schedule_seal(&sc);

    routine_live_t live;
    routine_hist_t hist;
    routine_live_init(&live, &sc);
    routine_hist_init(&hist);

    // 14 days: Mon-Fri 04:00..23:00, Sat-Sun +90m (05:30..00:30)
    for (int d = 0; d < 14; d++) {
        bool is_free = (d % 7 == 5 || d % 7 == 6);
        feed_synthetic_day(&live, &sc, is_free ? 330u : 240u, is_free ? 30u : 1380u, is_free, true);
        // Simulate 61N Anchorage rapid spring dawn advance (-42 min over 14d -> clamped 5 min slack)
        routine_midnight_rollup(&live, &hist, &sc, is_free, -42);
    }
    bool alarm = false;
    (void)routine_get_primary_drift_min(&live, &alarm);
    assert(!alarm); // Free days NEVER trip weekday CUSUM!
    assert(live.social_jetlag_min == 90);

    // Real +40m bedtime creep still triggers CUSUM despite -42m spring dawn shift (directional slack only applies to minus side!)
    for (int d = 0; d < 3; d++) {
        feed_synthetic_day(&live, &sc, 240u, 1420u, false, true);
        routine_midnight_rollup(&live, &hist, &sc, false, -42);
    }
    assert(live.cusum_sl.alarm_active == 1);
    printf("[PASS] test_weekend_isolation_and_61n_seasonal_deadband\n");
}

static void test_ribbon_auto_axis(void) {
    routine_schedule_t day_sc;
    routine_schedule_init_default(&day_sc, 16u, 92u); // 04:00..23:00
    routine_live_t live;
    routine_live_init(&live, &day_sc);
    live.hourly_motion[6] = 20;
    live.hourly_motion[12] = 20;

    routine_ribbon_t r;
    routine_compute_ribbon(&live, &day_sc, 14u, false, &r);
    assert(!r.wake_anchored);
    assert(r.start_hour == 0u);
    assert(r.current_rail == 7u);
    assert((r.planned_mask & (1u << 0)) == 0u); // 00-02 rest
    assert((r.planned_mask & (1u << 2)) != 0u); // 04-06 planned active
    assert((r.actual_mask & (1u << 3)) != 0u);  // 06-08 active motion observed

    // Night-shift schedule: 20:00..08:00 (ER > SL) auto-rotates to ER-anchored!
    routine_schedule_t night_sc;
    routine_schedule_init_default(&night_sc, 80u, 32u);
    routine_compute_ribbon(&live, &night_sc, 22u, false, &r);
    assert(r.wake_anchored);
    assert(r.start_hour == 20u);
    assert(r.current_rail == 1u);
    printf("[PASS] test_ribbon_auto_axis\n");
}

int main(void) {
    test_schedule_and_tlv();
    test_bootstrap_outlier_and_cusum_drift();
    test_weekend_isolation_and_61n_seasonal_deadband();
    test_ribbon_auto_axis();
    printf("ALL ROUTINE ENGINE TESTS PASSED!\n");
    return 0;
}
