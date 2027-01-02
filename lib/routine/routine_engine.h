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
 * HDLS Routine & Empirical Baseline Engine
 *
 * Pure integer behavioral phase-timing and regularity engine grounded in:
 * - Monk SRM-5 (5 watch-observable Horarium anchors, +/-45 min hit window)
 * - Van Someren NPCRA (M10, L5, Relative Amplitude RA, IS, IV)
 * - Phillips Sleep Regularity Index (SRI via 12 B/day bitmask XOR+popcount)
 * - Wittmann Social Jetlag (SJL = |MSF - MSW| isolating weekend shift)
 * - Hawkins Winsorized Page CUSUM + Lucas-Saccucci FIR + 14-day Circular Median
 * - Honest 3-Phase Epistemic Bootstrap (Cold Start -> Calibration -> Locked)
 * - Clamped high-latitude seasonal solar deadband (<= 5 min directional slack)
 */

#ifndef ROUTINE_ENGINE_H_
#define ROUTINE_ENGINE_H_

#include <stdint.h>
#include <stdbool.h>

#define ROUTINE_NUM_ANCHORS         5u
#define ROUTINE_HIST_DAYS           14u
#define ROUTINE_MISSING_DELTA       ((int8_t)-128)
#define ROUTINE_OBS_UNSET           0xFFFFu

#define ROUTINE_SCHED_MAGIC         0x52544E31u  // "RTN1"
#define ROUTINE_SCHED_VERSION       1u
#define ROUTINE_HIST_MAGIC          0x524C4F31u  // "RLO1"
#define ROUTINE_HIST_VERSION        1u

// Horarium pillar indices (Classic-LCD Pos 0/1 safe HDLS tags)
typedef enum {
    ROUTINE_ANCHOR_ER = 0,  // "ER" Emerge / Wake (mirrors active_start)
    ROUTINE_ANCHOR_SO = 1,  // "SO" Sol / Morning Light or 10m Move
    ROUTINE_ANCHOR_AC = 2,  // "AC" Active / Peak M10 block
    ROUTINE_ANCHOR_DE = 3,  // "dE" Descent / Evening Cut-Off
    ROUTINE_ANCHOR_SL = 4   // "SL" Still / Sleep Curfew L5 (mirrors active_end)
} routine_anchor_t;

// Free-day / weekend mask presets
typedef enum {
    ROUTINE_FREEDAY_OFF = 0,     // Unified 7-day baseline
    ROUTINE_FREEDAY_SAT_SUN = 1, // Saturday + Sunday
    ROUTINE_FREEDAY_FRI_SAT = 2  // Friday + Saturday
} routine_freeday_preset_t;

// Schedule flags
#define ROUTINE_FLAG_AUTO_3         (1u << 0)  // 3A mode: auto-derive SO & AC from ER..SL
#define ROUTINE_FLAG_SOLAR_ELASTIC  (1u << 1)  // Optional Wadokei sunrise/sunset coupling
#define ROUTINE_FLAG_CUES_ENABLED   (1u << 2)  // Horarium transition chimes enabled
#define ROUTINE_FLAG_A3_CHIME       (1u << 3)  // Opt-in quiet double-tick bell at AC
#define ROUTINE_FLAG_TOL_MASK       (3u << 4)  // 0=45m, 1=30m, 2=60m
#define ROUTINE_FLAG_TOL_SHIFT      4u

// Epistemic bootstrap phases
typedef enum {
    ROUTINE_PHASE_COLD_START = 0,  // Days 0..3: drift OFF, shows "----"
    ROUTINE_PHASE_CALIBRATING = 1, // Days 4..13: Empirical Bayes shrinkage, h=75m
    ROUTINE_PHASE_LOCKED = 2       // Days 14+: pure 14-day median, h=60m, full NPCRA
} routine_phase_t;

// Persistent wearer schedule (16 bytes, LittleFS "routine.bin")
typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint8_t  version;
    uint8_t  wk_qh[ROUTINE_NUM_ANCHORS]; // Quarter-hours 0..95
    uint8_t  we_shift_qh;                // Free-day shift 0..8 qh (0..+120 min)
    uint8_t  free_day_preset;            // routine_freeday_preset_t
    uint8_t  flags;                      // ROUTINE_FLAG_*
    uint8_t  cue_modes;                  // Reserved per-anchor cue mode bits
    uint8_t  reserved;
    uint8_t  crc8;
} routine_schedule_t;

// Per-anchor Winsorized Page CUSUM state (8 bytes)
typedef struct {
    int16_t c_plus;      // Phase delay accumulator (minutes >= 0)
    int16_t c_minus;     // Phase advance accumulator (minutes >= 0)
    int16_t drift_ewma;  // Fast EWMA of Winsorized residuals (minutes, honest display)
    uint8_t alarm_active; // 0=quiet, 1=delay alarm, 2=advance alarm
    uint8_t reserved;
} routine_cusum_t;

// Live RAM state (~112 bytes)
typedef struct {
    uint8_t  hourly_motion[24];          // Today's hourly motion counts (0..255)
    uint8_t  sleep_mask_today[12];       // 96 quarter-hour bits (1=rest/still, 0=active)
    uint16_t obs_min[ROUTINE_NUM_ANCHORS]; // Today's observed anchor minute (0..1439 or UNSET)
    uint8_t  valid_days;                 // Total valid days logged (saturates at 255)
    uint8_t  phase;                      // routine_phase_t (0..2)
    uint8_t  anchor_hits_today;          // 0..5 anchors within tolerance of schedule
    uint8_t  anchor_obs_count;           // 0..5 anchors observed so far today
    uint16_t median_min[ROUTINE_NUM_ANCHORS]; // Learned personal baseline (minute of day)
    int16_t  social_jetlag_min;          // MSF - MSW in minutes (signed, 0 if <4 free days)
    uint8_t  npcra_is;                   // Interdaily Stability (0..99)
    uint8_t  npcra_iv_x100;              // Intradaily Variability * 100 (0..200)
    uint8_t  npcra_ra;                   // Relative Amplitude (0..99)
    uint8_t  sri_score;                  // Phillips SRI (0..100)
    uint8_t  m10_onset_hr;               // Empirical M10 start hour (0..23)
    uint8_t  l5_onset_hr;                // Empirical L5 start hour (0..23)
    routine_cusum_t cusum_er;            // Wake anchor drift monitor
    routine_cusum_t cusum_sl;            // Sleep curfew drift monitor
    bool     off_wrist_today;            // True if wear-detect paused scoring
    bool     initialized;
} routine_live_t;

// 14-day rolling history persisted once/day at midnight (~596 bytes in LittleFS "rout_log.bin")
typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint8_t  version;
    uint8_t  write_idx;                                  // 0..13
    uint8_t  count;                                      // 0..14 valid entries
    uint8_t  reserved;
    uint16_t valid_mask;                                 // Bit i = day i valid
    uint16_t freeday_mask;                               // Bit i = day i was free day
    int8_t   anchor_delta5[ROUTINE_HIST_DAYS][ROUTINE_NUM_ANCHORS]; // (obs - sched)/5 min, -128=missing
    uint8_t  hourly_motion[ROUTINE_HIST_DAYS][24];       // 336 B for integer NPCRA IS/IV/RA
    uint8_t  sleep_mask[ROUTINE_HIST_DAYS][12];          // 168 B for exact 96-slot Phillips SRI
    uint8_t  crc8;
} routine_hist_t;

// 12-Rail 24h Classic-LCD Ribbon descriptor
typedef struct {
    uint16_t planned_mask;  // 12 bits (rail 0..11) for upper F/B segments
    uint16_t actual_mask;   // 12 bits (rail 0..11) for lower E/C segments
    uint8_t  current_rail;  // 0..11 active rail (middle G cursor + 1 Hz blink)
    bool     wake_anchored; // false = 00..24 clock-linear, true = ER-anchored (night-shift)
    uint8_t  start_hour;    // Left-edge hour (0 for linear, ER hour for night-shift)
} routine_ribbon_t;

// CRC-8/MAXIM helper
uint8_t routine_crc8(const uint8_t *data, uint16_t len);

// Signed circular minute difference: wrap1440(a - b) in [-720, +719]
int16_t routine_wrap_delta_min(uint16_t a_min, uint16_t b_min);

// Initialize default schedule from Active Hours (e.g. 04:00..23:00)
void routine_schedule_init_default(routine_schedule_t *sched, uint8_t active_start_qh, uint8_t active_end_qh);

// Validate and repair schedule checksum/bounds
bool routine_schedule_validate(const routine_schedule_t *sched);
void routine_schedule_seal(routine_schedule_t *sched);

// Effective target quarter-hour for anchor (handles Auto-3 derivation & Free-Day shift)
uint8_t routine_schedule_effective_qh(const routine_schedule_t *sched, uint8_t anchor_idx, bool is_free_day);

// Check if weekday (0=Mon..6=Sun or watch weekday 0=Mon..6=Sun) is a configured free day
bool routine_is_free_day(const routine_schedule_t *sched, uint8_t weekday_mon0);

// Hit tolerance in minutes (30, 45, or 60)
uint8_t routine_get_tolerance_min(const routine_schedule_t *sched);

// TLV 0x08 (12 bytes) pack/unpack
bool routine_schedule_from_tlv(const uint8_t *tlv_val, uint8_t len, routine_schedule_t *out);
uint8_t routine_schedule_to_tlv(const routine_schedule_t *sched, uint8_t *out_buf);

// Initialize live state and history buffer
void routine_live_init(routine_live_t *live, const routine_schedule_t *sched);
void routine_hist_init(routine_hist_t *hist);
bool routine_hist_validate(const routine_hist_t *hist);
void routine_hist_seal(routine_hist_t *hist);

// Record a 15-minute slot (updates 96-slot sleep mask & passive anchor timestamps)
void routine_record_quarter_hour(routine_live_t *live,
                                 const routine_schedule_t *sched,
                                 uint8_t hour,
                                 uint8_t minute,
                                 bool is_free_day,
                                 bool is_resting,
                                 uint8_t motion_count,
                                 bool bright_light,
                                 uint8_t walking_bout_min,
                                 bool off_wrist);

// Explicit anchor stamp (e.g., Smart Alarm dismissal -> ER, HDCZA SIB -> SL, or 1-tap self-stamp)
void routine_stamp_anchor(routine_live_t *live,
                          const routine_schedule_t *sched,
                          uint8_t anchor_idx,
                          uint16_t minute_of_day,
                          bool is_free_day);

// Recompute today's Anchor Lock count (hits within +/-tolerance of schedule)
uint8_t routine_update_anchor_hits(routine_live_t *live,
                                   const routine_schedule_t *sched,
                                   bool is_free_day);

// Midnight rollup: commits today to 14-day history, updates 14-day circular medians,
// Winsorized Page CUSUM (with clamped high-latitude seasonal deadband), NPCRA (IS/IV/RA/M10/L5),
// Phillips SRI, Social Jetlag JL, and resets today's accumulators.
void routine_midnight_rollup(routine_live_t *live,
                             routine_hist_t *hist,
                             const routine_schedule_t *sched,
                             bool was_free_day,
                             int16_t d_sunrise_14d_min);

// Sovereign wearer controls on Drift page
void routine_ack_drift(routine_live_t *live);
void routine_adopt_baseline(routine_live_t *live, routine_schedule_t *sched);

// Get primary signed drift in minutes (from whichever of ER/SL has larger |CUSUM|)
int16_t routine_get_primary_drift_min(const routine_live_t *live, bool *alarm_out);

// Compute 12-Rail 24h Classic-LCD Ribbon masks (Auto Clock-Linear 00..24 vs Night-Shift ER-anchored)
void routine_compute_ribbon(const routine_live_t *live,
                            const routine_schedule_t *sched,
                            uint8_t current_hour,
                            bool is_free_day,
                            routine_ribbon_t *out);

// Find next upcoming Horarium anchor and minutes remaining
uint8_t routine_next_anchor(const routine_schedule_t *sched,
                            uint16_t now_min,
                            bool is_free_day,
                            uint16_t *remain_min_out);

#endif // ROUTINE_ENGINE_H_
