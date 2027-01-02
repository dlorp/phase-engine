/*
 * MIT License
 *
 * Copyright (c) 2026 dlorp
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include "routine_engine.h"
#include <string.h>
#include <stddef.h>

#define MINUTES_PER_DAY     1440
#define CUSUM_WINSOR_MIN    60
#define CUSUM_SLACK_MIN     15
#define CUSUM_LIMIT_P1_MIN  75
#define CUSUM_LIMIT_P2_MIN  60

static int16_t _abs16(int16_t v) {
    return (v < 0) ? (int16_t)(-v) : v;
}

static int16_t _clamp16(int16_t v, int16_t lo, int16_t hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static uint16_t _mod1440(int32_t m) {
    m %= MINUTES_PER_DAY;
    if (m < 0) m += MINUTES_PER_DAY;
    return (uint16_t)m;
}

static uint8_t _popcount8(uint8_t x) {
    uint8_t c = 0;
    while (x) {
        x &= (uint8_t)(x - 1u);
        c++;
    }
    return c;
}

uint8_t routine_crc8(const uint8_t *data, uint16_t len) {
    uint8_t crc = 0x00u;
    for (uint16_t i = 0; i < len; i++) {
        uint8_t inbyte = data[i];
        for (uint8_t b = 0; b < 8; b++) {
            uint8_t mix = (crc ^ inbyte) & 0x01u;
            crc >>= 1;
            if (mix) crc ^= 0x8Cu;
            inbyte >>= 1;
        }
    }
    return crc;
}

int16_t routine_wrap_delta_min(uint16_t a_min, uint16_t b_min) {
    int16_t d = (int16_t)(a_min % MINUTES_PER_DAY) - (int16_t)(b_min % MINUTES_PER_DAY);
    if (d > 720) d -= MINUTES_PER_DAY;
    else if (d < -720) d += MINUTES_PER_DAY;
    return d;
}

void routine_schedule_init_default(routine_schedule_t *sched, uint8_t active_start_qh, uint8_t active_end_qh) {
    if (!sched) return;
    memset(sched, 0, sizeof(*sched));
    if (active_start_qh > 95u) active_start_qh = 16u; // 04:00
    if (active_end_qh > 95u) active_end_qh = 92u;     // 23:00
    if (active_start_qh == active_end_qh) {
        active_start_qh = 16u;
        active_end_qh = 92u;
    }

    uint8_t dur_qh = (active_start_qh < active_end_qh)
        ? (uint8_t)(active_end_qh - active_start_qh)
        : (uint8_t)((96u - active_start_qh) + active_end_qh);

    sched->magic = ROUTINE_SCHED_MAGIC;
    sched->version = ROUTINE_SCHED_VERSION;
    sched->wk_qh[ROUTINE_ANCHOR_ER] = active_start_qh;
    sched->wk_qh[ROUTINE_ANCHOR_SO] = (uint8_t)((active_start_qh + 6u) % 96u);           // +90 min
    sched->wk_qh[ROUTINE_ANCHOR_AC] = (uint8_t)((active_start_qh + dur_qh / 2u) % 96u);  // Midday peak
    sched->wk_qh[ROUTINE_ANCHOR_DE] = (uint8_t)((active_end_qh + 96u - 8u) % 96u);       // -2h wind-down
    sched->wk_qh[ROUTINE_ANCHOR_SL] = active_end_qh;
    sched->we_shift_qh = 0u;
    sched->free_day_preset = ROUTINE_FREEDAY_OFF;
    // Default: 5-Anchor mode (AUTO_3=0), cues enabled, A3 silent, +/-45m hit tolerance
    sched->flags = ROUTINE_FLAG_CUES_ENABLED;
    sched->cue_modes = 0u;
    routine_schedule_seal(sched);
}

void routine_schedule_seal(routine_schedule_t *sched) {
    if (!sched) return;
    sched->magic = ROUTINE_SCHED_MAGIC;
    sched->version = ROUTINE_SCHED_VERSION;
    sched->crc8 = routine_crc8((const uint8_t *)sched, (uint16_t)offsetof(routine_schedule_t, crc8));
}

bool routine_schedule_validate(const routine_schedule_t *sched) {
    if (!sched) return false;
    if (sched->magic != ROUTINE_SCHED_MAGIC || sched->version != ROUTINE_SCHED_VERSION) return false;
    for (uint8_t i = 0; i < ROUTINE_NUM_ANCHORS; i++) {
        if (sched->wk_qh[i] > 95u) return false;
    }
    if (sched->we_shift_qh > 8u || sched->free_day_preset > ROUTINE_FREEDAY_FRI_SAT) return false;
    uint8_t expected = routine_crc8((const uint8_t *)sched, (uint16_t)offsetof(routine_schedule_t, crc8));
    return sched->crc8 == expected;
}

uint8_t routine_schedule_effective_qh(const routine_schedule_t *sched, uint8_t anchor_idx, bool is_free_day) {
    if (!sched || anchor_idx >= ROUTINE_NUM_ANCHORS) return 0u;
    uint8_t qh = sched->wk_qh[anchor_idx];
    if (sched->flags & ROUTINE_FLAG_AUTO_3) {
        uint8_t er = sched->wk_qh[ROUTINE_ANCHOR_ER];
        uint8_t sl = sched->wk_qh[ROUTINE_ANCHOR_SL];
        uint8_t dur = (er < sl) ? (uint8_t)(sl - er) : (uint8_t)((96u - er) + sl);
        if (anchor_idx == ROUTINE_ANCHOR_SO) {
            qh = (uint8_t)((er + 6u) % 96u); // ER + 90m
        } else if (anchor_idx == ROUTINE_ANCHOR_AC) {
            qh = (uint8_t)((er + dur / 2u) % 96u); // Active midpoint
        }
    }
    if (is_free_day && sched->free_day_preset != ROUTINE_FREEDAY_OFF && sched->we_shift_qh > 0u) {
        qh = (uint8_t)((qh + sched->we_shift_qh) % 96u);
    }
    return qh % 96u;
}

bool routine_is_free_day(const routine_schedule_t *sched, uint8_t weekday_mon0) {
    if (!sched || sched->free_day_preset == ROUTINE_FREEDAY_OFF) return false;
    if (sched->free_day_preset == ROUTINE_FREEDAY_SAT_SUN) {
        return (weekday_mon0 == 5u || weekday_mon0 == 6u);
    }
    if (sched->free_day_preset == ROUTINE_FREEDAY_FRI_SAT) {
        return (weekday_mon0 == 4u || weekday_mon0 == 5u);
    }
    return false;
}

uint8_t routine_get_tolerance_min(const routine_schedule_t *sched) {
    if (!sched) return 45u;
    uint8_t tol_idx = (sched->flags & ROUTINE_FLAG_TOL_MASK) >> ROUTINE_FLAG_TOL_SHIFT;
    if (tol_idx == 1u) return 30u;
    if (tol_idx == 2u) return 60u;
    return 45u;
}

bool routine_schedule_from_tlv(const uint8_t *tlv_val, uint8_t len, routine_schedule_t *out) {
    if (!tlv_val || !out || len != 12u) return false;
    for (uint8_t i = 0; i < ROUTINE_NUM_ANCHORS; i++) {
        if (tlv_val[i] > 95u) return false;
    }
    uint8_t shift_qh = tlv_val[10] & 0x0Fu;
    uint8_t preset = (tlv_val[10] >> 4) & 0x0Fu;
    if (shift_qh > 8u || preset > ROUTINE_FREEDAY_FRI_SAT) return false;

    memset(out, 0, sizeof(*out));
    for (uint8_t i = 0; i < ROUTINE_NUM_ANCHORS; i++) {
        out->wk_qh[i] = tlv_val[i];
    }
    out->we_shift_qh = shift_qh;
    out->free_day_preset = preset;
    out->flags = tlv_val[11];
    routine_schedule_seal(out);
    return true;
}

uint8_t routine_schedule_to_tlv(const routine_schedule_t *sched, uint8_t *out_buf) {
    if (!sched || !out_buf) return 0u;
    for (uint8_t i = 0; i < ROUTINE_NUM_ANCHORS; i++) {
        out_buf[i] = sched->wk_qh[i];
        out_buf[5 + i] = 0xFFu; // Inherit wk_qh + we_shift_qh
    }
    out_buf[10] = (uint8_t)(((sched->free_day_preset & 0x0Fu) << 4) | (sched->we_shift_qh & 0x0Fu));
    out_buf[11] = sched->flags;
    return 12u;
}

void routine_live_init(routine_live_t *live, const routine_schedule_t *sched) {
    if (!live) return;
    memset(live, 0, sizeof(*live));
    for (uint8_t i = 0; i < ROUTINE_NUM_ANCHORS; i++) {
        live->obs_min[i] = ROUTINE_OBS_UNSET;
        live->median_min[i] = sched ? (uint16_t)routine_schedule_effective_qh(sched, i, false) * 15u
                                    : (uint16_t)(i * 240u);
    }
    live->phase = ROUTINE_PHASE_COLD_START;
    live->initialized = true;
}

void routine_hist_init(routine_hist_t *hist) {
    if (!hist) return;
    memset(hist, 0, sizeof(*hist));
    for (uint8_t d = 0; d < ROUTINE_HIST_DAYS; d++) {
        for (uint8_t a = 0; a < ROUTINE_NUM_ANCHORS; a++) {
            hist->anchor_delta5[d][a] = ROUTINE_MISSING_DELTA;
        }
    }
    routine_hist_seal(hist);
}

void routine_hist_seal(routine_hist_t *hist) {
    if (!hist) return;
    hist->magic = ROUTINE_HIST_MAGIC;
    hist->version = ROUTINE_HIST_VERSION;
    hist->crc8 = routine_crc8((const uint8_t *)hist, (uint16_t)offsetof(routine_hist_t, crc8));
}

bool routine_hist_validate(const routine_hist_t *hist) {
    if (!hist) return false;
    if (hist->magic != ROUTINE_HIST_MAGIC || hist->version != ROUTINE_HIST_VERSION) return false;
    if (hist->write_idx >= ROUTINE_HIST_DAYS || hist->count > ROUTINE_HIST_DAYS) return false;
    uint8_t expected = routine_crc8((const uint8_t *)hist, (uint16_t)offsetof(routine_hist_t, crc8));
    return hist->crc8 == expected;
}

void routine_stamp_anchor(routine_live_t *live,
                          const routine_schedule_t *sched,
                          uint8_t anchor_idx,
                          uint16_t minute_of_day,
                          bool is_free_day) {
    if (!live || !live->initialized || anchor_idx >= ROUTINE_NUM_ANCHORS) return;
    live->obs_min[anchor_idx] = (uint16_t)(minute_of_day % MINUTES_PER_DAY);
    routine_update_anchor_hits(live, sched, is_free_day);
}

uint8_t routine_update_anchor_hits(routine_live_t *live,
                                   const routine_schedule_t *sched,
                                   bool is_free_day) {
    if (!live || !sched) return 0u;
    uint8_t tol = routine_get_tolerance_min(sched);
    uint8_t hits = 0u;
    uint8_t obs = 0u;
    for (uint8_t i = 0; i < ROUTINE_NUM_ANCHORS; i++) {
        if (live->obs_min[i] == ROUTINE_OBS_UNSET) continue;
        obs++;
        uint16_t target = (uint16_t)routine_schedule_effective_qh(sched, i, is_free_day) * 15u;
        int16_t delta = routine_wrap_delta_min(live->obs_min[i], target);
        if (_abs16(delta) <= (int16_t)tol) {
            hits++;
        }
    }
    live->anchor_hits_today = hits;
    live->anchor_obs_count = obs;
    return hits;
}

void routine_record_quarter_hour(routine_live_t *live,
                                 const routine_schedule_t *sched,
                                 uint8_t hour,
                                 uint8_t minute,
                                 bool is_free_day,
                                 bool is_resting,
                                 uint8_t motion_count,
                                 bool bright_light,
                                 uint8_t walking_bout_min,
                                 bool off_wrist) {
    if (!live || !live->initialized || !sched || hour >= 24u) return;

    uint8_t qh = (uint8_t)(hour * 4u + (minute / 15u));
    if (qh >= 96u) qh = 95u;
    uint16_t now_min = (uint16_t)hour * 60u + (uint16_t)minute;

    if (off_wrist) {
        live->off_wrist_today = true;
    }

    // Update 96-slot sleep/rest bitmask (1 = resting/still, 0 = active)
    uint8_t byte_i = qh >> 3;
    uint8_t bit_m = (uint8_t)(1u << (qh & 7u));
    if (is_resting) {
        live->sleep_mask_today[byte_i] |= bit_m;
    } else {
        live->sleep_mask_today[byte_i] &= (uint8_t)~bit_m;
    }

    // Accumulate hourly motion count (saturating uint8_t)
    uint16_t next_m = (uint16_t)live->hourly_motion[hour] + (uint16_t)motion_count;
    live->hourly_motion[hour] = (next_m > 255u) ? 255u : (uint8_t)next_m;

    uint16_t er_target = (uint16_t)routine_schedule_effective_qh(sched, ROUTINE_ANCHOR_ER, is_free_day) * 15u;
    uint16_t de_target = (uint16_t)routine_schedule_effective_qh(sched, ROUTINE_ANCHOR_DE, is_free_day) * 15u;
    uint16_t sl_target = (uint16_t)routine_schedule_effective_qh(sched, ROUTINE_ANCHOR_SL, is_free_day) * 15u;

    // A1 (ER): First active slot within [-120m .. +240m] of Wake target
    if (live->obs_min[ROUTINE_ANCHOR_ER] == ROUTINE_OBS_UNSET && !is_resting && motion_count >= 3u) {
        int16_t d_er = routine_wrap_delta_min(now_min, er_target);
        if (d_er >= -120 && d_er <= 240) {
            live->obs_min[ROUTINE_ANCHOR_ER] = now_min;
        }
    }

    // A2 (SO): First bright light OR >=10m walking bout within [0 .. +210m] of ER
    if (live->obs_min[ROUTINE_ANCHOR_SO] == ROUTINE_OBS_UNSET &&
        live->obs_min[ROUTINE_ANCHOR_ER] != ROUTINE_OBS_UNSET &&
        (bright_light || walking_bout_min >= 10u)) {
        int16_t since_er = routine_wrap_delta_min(now_min, live->obs_min[ROUTINE_ANCHOR_ER]);
        if (since_er >= 0 && since_er <= 210) {
            live->obs_min[ROUTINE_ANCHOR_SO] = now_min;
        }
    }

    // A4 (dE): First quiet drop near evening cut-off [-90m .. +120m]
    if (live->obs_min[ROUTINE_ANCHOR_DE] == ROUTINE_OBS_UNSET && motion_count <= 2u) {
        int16_t d_de = routine_wrap_delta_min(now_min, de_target);
        if (d_de >= -90 && d_de <= 120) {
            live->obs_min[ROUTINE_ANCHOR_DE] = now_min;
        }
    }

    // A5 (SL): First sustained rest near curfew [-120m .. +180m]
    if (live->obs_min[ROUTINE_ANCHOR_SL] == ROUTINE_OBS_UNSET && is_resting) {
        int16_t d_sl = routine_wrap_delta_min(now_min, sl_target);
        if (d_sl >= -120 && d_sl <= 180) {
            live->obs_min[ROUTINE_ANCHOR_SL] = now_min;
        }
    }

    routine_update_anchor_hits(live, sched, is_free_day);
}

// Insertion sort on <=14 int16_t elements (<100 cycles on Cortex-M0+)
static int16_t _median_i16(int16_t *arr, uint8_t n) {
    if (n == 0u) return 0;
    for (uint8_t i = 1; i < n; i++) {
        int16_t key = arr[i];
        int8_t j = (int8_t)i - 1;
        while (j >= 0 && arr[j] > key) {
            arr[j + 1] = arr[j];
            j--;
        }
        arr[j + 1] = key;
    }
    if ((n & 1u) != 0u) {
        return arr[n / 2u];
    }
    return (int16_t)(((int32_t)arr[n / 2u - 1u] + (int32_t)arr[n / 2u]) / 2);
}

static void _update_cusum(routine_cusum_t *c,
                          int16_t residual_min,
                          int16_t k_plus,
                          int16_t k_minus,
                          int16_t h_limit) {
    int16_t r_w = _clamp16(residual_min, -CUSUM_WINSOR_MIN, CUSUM_WINSOR_MIN);

    int32_t cp = (int32_t)c->c_plus + (int32_t)r_w - (int32_t)k_plus;
    int32_t cm = (int32_t)c->c_minus - (int32_t)r_w - (int32_t)k_minus;
    if (cp < 0) cp = 0;
    if (cm < 0) cm = 0;
    if (cp > 1000) cp = 1000;
    if (cm > 1000) cm = 1000;
    c->c_plus = (int16_t)cp;
    c->c_minus = (int16_t)cm;

    // Fast EWMA (alpha = 1/4) over Winsorized residuals for honest magnitude display
    c->drift_ewma = (int16_t)(c->drift_ewma + ((r_w - c->drift_ewma) >> 2));

    if (c->c_plus >= h_limit) {
        c->alarm_active = 1u;
    } else if (c->c_minus >= h_limit) {
        c->alarm_active = 2u;
    }
}

static void _compute_m10_l5_today(const uint8_t hourly[24],
                                  uint8_t *m10_onset, uint16_t *m10_sum_out,
                                  uint8_t *l5_onset, uint16_t *l5_sum_out) {
    uint16_t best_m10 = 0u;
    uint8_t best_m10_hr = 8u;
    uint16_t best_l5 = 0xFFFFu;
    uint8_t best_l5_hr = 0u;

    for (uint8_t start = 0; start < 24u; start++) {
        uint16_t s10 = 0u;
        for (uint8_t k = 0; k < 10u; k++) {
            s10 += hourly[(start + k) % 24u];
        }
        if (s10 > best_m10) {
            best_m10 = s10;
            best_m10_hr = start;
        }

        uint16_t s5 = 0u;
        for (uint8_t k = 0; k < 5u; k++) {
            s5 += hourly[(start + k) % 24u];
        }
        if (s5 < best_l5) {
            best_l5 = s5;
            best_l5_hr = start;
        }
    }
    *m10_onset = best_m10_hr;
    *m10_sum_out = best_m10;
    *l5_onset = best_l5_hr;
    *l5_sum_out = best_l5;
}

static void _compute_npcra_and_sri(routine_live_t *live, const routine_hist_t *hist) {
    uint8_t n_days = 0u;
    uint8_t valid_slots[ROUTINE_HIST_DAYS];
    for (uint8_t i = 0; i < ROUTINE_HIST_DAYS; i++) {
        uint8_t slot = (uint8_t)((hist->write_idx + i) % ROUTINE_HIST_DAYS);
        if (hist->valid_mask & (uint16_t)(1u << slot)) {
            valid_slots[n_days++] = slot;
        }
    }
    if (n_days == 0u) return;

    // 24-hour mean profile scaled x16 for integer precision
    uint32_t hour_sum[24] = {0};
    uint64_t total_sum = 0;
    uint32_t N = (uint32_t)n_days * 24u;

    for (uint8_t d = 0; d < n_days; d++) {
        uint8_t s = valid_slots[d];
        for (uint8_t h = 0; h < 24u; h++) {
            uint8_t v = hist->hourly_motion[s][h];
            hour_sum[h] += v;
            total_sum += v;
        }
    }

    // Mean hourly profile (0..255) for M10, L5, RA
    uint8_t mean_prof[24];
    for (uint8_t h = 0; h < 24u; h++) {
        mean_prof[h] = (uint8_t)(hour_sum[h] / n_days);
    }
    uint8_t m10_hr = 8u, l5_hr = 0u;
    uint16_t m10_sum = 0u, l5_sum = 0u;
    _compute_m10_l5_today(mean_prof, &m10_hr, &m10_sum, &l5_hr, &l5_sum);
    live->m10_onset_hr = m10_hr;
    live->l5_onset_hr = l5_hr;

    // Relative Amplitude RA = (M10_avg - L5_avg) / (M10_avg + L5_avg) in 0..99
    // Multiply L5 by 2 to normalize 5h vs 10h sums!
    uint32_t m10_norm = (uint32_t)m10_sum;
    uint32_t l5_norm = (uint32_t)l5_sum * 2u;
    if (m10_norm + l5_norm > 0u && m10_norm > l5_norm) {
        uint32_t ra = ((m10_norm - l5_norm) * 100u) / (m10_norm + l5_norm);
        live->npcra_ra = (ra > 99u) ? 99u : (uint8_t)ra;
    } else {
        live->npcra_ra = 0u;
    }

    // Van Someren IS and IV in int64_t (scaled x100)
    int64_t x_bar_xN = (int64_t)total_sum; // N * X_bar
    int64_t denom_ss = 0;
    int64_t diff_sq_sum = 0;
    int32_t prev_val = -1;

    for (uint8_t d = 0; d < n_days; d++) {
        uint8_t s = valid_slots[d];
        for (uint8_t h = 0; h < 24u; h++) {
            int64_t xi = (int64_t)hist->hourly_motion[s][h];
            int64_t dev = xi * (int64_t)N - x_bar_xN;
            denom_ss += (dev / (int64_t)n_days) * (dev / (int64_t)n_days);
            if (prev_val >= 0) {
                int64_t step = xi - (int64_t)prev_val;
                diff_sq_sum += step * step;
            }
            prev_val = (int32_t)xi;
        }
    }

    if (denom_ss > 0 && n_days >= 2u) {
        int64_t hour_ss = 0;
        for (uint8_t h = 0; h < 24u; h++) {
            // (X_h - X_bar) * 24 * n_days = hour_sum[h]*24 - total_sum
            int64_t hdev = ((int64_t)hour_sum[h] * 24LL - x_bar_xN) / (int64_t)n_days;
            hour_ss += hdev * hdev;
        }
        // IS = (N * sum(X_h - X_bar)^2) / (24 * sum(X_i - X_bar)^2) = (n_days * hour_ss) / denom_ss
        int64_t is_pct = ((int64_t)n_days * hour_ss * 100LL) / denom_ss;
        if (is_pct < 0) is_pct = 0;
        if (is_pct > 99) is_pct = 99;
        live->npcra_is = (uint8_t)is_pct;

        // IV = (N * sum(X_i - X_{i-1})^2) / ((N - 1) * sum(X_i - X_bar)^2)
        // Note denom_ss is scaled by (24)^2 = 576 relative to raw sum((xi - x_bar)^2)
        int64_t iv_num = (int64_t)N * diff_sq_sum * 576LL * 100LL;
        int64_t iv_den = (int64_t)(N - 1u) * denom_ss;
        int64_t iv_x100 = (iv_den > 0) ? (iv_num / iv_den) : 0;
        if (iv_x100 < 0) iv_x100 = 0;
        if (iv_x100 > 200) iv_x100 = 200;
        live->npcra_iv_x100 = (uint8_t)iv_x100;
    }

    // Exact Phillips Sleep Regularity Index (SRI) via 96-slot bitmask XOR + popcount
    if (n_days >= 2u) {
        uint32_t matches = 0u;
        uint32_t total_bits = (uint32_t)(n_days - 1u) * 96u;
        for (uint8_t d = 0; d < n_days - 1u; d++) {
            uint8_t s1 = valid_slots[d];
            uint8_t s2 = valid_slots[d + 1u];
            for (uint8_t b = 0; b < 12u; b++) {
                uint8_t diff = (uint8_t)(hist->sleep_mask[s1][b] ^ hist->sleep_mask[s2][b]);
                matches += (uint32_t)(8u - _popcount8(diff));
            }
        }
        // Rescale canonical 200*(p - 0.5) clamped to 0..100 for display clarity
        int32_t sri = (int32_t)((matches * 200UL) / total_bits) - 100;
        if (sri < 0) sri = 0;
        if (sri > 100) sri = 100;
        live->sri_score = (uint8_t)sri;
    }
}

void routine_midnight_rollup(routine_live_t *live,
                             routine_hist_t *hist,
                             const routine_schedule_t *sched,
                             bool was_free_day,
                             int16_t d_sunrise_14d_min) {
    if (!live || !live->initialized || !hist || !sched) return;

    // Derive empirical M10 onset (AC) and L5 onset (SL) for today if not already stamped
    uint8_t m10_hr = 8u, l5_hr = 0u;
    uint16_t m10_sum = 0u, l5_sum = 0u;
    _compute_m10_l5_today(live->hourly_motion, &m10_hr, &m10_sum, &l5_hr, &l5_sum);
    if (live->obs_min[ROUTINE_ANCHOR_AC] == ROUTINE_OBS_UNSET && m10_sum > 0u) {
        live->obs_min[ROUTINE_ANCHOR_AC] = (uint16_t)m10_hr * 60u;
    }
    if (live->obs_min[ROUTINE_ANCHOR_SL] == ROUTINE_OBS_UNSET && m10_sum > 0u) {
        live->obs_min[ROUTINE_ANCHOR_SL] = (uint16_t)l5_hr * 60u;
    }

    // If watch was left off-wrist all day (zero movement + cooling), skip corrupting history/CUSUM
    bool day_has_data = !live->off_wrist_today && (m10_sum > 0u || live->obs_min[ROUTINE_ANCHOR_ER] != ROUTINE_OBS_UNSET);
    if (day_has_data) {
        // Compute CUSUM residuals BEFORE overwriting today into the median (pre-update innovation!)
        bool run_cusum = (live->valid_days >= 4u) &&
                         !(was_free_day && sched->free_day_preset != ROUTINE_FREEDAY_OFF);
        if (run_cusum) {
            int16_t h_limit = (live->valid_days >= 14u) ? CUSUM_LIMIT_P2_MIN : CUSUM_LIMIT_P1_MIN;
            // Clamped seasonal solar deadband (<= 5 min directional slack at high latitudes)
            int16_t abs_sr = _abs16(d_sunrise_14d_min);
            int16_t k_season = _clamp16(abs_sr / 6, 0, 5);
            int16_t k_plus = CUSUM_SLACK_MIN + ((d_sunrise_14d_min > 0) ? k_season : 0);
            int16_t k_minus = CUSUM_SLACK_MIN + ((d_sunrise_14d_min < 0) ? k_season : 0);

            if (live->obs_min[ROUTINE_ANCHOR_ER] != ROUTINE_OBS_UNSET) {
                int16_t r_er = routine_wrap_delta_min(live->obs_min[ROUTINE_ANCHOR_ER], live->median_min[ROUTINE_ANCHOR_ER]);
                _update_cusum(&live->cusum_er, r_er, k_plus, k_minus, h_limit);
            }
            if (live->obs_min[ROUTINE_ANCHOR_SL] != ROUTINE_OBS_UNSET) {
                int16_t r_sl = routine_wrap_delta_min(live->obs_min[ROUTINE_ANCHOR_SL], live->median_min[ROUTINE_ANCHOR_SL]);
                _update_cusum(&live->cusum_sl, r_sl, k_plus, k_minus, h_limit);
            }
        }

        // Write today into 14-day circular history buffer
        uint8_t slot = hist->write_idx % ROUTINE_HIST_DAYS;
        hist->valid_mask |= (uint16_t)(1u << slot);
        if (was_free_day) {
            hist->freeday_mask |= (uint16_t)(1u << slot);
        } else {
            hist->freeday_mask &= (uint16_t)~(1u << slot);
        }

        for (uint8_t a = 0; a < ROUTINE_NUM_ANCHORS; a++) {
            if (live->obs_min[a] == ROUTINE_OBS_UNSET) {
                hist->anchor_delta5[slot][a] = ROUTINE_MISSING_DELTA;
            } else {
                // Store delta relative to weekday schedule so medians stay continuous
                uint16_t wk_ref = (uint16_t)routine_schedule_effective_qh(sched, a, false) * 15u;
                int16_t delta = routine_wrap_delta_min(live->obs_min[a], wk_ref);
                int16_t d5 = (delta >= 0) ? ((delta + 2) / 5) : ((delta - 2) / 5);
                d5 = _clamp16(d5, -127, 127);
                hist->anchor_delta5[slot][a] = (int8_t)d5;
            }
        }
        memcpy(hist->hourly_motion[slot], live->hourly_motion, 24u);
        memcpy(hist->sleep_mask[slot], live->sleep_mask_today, 12u);

        hist->write_idx = (uint8_t)((slot + 1u) % ROUTINE_HIST_DAYS);
        if (hist->count < ROUTINE_HIST_DAYS) hist->count++;
        if (live->valid_days < 255u) live->valid_days++;
        routine_hist_seal(hist);

        // Update 3-Phase Epistemic Bootstrap status
        if (live->valid_days < 4u) {
            live->phase = ROUTINE_PHASE_COLD_START;
        } else if (live->valid_days < 14u) {
            live->phase = ROUTINE_PHASE_CALIBRATING;
        } else {
            live->phase = ROUTINE_PHASE_LOCKED;
        }

        // Recompute 14-day circular medians (weekday channel + Social Jetlag free-day split)
        for (uint8_t a = 0; a < ROUTINE_NUM_ANCHORS; a++) {
            int16_t wk_vals[ROUTINE_HIST_DAYS];
            uint8_t wk_n = 0u;
            uint16_t wk_sched_min = (uint16_t)routine_schedule_effective_qh(sched, a, false) * 15u;

            for (uint8_t d = 0; d < ROUTINE_HIST_DAYS; d++) {
                if (!(hist->valid_mask & (uint16_t)(1u << d))) continue;
                bool d_free = (hist->freeday_mask & (uint16_t)(1u << d)) != 0u;
                if (sched->free_day_preset != ROUTINE_FREEDAY_OFF && d_free) continue;
                int8_t d5 = hist->anchor_delta5[d][a];
                if (d5 == ROUTINE_MISSING_DELTA) continue;
                wk_vals[wk_n++] = (int16_t)d5 * 5;
            }

            if (wk_n == 0u || live->valid_days < 4u) {
                live->median_min[a] = wk_sched_min;
            } else {
                int16_t med_delta = _median_i16(wk_vals, wk_n);
                if (live->valid_days < 14u) {
                    // Phase 1 Empirical Bayes shrinkage toward wearer's chosen schedule
                    int32_t shrunk = ((int32_t)live->valid_days * (int32_t)med_delta) / 14;
                    live->median_min[a] = _mod1440((int32_t)wk_sched_min + shrunk);
                } else {
                    live->median_min[a] = _mod1440((int32_t)wk_sched_min + (int32_t)med_delta);
                }
            }
        }

        // Social Jetlag JL = MSF - MSW on Sleep Curfew / Wake midpoint (requires >=4 free days)
        if (sched->free_day_preset != ROUTINE_FREEDAY_OFF) {
            int16_t wk_sl[ROUTINE_HIST_DAYS], fe_sl[ROUTINE_HIST_DAYS];
            uint8_t n_wk = 0u, n_fe = 0u;
            for (uint8_t d = 0; d < ROUTINE_HIST_DAYS; d++) {
                if (!(hist->valid_mask & (uint16_t)(1u << d))) continue;
                int8_t d5 = hist->anchor_delta5[d][ROUTINE_ANCHOR_SL];
                if (d5 == ROUTINE_MISSING_DELTA) d5 = hist->anchor_delta5[d][ROUTINE_ANCHOR_ER];
                if (d5 == ROUTINE_MISSING_DELTA) continue;
                if (hist->freeday_mask & (uint16_t)(1u << d)) {
                    fe_sl[n_fe++] = (int16_t)d5 * 5;
                } else {
                    wk_sl[n_wk++] = (int16_t)d5 * 5;
                }
            }
            if (n_wk >= 4u && n_fe >= 2u) {
                live->social_jetlag_min = (int16_t)(_median_i16(fe_sl, n_fe) - _median_i16(wk_sl, n_wk));
            } else {
                live->social_jetlag_min = 0;
            }
        } else {
            live->social_jetlag_min = 0;
        }

        _compute_npcra_and_sri(live, hist);
    }

    // Reset today's live accumulators for the new day
    memset(live->hourly_motion, 0, sizeof(live->hourly_motion));
    memset(live->sleep_mask_today, 0, sizeof(live->sleep_mask_today));
    for (uint8_t a = 0; a < ROUTINE_NUM_ANCHORS; a++) {
        live->obs_min[a] = ROUTINE_OBS_UNSET;
    }
    live->anchor_hits_today = 0u;
    live->anchor_obs_count = 0u;
    live->off_wrist_today = false;
}

void routine_ack_drift(routine_live_t *live) {
    if (!live) return;
    int16_t h_half = (live->phase == ROUTINE_PHASE_LOCKED) ? (CUSUM_LIMIT_P2_MIN / 2) : (CUSUM_LIMIT_P1_MIN / 2);
    if (live->cusum_er.alarm_active == 1u) live->cusum_er.c_plus = h_half;
    if (live->cusum_er.alarm_active == 2u) live->cusum_er.c_minus = h_half;
    live->cusum_er.alarm_active = 0u;

    if (live->cusum_sl.alarm_active == 1u) live->cusum_sl.c_plus = h_half;
    if (live->cusum_sl.alarm_active == 2u) live->cusum_sl.c_minus = h_half;
    live->cusum_sl.alarm_active = 0u;
}

void routine_adopt_baseline(routine_live_t *live, routine_schedule_t *sched) {
    if (!live || !sched) return;
    // Shift schedule targets smoothly by current observed EWMA drift (rounded to 15-min steps)
    int16_t shift_er = live->cusum_er.drift_ewma;
    int16_t shift_sl = live->cusum_sl.drift_ewma;
    int16_t shift_er_qh = (shift_er >= 0) ? ((shift_er + 7) / 15) : ((shift_er - 7) / 15);
    int16_t shift_sl_qh = (shift_sl >= 0) ? ((shift_sl + 7) / 15) : ((shift_sl - 7) / 15);

    if (shift_er_qh != 0) {
        int16_t n_er = (int16_t)sched->wk_qh[ROUTINE_ANCHOR_ER] + shift_er_qh;
        while (n_er < 0) n_er += 96;
        sched->wk_qh[ROUTINE_ANCHOR_ER] = (uint8_t)(n_er % 96);
        live->median_min[ROUTINE_ANCHOR_ER] = (uint16_t)sched->wk_qh[ROUTINE_ANCHOR_ER] * 15u;
    }
    if (shift_sl_qh != 0) {
        int16_t n_sl = (int16_t)sched->wk_qh[ROUTINE_ANCHOR_SL] + shift_sl_qh;
        while (n_sl < 0) n_sl += 96;
        sched->wk_qh[ROUTINE_ANCHOR_SL] = (uint8_t)(n_sl % 96);
        live->median_min[ROUTINE_ANCHOR_SL] = (uint16_t)sched->wk_qh[ROUTINE_ANCHOR_SL] * 15u;
    }
    routine_schedule_seal(sched);

    memset(&live->cusum_er, 0, sizeof(live->cusum_er));
    memset(&live->cusum_sl, 0, sizeof(live->cusum_sl));
}

int16_t routine_get_primary_drift_min(const routine_live_t *live, bool *alarm_out) {
    if (!live || live->phase == ROUTINE_PHASE_COLD_START) {
        if (alarm_out) *alarm_out = false;
        return 0;
    }
    int16_t mag_er = (live->cusum_er.c_plus > live->cusum_er.c_minus) ? live->cusum_er.c_plus : live->cusum_er.c_minus;
    int16_t mag_sl = (live->cusum_sl.c_plus > live->cusum_sl.c_minus) ? live->cusum_sl.c_plus : live->cusum_sl.c_minus;
    const routine_cusum_t *dom = (mag_sl > mag_er) ? &live->cusum_sl : &live->cusum_er;
    if (alarm_out) {
        *alarm_out = (live->cusum_er.alarm_active != 0u || live->cusum_sl.alarm_active != 0u);
    }
    return dom->drift_ewma;
}

void routine_compute_ribbon(const routine_live_t *live,
                            const routine_schedule_t *sched,
                            uint8_t current_hour,
                            bool is_free_day,
                            routine_ribbon_t *out) {
    if (!out || !sched) return;
    memset(out, 0, sizeof(*out));
    if (current_hour >= 24u) current_hour = 0u;

    uint8_t er_hr = (uint8_t)(routine_schedule_effective_qh(sched, ROUTINE_ANCHOR_ER, is_free_day) / 4u);
    uint8_t sl_hr = (uint8_t)(routine_schedule_effective_qh(sched, ROUTINE_ANCHOR_SL, is_free_day) / 4u);

    // Auto-Linear axis: 00..24 for standard day routines (ER < SL); ER-anchored for night-shift (ER > SL)
    bool night_shift = (er_hr > sl_hr);
    out->wake_anchored = night_shift;
    out->start_hour = night_shift ? er_hr : 0u;

    uint8_t rel_cur = (uint8_t)((current_hour + 24u - out->start_hour) % 24u);
    out->current_rail = (uint8_t)(rel_cur / 2u);
    if (out->current_rail > 11u) out->current_rail = 11u;

    for (uint8_t rail = 0; rail < 12u; rail++) {
        uint8_t h0 = (uint8_t)((out->start_hour + rail * 2u) % 24u);
        uint8_t h1 = (uint8_t)((h0 + 1u) % 24u);

        // Planned active check for either hour in this 2-hour rail
        bool p0 = night_shift ? (h0 >= er_hr || h0 < sl_hr) : (h0 >= er_hr && h0 < sl_hr);
        bool p1 = night_shift ? (h1 >= er_hr || h1 < sl_hr) : (h1 >= er_hr && h1 < sl_hr);
        if (p0 || p1) {
            out->planned_mask |= (uint16_t)(1u << rail);
        }

        // Observed actual motion check (only for hours already elapsed today)
        if (live != NULL && rail <= out->current_rail) {
            uint16_t act = (uint16_t)live->hourly_motion[h0] + (uint16_t)live->hourly_motion[h1];
            if (act >= 4u) {
                out->actual_mask |= (uint16_t)(1u << rail);
            }
        }
    }
}

uint8_t routine_next_anchor(const routine_schedule_t *sched,
                            uint16_t now_min,
                            bool is_free_day,
                            uint16_t *remain_min_out) {
    if (!sched) {
        if (remain_min_out) *remain_min_out = 0u;
        return 0u;
    }
    now_min %= MINUTES_PER_DAY;
    uint16_t best_rem = 1441u;
    uint8_t best_idx = 0u;
    for (uint8_t i = 0; i < ROUTINE_NUM_ANCHORS; i++) {
        uint16_t t = (uint16_t)routine_schedule_effective_qh(sched, i, is_free_day) * 15u;
        uint16_t rem = (t > now_min) ? (uint16_t)(t - now_min) : (uint16_t)((1440u - now_min) + t);
        if (rem < best_rem) {
            best_rem = rem;
            best_idx = i;
        }
    }
    if (remain_min_out) *remain_min_out = best_rem;
    return best_idx;
}
