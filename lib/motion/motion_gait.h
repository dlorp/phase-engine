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

/*
 * Dual-Rate Adaptive LIS2DW12 FIFO Engine (HDCZA Rest-Activity + Persistence-Gated Gait)
 *
 * Decoupled from PHASE_ENGINE_ENABLED so standalone non-Phase builds can include
 * steps_face with zero Phase Engine overhead, while Phase Engine builds share
 * the exact same FIFO stream with zero duplicate I2C reads or RAM.
 *
 * Grounded in:
 * - van Hees et al. (2015, 2018) HDCZA: 5-second arm-angle stability (<5 deg for >=5 min = SIB)
 * - van Hees et al. (2013) ENMO: rotation-invariant max(0, |a| - 1g)
 * - Gu et al. (2017) / Verisense / Rowlands: 0.8-3.8 Hz bandpass + periodicity + 10-peak
 *   persistence gate (rejects typing, gesturing, washing, driving)
 * - ST LIS2DW12 AN5038: Dual-rate adaptive 1.6 Hz idle -> 25 Hz active FIFO (~5.4-5.9 uA total)
 */

#ifndef MOTION_GAIT_H_
#define MOTION_GAIT_H_

#include <stdint.h>
#include <stdbool.h>

#define MOTION_GAIT_HIST_DAYS       7u
#define MOTION_GAIT_HIST_MAGIC      0x53545031u  // "STP1"
#define MOTION_GAIT_HIST_VERSION    1u
#define MOTION_GAIT_PERSIST_PEAKS   10u          // Minimum consecutive rhythmic peaks before commit
#define MOTION_GAIT_SIB_WINDOWS     60u          // 60 x 5s = 5 min sustained inactivity bout (HDCZA)
#define MOTION_GAIT_IDLE_TIMEOUT_S  45u          // Seconds of stillness before 25 Hz -> 1.6 Hz downshift

typedef enum {
    MOTION_ODR_IDLE_1_6HZ = 0,
    MOTION_ODR_ACTIVE_25HZ = 1
} motion_odr_mode_t;

typedef struct {
    int16_t x; // Raw left-aligned 16-bit LIS2DW12 axis (12-bit signed at raw >> 4; 1g = 1024)
    int16_t y;
    int16_t z;
} motion_sample_t;

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint8_t  version;
    uint8_t  write_idx;
    uint8_t  valid_days;
    uint8_t  reserved;
    uint16_t daily_steps[MOTION_GAIT_HIST_DAYS];
    uint16_t daily_bout_min[MOTION_GAIT_HIST_DAYS];
    uint8_t  crc8;
} motion_gait_hist_t;

typedef struct {
    // Adaptive ODR control
    uint8_t  odr_mode;           // motion_odr_mode_t
    bool     want_high_rate;     // Hint for hardware driver to upshift/downshift LIS2DW12 ODR
    uint16_t still_seconds;      // Seconds below ENMO floor in 25 Hz mode

    // Daily outputs (honest primary: walking bout minutes; bounded estimate: steps)
    uint32_t steps_today;
    uint16_t bout_seconds_today; // Divide by 60 for Walking/Active Bout Minutes
    uint8_t  cadence_spm;        // Live cadence (steps/min) during active bout, 0 when still
    uint16_t last_enmo_mg;       // Last batch mean ENMO in mg

    // HDCZA 5-second arm-angle accumulator (works at both 1.6 Hz and 25 Hz)
    int32_t  win_ax_sum;
    int32_t  win_ay_sum;
    int32_t  win_az_sum;
    uint16_t win_samples;
    int16_t  prev_angle_deg;
    bool     has_prev_angle;
    uint16_t sib_consecutive_5s; // Consecutive 5s windows with |delta_angle| < 5 deg
    bool     hdcza_in_sib;       // True when >= 5 min sustained stillness

    // 25 Hz bandpass & persistence-gated peak detector
    int32_t  dc_mag;             // Slow gravity baseline (1g = 1024)
    int16_t  hp_prev2;
    int16_t  hp_prev1;
    int16_t  smooth_prev2;
    int16_t  smooth_prev1;
    uint16_t samples_since_peak;
    uint16_t prev_peak_interval;
    uint16_t peak_interval_avg;
    uint16_t pending_steps;
    uint16_t pending_bout_samples;
    bool     in_walking_bout;
    bool     initialized;
} motion_gait_state_t;

void motion_gait_init(motion_gait_state_t *st);
void motion_gait_hist_init(motion_gait_hist_t *hist);
bool motion_gait_hist_validate(const motion_gait_hist_t *hist);
void motion_gait_hist_seal(motion_gait_hist_t *hist);

// Notify engine of a hardware WU_THS wakeup interrupt (requests immediate 25 Hz upshift)
void motion_gait_on_wakeup(motion_gait_state_t *st);

// Feed a drained LIS2DW12 FIFO batch (up to 32 samples) at current odr_mode
void motion_gait_process_batch(motion_gait_state_t *st,
                               const motion_sample_t *samples,
                               uint8_t count,
                               motion_odr_mode_t odr_mode);

// Midnight rollup: saves today's steps & bout minutes into 7-day ring and resets today's counters
void motion_gait_midnight_rollup(motion_gait_state_t *st, motion_gait_hist_t *hist);

// Convenience accessors
uint16_t motion_gait_get_bout_minutes(const motion_gait_state_t *st);
uint32_t motion_gait_get_steps(const motion_gait_state_t *st);
uint8_t  motion_gait_get_cadence(const motion_gait_state_t *st);
bool     motion_gait_is_resting_sib(const motion_gait_state_t *st);

// Pure integer helpers (exposed for unit testing)
uint16_t motion_isqrt32(uint32_t n);
int16_t  motion_atan2_deg(int32_t y, int32_t x);

#endif // MOTION_GAIT_H_
