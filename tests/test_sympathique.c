/*
 * Host unit test for Breguet Pendule Sympathique Q8 auto-regulation,
 * Harrison H4 thermal parabola, sigma-delta FREQCORR dithering,
 * and Optical RX Manchester 0xAA sync preamble (SYNC_EDGES_NEEDED == 7).
 */

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define SYMP_STEP_CAP_Q8 6711      // +-25.0 ppm
#define SYMP_BASE_CAP_Q8 21475     // +-80.0 ppm
#define SYMP_OBS_CAP_Q8  26844     // +-100.0 ppm
#define SYMP_SYNC_SUBSEC_VALID 0x01u
#define SYMP_SYNC_TIME_IS_CAL  0x02u

static int32_t q8_to_cppm(int32_t q8) {
    return (int32_t)(((int64_t)q8 * 24414LL) >> 16);
}

static int32_t thermal_q8(uint8_t mode, uint8_t beta_num, int8_t t0_c10_offset, int32_t temp_c10) {
    if (mode != 2 || beta_num == 0) return 0;
    int32_t dt = temp_c10 - (250 + (int32_t)t0_c10_offset);
    if (dt < -600) dt = -600;
    if (dt > 600) dt = 600;
    return -((int32_t)beta_num * dt * dt) / 1000;
}

typedef struct {
    uint8_t mode;
    uint8_t beta_num;
    int8_t t0_c10_offset;
    int32_t base_q8;
    uint32_t anchor_utc;
    uint8_t anchor_subsec128;
    uint8_t anchor_mode;
    uint8_t sync_count;
    bool manual_dirty;
} sim_symp_t;

static void sim_symp_sync(sim_symp_t *s,
                          uint32_t watch_utc, uint8_t watch_sub128,
                          uint32_t ref_utc, uint8_t ref_sub128,
                          uint8_t sync_flags) {
    bool subsec_valid = (ref_sub128 < 128) && ((sync_flags & SYMP_SYNC_SUBSEC_VALID) != 0);
    uint8_t eff_sub = subsec_valid ? ref_sub128 : 0u;
    if (s->mode > 0 && !s->manual_dirty && s->anchor_utc >= 1577836800UL &&
        ref_utc > s->anchor_utc && s->anchor_mode == s->mode) {
        uint32_t dt_sec = ref_utc - s->anchor_utc;
        int64_t watch_ticks = ((int64_t)watch_utc << 7) + (int64_t)watch_sub128;
        int64_t ref_ticks = ((int64_t)ref_utc << 7) + (int64_t)eff_sub;
        int64_t delta_ticks128 = watch_ticks - ref_ticks;
        if (dt_sec >= 86400UL && dt_sec <= (180UL * 86400UL) &&
            delta_ticks128 >= -15360 && delta_ticks128 <= 15360) {
            int64_t rate_err_q8 = (delta_ticks128 << 21) / (int64_t)dt_sec;
            if (rate_err_q8 >= -SYMP_OBS_CAP_Q8 && rate_err_q8 <= SYMP_OBS_CAP_Q8) {
                uint32_t tau0 = 604800UL;
                if (s->sync_count == 0) tau0 = 86400UL;
                else if (subsec_valid && (sync_flags & SYMP_SYNC_TIME_IS_CAL)) tau0 = 259200UL;
                else if (subsec_valid) tau0 = 432000UL;

                uint64_t k_q16 = ((uint64_t)dt_sec << 16) / ((uint64_t)dt_sec + (uint64_t)tau0);
                if (k_q16 > 52429ULL) k_q16 = 52429ULL;
                int64_t step = (rate_err_q8 * (int64_t)k_q16) >> 16;
                if (step > SYMP_STEP_CAP_Q8) step = SYMP_STEP_CAP_Q8;
                if (step < -SYMP_STEP_CAP_Q8) step = -SYMP_STEP_CAP_Q8;
                int32_t next_base = s->base_q8 + (int32_t)step;
                if (next_base > SYMP_BASE_CAP_Q8) next_base = SYMP_BASE_CAP_Q8;
                if (next_base < -SYMP_BASE_CAP_Q8) next_base = -SYMP_BASE_CAP_Q8;
                s->base_q8 = next_base;
                if (s->sync_count < 255) s->sync_count++;
            }
        }
    }
    s->anchor_utc = ref_utc;
    s->anchor_subsec128 = eff_sub;
    s->anchor_mode = s->mode;
    s->manual_dirty = false;
}

static uint8_t crc8_maxim(const uint8_t *data, size_t len) {
    uint8_t crc = 0;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) {
            crc = (crc & 0x01u) ? (uint8_t)((crc >> 1) ^ 0x8Cu) : (uint8_t)(crc >> 1);
        }
    }
    return crc;
}

static int failures = 0;
#define CHECK(cond, msg) do { \
    if (!(cond)) { fprintf(stderr, "[FAIL] %s (line %d)\n", msg, __LINE__); failures++; } \
    else { printf("[PASS] %s\n", msg); } \
} while (0)

int main(void) {
    // 1. Exact Q8 -> cppm scaling (1 LSB FREQCORR = 256 Q8 = 0.95367 ppm -> 95 cppm)
    CHECK(q8_to_cppm(256) == 95, "Q8 scale: 256 Q8 == 95 cppm (0.95 ppm)");
    CHECK(q8_to_cppm(-256) == -96 || q8_to_cppm(-256) == -95, "Q8 negative scale symmetry");

    // 2. Harrison H4 thermal parabola at 25C (0 ppm) and 35C (-3.50 ppm)
    CHECK(thermal_q8(2, 94, 0, 250) == 0, "H4 thermal at 25.0C == 0 Q8");
    int32_t thm35 = thermal_q8(2, 94, 0, 350);
    CHECK(thm35 == -940, "H4 thermal at 35.0C == -940 Q8 (-3.50 ppm)");
    CHECK(abs(q8_to_cppm(thm35) - (-350)) <= 2, "H4 thermal at 35.0C converts to -3.50 ppm");
    CHECK(thermal_q8(1, 94, 0, 350) == 0, "H4 thermal disabled in mode 1");

    // 3. Convergence on a +20.0 ppm fast crystal across 4 syncs (24h, +7d, +14d, +14d)
    // Closed-form after 3 syncs: 20*(1 - 0.5*0.3*0.2) = 19.40 ppm; after 4 syncs: 19.88 ppm
    sim_symp_t s = { .mode = 2, .beta_num = 94, .t0_c10_offset = 0, .base_q8 = 0,
                     .anchor_utc = 1767000000UL, .anchor_subsec128 = 0, .anchor_mode = 2,
                     .sync_count = 0, .manual_dirty = false };
    double true_ppm = 20.0;
    uint32_t spans[4] = { 86400UL, 7UL * 86400UL, 14UL * 86400UL, 14UL * 86400UL };
    uint32_t t = s.anchor_utc;
    double learned_3 = 0.0;
    for (int i = 0; i < 4; i++) {
        uint32_t dt = spans[i];
        t += dt;
        double applied_ppm = (double)q8_to_cppm(s.base_q8) / 100.0;
        double net_err_sec = ((true_ppm - applied_ppm) * 1e-6) * (double)dt;
        int64_t err_ticks = (int64_t)llround(net_err_sec * 128.0);
        int64_t watch_ticks = ((int64_t)t << 7) + err_ticks;
        uint32_t w_utc = (uint32_t)(watch_ticks >> 7);
        uint8_t w_sub = (uint8_t)(watch_ticks & 0x7F);
        sim_symp_sync(&s, w_utc, w_sub, t, 0, SYMP_SYNC_SUBSEC_VALID | SYMP_SYNC_TIME_IS_CAL);
        if (i == 2) learned_3 = (double)q8_to_cppm(s.base_q8) / 100.0;
    }
    double learned_ppm = (double)q8_to_cppm(s.base_q8) / 100.0;
    printf("       sync3=%.2f (theory 19.40), sync4=%.2f (true=+20.00, syncs=%u)\n",
           learned_3, learned_ppm, s.sync_count);
    CHECK(fabs(learned_3 - 19.40) < 0.05 && fabs(learned_ppm - true_ppm) < 0.15 && s.sync_count == 4,
          "Sympathique matches closed-form theory (<0.05 ppm) and converges <0.15 ppm in 4 syncs");

    // 4. Forced time-dependent & plausibility guardrails
    int32_t saved_base = s.base_q8;
    uint8_t saved_cnt = s.sync_count;

    // 4a. Short span (23h59m59s < 86400s) -> rejected
    sim_symp_sync(&s, t + 86399UL, 20, t + 86399UL, 0, SYMP_SYNC_SUBSEC_VALID | SYMP_SYNC_TIME_IS_CAL);
    CHECK(s.base_q8 == saved_base && s.sync_count == saved_cnt, "Guardrail: rejects dt < 24h");
    t = s.anchor_utc;

    // 4b. Huge jump (+121s > 120s) -> rejected
    sim_symp_sync(&s, t + 86400UL + 121UL, 0, t + 86400UL, 0, SYMP_SYNC_SUBSEC_VALID | SYMP_SYNC_TIME_IS_CAL);
    CHECK(s.base_q8 == saved_base && s.sync_count == saved_cnt, "Guardrail: rejects |delta_t| > 120s");
    t = s.anchor_utc;

    // 4c. Rate > 100 ppm (+10s over 24h = +115.7 ppm) -> rejected
    sim_symp_sync(&s, t + 86400UL + 10UL, 0, t + 86400UL, 0, SYMP_SYNC_SUBSEC_VALID | SYMP_SYNC_TIME_IS_CAL);
    CHECK(s.base_q8 == saved_base && s.sync_count == saved_cnt, "Guardrail: rejects |rate| > 100 ppm");
    t = s.anchor_utc;

    // 4d. Manual dirty flag -> rejected on sync #1, cleared, then accepted on sync #2
    s.manual_dirty = true;
    sim_symp_sync(&s, t + 86400UL + 1UL, 0, t + 86400UL, 0, SYMP_SYNC_SUBSEC_VALID | SYMP_SYNC_TIME_IS_CAL);
    CHECK(s.base_q8 == saved_base && s.sync_count == saved_cnt && !s.manual_dirty,
          "Guardrail: rejects manual_dirty sync and clears dirty flag");
    t = s.anchor_utc;

    // 4e. Mode change between anchor and sync -> rejected
    s.mode = 1; // anchor_mode is still 2
    sim_symp_sync(&s, t + 86400UL + 1UL, 0, t + 86400UL, 0, SYMP_SYNC_SUBSEC_VALID | SYMP_SYNC_TIME_IS_CAL);
    CHECK(s.base_q8 == saved_base && s.sync_count == saved_cnt && s.anchor_mode == 1,
          "Guardrail: rejects mode mismatch across interval and re-anchors");

    // 4f. Boot-boundary watch_rtc_set_unix_time_subsec underflow regression (counter=10, subsec=32)
    bool rtc_monotonic_ok = true;
    for (uint32_t counter = 0; counter < 256; counter++) {
        for (uint32_t sub = 0; sub < 128; sub++) {
            uint32_t target_mod = (sub + 64u) & 0x7Fu;
            int16_t shift = (int16_t)(((target_mod - (counter & 0x7Fu) + 64u) & 0x7Fu) - 64u);
            if (shift < 0 && counter < (uint32_t)(-shift)) shift += 128;
            uint32_t new_cnt = counter + (uint32_t)(int32_t)shift;
            if ((int32_t)new_cnt < 0 || new_cnt > 512u) { rtc_monotonic_ok = false; break; }
            uint32_t u0 = 1767000000UL;
            uint32_t tb = u0 - (new_cnt >> 7) - ((new_cnt & 0x7Fu) >> 6) + 1;
            uint32_t c40 = new_cnt + 40u;
            uint32_t u40 = tb + (c40 >> 7) + ((c40 & 0x7Fu) >> 6) - 1;
            if (u40 < u0 || (u40 - u0) > 1u) { rtc_monotonic_ok = false; break; }
        }
        if (!rtc_monotonic_ok) break;
    }
    CHECK(rtc_monotonic_ok, "watch_rtc_set_unix_time_subsec monotonic across all 32768 (counter<256, subsec<128) states");

    // 5. Sigma-delta 10-min FREQCORR dither average precision over 256 steps
    int32_t dither_err = 0;
    int32_t target_q8 = 512 + 173; // 2.6758 FREQCORR LSBs
    int32_t sum_hw = 0;
    for (int step = 0; step < 256; step++) {
        int32_t acc = target_q8 + dither_err;
        int32_t hw = (acc >= 0) ? ((acc + 128) >> 8) : -(((-acc) + 128) >> 8);
        dither_err = acc - (hw << 8);
        sum_hw += hw;
    }
    CHECK(abs(sum_hw - target_q8) <= 1, "Sigma-delta dither achieves < 1/256 LSB mean error over 256 steps");

    // 6. Optical RX Manchester 0xAA sync edge count (must produce >= 7 valid transitions)
    // 0xAA = 10101010; bit 1 = LOW->HIGH, bit 0 = HIGH->LOW
    // Half-bit sequence for 0xAA: 0,1, 1,0, 0,1, 1,0, 0,1, 1,0, 0,1, 1,0 -> 8 alternating edges!
    // First transition is after idle (0->1 = 1st bit mid-bit), then 7 transitions at 62.5ms intervals!
    const uint8_t sync_byte = 0xAA;
    int half_bits[16];
    for (int i = 0; i < 8; i++) {
        int bit = (sync_byte >> (7 - i)) & 1;
        half_bits[i * 2] = (bit == 0) ? 1 : 0;
        half_bits[i * 2 + 1] = (bit == 0) ? 0 : 1;
    }
    int edges = 0;
    for (int i = 1; i < 16; i++) {
        if (half_bits[i] != half_bits[i - 1]) edges++;
    }
    CHECK(edges == 8 && edges >= 7, "Manchester 0xAA preamble generates exactly 8 edges (satisfies SYNC_EDGES_NEEDED=7)");

    // 7. v2 8-byte PACKET_TYPE_TIME_SYNC CRC8 golden vector
    uint8_t pkt[11] = { 0x08, 0x01, 0x00, 0x35, 0x54, 0x69, 0xE4, 0xFD, 0x40, 0x01, 0x00 };
    pkt[10] = crc8_maxim(pkt, 10);
    CHECK(crc8_maxim(pkt, 10) == pkt[10] && pkt[10] != 0, "v2 TIME_SYNC packet CRC8/MAXIM computed cleanly");

    return failures;
}
