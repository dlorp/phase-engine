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

#include "motion_gait.h"
#include <string.h>
#include <stddef.h>

// Gait timing constants at 25 Hz (40 ms/sample):
// Walking/running band: 68..214 steps/min => 280..880 ms => 7..22 samples
#define GAIT_MIN_INTERVAL_25HZ     7u
#define GAIT_MAX_INTERVAL_25HZ     22u
#define GAIT_BOUT_PAUSE_25HZ       36u   // 1.44s without rhythmic peak ends bout
#define GAIT_PEAK_MIN_SWING        135   // ~132 mg dynamic peak threshold (rejects typing/desk)
#define GAIT_PEAK_MAX_SHOCK        2800  // >2.7g single impact shock ceiling
#define GAIT_UPSHIFT_ENMO_MG       150u
#define GAIT_STILL_ENMO_MG         30u

static uint8_t _crc8(const uint8_t *data, uint16_t len) {
    uint8_t crc = 0x00u;
    for (uint16_t i = 0; i < len; i++) {
        uint8_t b = data[i];
        for (uint8_t k = 0; k < 8u; k++) {
            uint8_t mix = (crc ^ b) & 0x01u;
            crc >>= 1;
            if (mix) crc ^= 0x8Cu;
            b >>= 1;
        }
    }
    return crc;
}

uint16_t motion_isqrt32(uint32_t n) {
    uint32_t res = 0u;
    uint32_t bit = 1UL << 30;
    while (bit > n) bit >>= 2;
    while (bit != 0u) {
        if (n >= res + bit) {
            n -= res + bit;
            res = (res >> 1) + bit;
        } else {
            res >>= 1;
        }
        bit >>= 2;
    }
    return (uint16_t)res;
}

// Fast integer atan2 in degrees (-90..+90 for x >= 0, -180..+180 general), max error < 1 deg.
// Uses rational approximation: atan(r) ~= 45*r + r*(1-r)*(14.7) in integer scaled arithmetic.
int16_t motion_atan2_deg(int32_t y, int32_t x) {
    if (x == 0 && y == 0) return 0;
    int32_t ay = (y < 0) ? -y : y;
    int32_t ax = (x < 0) ? -x : x;
    int32_t angle;
    if (ax >= ay) {
        // r = (ay * 1024) / ax in [0..1024]
        int32_t r = (ay * 1024) / ax;
        // deg = (45 * r) / 1024 + (15 * r * (1024 - r)) / (1024 * 1024)
        angle = (45 * r + ((15 * r * (1024 - r)) >> 10)) >> 10;
    } else {
        int32_t r = (ax * 1024) / ay;
        int32_t a = (45 * r + ((15 * r * (1024 - r)) >> 10)) >> 10;
        angle = 90 - a;
    }
    if (x < 0) angle = 180 - angle;
    if (y < 0) angle = -angle;
    return (int16_t)angle;
}

void motion_gait_init(motion_gait_state_t *st) {
    if (!st) return;
    memset(st, 0, sizeof(*st));
    st->odr_mode = MOTION_ODR_IDLE_1_6HZ;
    st->dc_mag = 1024;
    st->initialized = true;
}

void motion_gait_hist_init(motion_gait_hist_t *hist) {
    if (!hist) return;
    memset(hist, 0, sizeof(*hist));
    motion_gait_hist_seal(hist);
}

void motion_gait_hist_seal(motion_gait_hist_t *hist) {
    if (!hist) return;
    hist->magic = MOTION_GAIT_HIST_MAGIC;
    hist->version = MOTION_GAIT_HIST_VERSION;
    hist->crc8 = _crc8((const uint8_t *)hist, (uint16_t)offsetof(motion_gait_hist_t, crc8));
}

bool motion_gait_hist_validate(const motion_gait_hist_t *hist) {
    if (!hist) return false;
    if (hist->magic != MOTION_GAIT_HIST_MAGIC || hist->version != MOTION_GAIT_HIST_VERSION) return false;
    if (hist->write_idx >= MOTION_GAIT_HIST_DAYS || hist->valid_days > MOTION_GAIT_HIST_DAYS) return false;
    uint8_t expected = _crc8((const uint8_t *)hist, (uint16_t)offsetof(motion_gait_hist_t, crc8));
    return hist->crc8 == expected;
}

void motion_gait_on_wakeup(motion_gait_state_t *st) {
    if (!st || !st->initialized) return;
    st->want_high_rate = true;
    st->still_seconds = 0u;
}

static void _finish_hdcza_5s_window(motion_gait_state_t *st) {
    if (st->win_samples == 0u) return;
    int32_t ax = st->win_ax_sum / (int32_t)st->win_samples;
    int32_t ay = st->win_ay_sum / (int32_t)st->win_samples;
    int32_t az = st->win_az_sum / (int32_t)st->win_samples;
    uint32_t xy_sq = (uint32_t)(ax * ax + ay * ay);
    int32_t xy = (int32_t)motion_isqrt32(xy_sq);
    int16_t angle = motion_atan2_deg(az, xy);

    if (st->has_prev_angle) {
        int16_t diff = angle - st->prev_angle_deg;
        if (diff < 0) diff = (int16_t)(-diff);
        if (diff < 5) {
            if (st->sib_consecutive_5s < 0xFFFFu) st->sib_consecutive_5s++;
        } else {
            st->sib_consecutive_5s = 0u;
        }
        st->hdcza_in_sib = (st->sib_consecutive_5s >= MOTION_GAIT_SIB_WINDOWS);
    }
    st->prev_angle_deg = angle;
    st->has_prev_angle = true;

    st->win_ax_sum = 0;
    st->win_ay_sum = 0;
    st->win_az_sum = 0;
    st->win_samples = 0u;
}

static void _reset_pending_bout(motion_gait_state_t *st) {
    st->pending_steps = 0u;
    st->pending_bout_samples = 0u;
    st->in_walking_bout = false;
    st->cadence_spm = 0u;
    st->prev_peak_interval = 0u;
    st->peak_interval_avg = 0u;
}

static void _process_25hz_gait_sample(motion_gait_state_t *st, uint16_t norm) {
    // 1. Slow DC gravity tracker (alpha = 1/16) -> high-pass dynamic component
    st->dc_mag += ((int32_t)norm - st->dc_mag) >> 4;
    int16_t hp = (int16_t)((int32_t)norm - st->dc_mag);

    // 2. 3-sample low-pass boxcar (~0.8-3.8 Hz gait passband at 25 Hz)
    int16_t smooth = (int16_t)(((int32_t)st->hp_prev2 + (int32_t)st->hp_prev1 + (int32_t)hp) / 3);
    st->hp_prev2 = st->hp_prev1;
    st->hp_prev1 = hp;

    if (st->samples_since_peak < 0xFFFFu) {
        st->samples_since_peak++;
    }

    // Timeout ends current walking bout cleanly
    if (st->samples_since_peak > GAIT_BOUT_PAUSE_25HZ) {
        if (st->in_walking_bout || st->pending_steps > 0u) {
            _reset_pending_bout(st);
        }
    }

    // 3. Local maximum check on smooth_prev1 (between smooth_prev2 and smooth)
    bool is_peak = (st->smooth_prev1 > st->smooth_prev2) &&
                   (st->smooth_prev1 >= smooth) &&
                   (st->smooth_prev1 >= GAIT_PEAK_MIN_SWING) &&
                   (st->smooth_prev1 <= GAIT_PEAK_MAX_SHOCK);

    if (is_peak) {
        uint16_t dt = st->samples_since_peak;
        if (dt >= GAIT_MIN_INTERVAL_25HZ && dt <= GAIT_MAX_INTERVAL_25HZ) {
            st->samples_since_peak = 0u;

            // 4. Periodicity regularity check (+/-25% or <=3 samples tolerance)
            bool regular = false;
            if (st->prev_peak_interval == 0u) {
                regular = true;
                st->peak_interval_avg = dt;
            } else {
                uint16_t diff = (dt > st->prev_peak_interval)
                    ? (uint16_t)(dt - st->prev_peak_interval)
                    : (uint16_t)(st->prev_peak_interval - dt);
                uint16_t tol = (uint16_t)(st->prev_peak_interval / 4u);
                if (tol < 3u) tol = 3u;
                regular = (diff <= tol);
                if (regular) {
                    st->peak_interval_avg = (uint16_t)((st->peak_interval_avg * 3u + dt + 2u) / 4u);
                }
            }
            st->prev_peak_interval = dt;

            if (regular) {
                // 5. Persistence gate: require MOTION_GAIT_PERSIST_PEAKS consecutive rhythmic peaks
                if (!st->in_walking_bout) {
                    st->pending_steps++;
                    st->pending_bout_samples += dt;
                    if (st->pending_steps >= MOTION_GAIT_PERSIST_PEAKS) {
                        st->in_walking_bout = true;
                        st->steps_today += st->pending_steps;
                        uint16_t add_sec = (uint16_t)((st->pending_bout_samples + 12u) / 25u);
                        uint32_t next_s = (uint32_t)st->bout_seconds_today + add_sec;
                        st->bout_seconds_today = (next_s > 65535UL) ? 65535u : (uint16_t)next_s;
                        st->pending_steps = 0u;
                        st->pending_bout_samples = 0u;
                    }
                } else {
                    st->steps_today++;
                    st->pending_bout_samples += dt;
                    if (st->pending_bout_samples >= 25u) {
                        uint16_t add_sec = (uint16_t)(st->pending_bout_samples / 25u);
                        st->pending_bout_samples = (uint16_t)(st->pending_bout_samples % 25u);
                        uint32_t next_s = (uint32_t)st->bout_seconds_today + add_sec;
                        st->bout_seconds_today = (next_s > 65535UL) ? 65535u : (uint16_t)next_s;
                    }
                }

                if (st->in_walking_bout && st->peak_interval_avg > 0u) {
                    uint32_t spm = (60UL * 25UL) / (uint32_t)st->peak_interval_avg;
                    if (spm < 60UL) spm = 60UL;
                    if (spm > 220UL) spm = 220UL;
                    st->cadence_spm = (uint8_t)spm;
                }
            } else {
                // Irregular jitter (gesturing/typing/cooking): discard pending false bout
                st->pending_steps = 1u;
                st->pending_bout_samples = 0u;
                st->in_walking_bout = false;
                st->cadence_spm = 0u;
            }
        } else if (dt > GAIT_MAX_INTERVAL_25HZ) {
            // Fresh peak after long stillness: seed interval timer
            st->samples_since_peak = 0u;
            st->prev_peak_interval = 0u;
            st->pending_steps = 1u;
            st->pending_bout_samples = 0u;
            st->in_walking_bout = false;
            st->cadence_spm = 0u;
        }
    }

    st->smooth_prev2 = st->smooth_prev1;
    st->smooth_prev1 = smooth;
}

void motion_gait_process_batch(motion_gait_state_t *st,
                               const motion_sample_t *samples,
                               uint8_t count,
                               motion_odr_mode_t odr_mode) {
    if (!st || !st->initialized || !samples || count == 0u) return;

    st->odr_mode = (uint8_t)odr_mode;
    uint16_t win_target = (odr_mode == MOTION_ODR_ACTIVE_25HZ) ? 125u : 8u; // ~5 seconds
    uint32_t enmo_sum = 0u;

    for (uint8_t i = 0; i < count; i++) {
        // 12-bit signed at +/-2g (1g = 1024)
        int32_t ax = (int32_t)(samples[i].x >> 4);
        int32_t ay = (int32_t)(samples[i].y >> 4);
        int32_t az = (int32_t)(samples[i].z >> 4);
        uint32_t norm_sq = (uint32_t)(ax * ax + ay * ay + az * az);
        uint16_t norm = motion_isqrt32(norm_sq);
        uint16_t enmo = (norm > 1024u) ? (uint16_t)(((uint32_t)(norm - 1024u) * 1000u) >> 10) : 0u;
        enmo_sum += enmo;

        // Accumulate 5-second HDCZA arm-angle window
        st->win_ax_sum += ax;
        st->win_ay_sum += ay;
        st->win_az_sum += az;
        st->win_samples++;
        if (st->win_samples >= win_target) {
            _finish_hdcza_5s_window(st);
        }

        if (odr_mode == MOTION_ODR_ACTIVE_25HZ) {
            _process_25hz_gait_sample(st, norm);
        }
    }

    uint16_t mean_enmo = (uint16_t)(enmo_sum / count);
    st->last_enmo_mg = mean_enmo;

    if (odr_mode == MOTION_ODR_IDLE_1_6HZ) {
        if (mean_enmo >= GAIT_UPSHIFT_ENMO_MG) {
            st->want_high_rate = true;
            st->still_seconds = 0u;
        }
    } else {
        // Track stillness in 25 Hz mode for automatic power-saving downshift
        uint16_t batch_sec = (uint16_t)((count + 12u) / 25u);
        if (batch_sec == 0u) batch_sec = 1u;
        if (!st->in_walking_bout && mean_enmo < GAIT_STILL_ENMO_MG) {
            st->still_seconds += batch_sec;
            if (st->still_seconds >= MOTION_GAIT_IDLE_TIMEOUT_S) {
                st->want_high_rate = false;
                st->still_seconds = 0u;
                _reset_pending_bout(st);
            }
        } else {
            st->still_seconds = 0u;
            st->want_high_rate = true;
        }
    }
}

void motion_gait_midnight_rollup(motion_gait_state_t *st, motion_gait_hist_t *hist) {
    if (!st || !st->initialized) return;
    if (hist) {
        uint8_t slot = hist->write_idx % MOTION_GAIT_HIST_DAYS;
        hist->daily_steps[slot] = (st->steps_today > 65535UL) ? 65535u : (uint16_t)st->steps_today;
        hist->daily_bout_min[slot] = motion_gait_get_bout_minutes(st);
        hist->write_idx = (uint8_t)((slot + 1u) % MOTION_GAIT_HIST_DAYS);
        if (hist->valid_days < MOTION_GAIT_HIST_DAYS) hist->valid_days++;
        motion_gait_hist_seal(hist);
    }
    st->steps_today = 0u;
    st->bout_seconds_today = 0u;
    _reset_pending_bout(st);
}

uint16_t motion_gait_get_bout_minutes(const motion_gait_state_t *st) {
    return st ? (uint16_t)(st->bout_seconds_today / 60u) : 0u;
}

uint32_t motion_gait_get_steps(const motion_gait_state_t *st) {
    return st ? st->steps_today : 0u;
}

uint8_t motion_gait_get_cadence(const motion_gait_state_t *st) {
    return st ? st->cadence_spm : 0u;
}

bool motion_gait_is_resting_sib(const motion_gait_state_t *st) {
    return st ? st->hdcza_in_sib : false;
}
