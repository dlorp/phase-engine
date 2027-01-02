/*
 * MIT License
 *
 * Copyright (c) 2022 Joey Castillo
 * Copyright (c) 2025 Alessandro Genova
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

#define MOVEMENT_LONG_PRESS_TICKS 64
#define MOVEMENT_REALLY_LONG_PRESS_TICKS 192
#define MOVEMENT_MAX_LONG_PRESS_TICKS 1280 // get a chance to check if a button held down over 10 seconds is a glitch

#include <stdio.h>
#include <string.h>
#include <limits.h>
#include <stdlib.h>
#include "app.h"
#include "watch.h"
#include "watch_utility.h"
#include "usb.h"
#include "watch_private.h"
#include "movement.h"
#include "filesystem.h"
#include "shell.h"
#include "utz.h"
#include "zones.h"
#include "tc.h"
#include "evsys.h"
#include "delay.h"
#include "thermistor_driver.h"
#include "adc.h"

#include "movement_config.h"
#include "movement_defaults.h"
#include "sleep_tracker_face.h"
#include "circadian_score.h"

#include "movement_custom_signal_tunes.h"
#include "movement_alarm_tunes.h"
#include "sleep_data.h"
#include "smart_alarm_face.h"

#ifdef PHASE_ENGINE_ENABLED
// Phase Engine core, homebase, forecast, playlist controller, and PSG zone chimes
#include "playlist.h"
#include "phase_engine.h"
#include "homebase.h"
#include "forecast_table.h"
#include "psg_tones.h"
#endif

#ifndef MOVEMENT_TERTIARY_FACE_INDEX
#define MOVEMENT_TERTIARY_FACE_INDEX 0
#endif

#ifndef MOVEMENT_CLOCK_FACE_INDEX
#define MOVEMENT_CLOCK_FACE_INDEX 1
#endif

#ifdef PHASE_ENGINE_ENABLED
#ifndef PHASE_ROUTINE_FACE_INDEX
#define PHASE_ROUTINE_FACE_INDEX        ((MOVEMENT_TERTIARY_FACE_INDEX > 0 && (MOVEMENT_TERTIARY_FACE_INDEX + 0) < MOVEMENT_NUM_FACES) ? (MOVEMENT_TERTIARY_FACE_INDEX + 0) : 0xFF)
#endif
#ifndef PHASE_ZONE_FACE_EMERGENCE_INDEX
#define PHASE_ZONE_FACE_EMERGENCE_INDEX ((MOVEMENT_TERTIARY_FACE_INDEX > 0 && (MOVEMENT_TERTIARY_FACE_INDEX + 1) < MOVEMENT_NUM_FACES) ? (MOVEMENT_TERTIARY_FACE_INDEX + 1) : 0xFF)
#endif
#ifndef PHASE_ZONE_FACE_MOMENTUM_INDEX
#define PHASE_ZONE_FACE_MOMENTUM_INDEX  ((MOVEMENT_TERTIARY_FACE_INDEX > 0 && (MOVEMENT_TERTIARY_FACE_INDEX + 2) < MOVEMENT_NUM_FACES) ? (MOVEMENT_TERTIARY_FACE_INDEX + 2) : 0xFF)
#endif
#ifndef PHASE_ZONE_FACE_ACTIVE_INDEX
#define PHASE_ZONE_FACE_ACTIVE_INDEX    ((MOVEMENT_TERTIARY_FACE_INDEX > 0 && (MOVEMENT_TERTIARY_FACE_INDEX + 3) < MOVEMENT_NUM_FACES) ? (MOVEMENT_TERTIARY_FACE_INDEX + 3) : 0xFF)
#endif
#ifndef PHASE_ZONE_FACE_DESCENT_INDEX
#define PHASE_ZONE_FACE_DESCENT_INDEX   ((MOVEMENT_TERTIARY_FACE_INDEX > 0 && (MOVEMENT_TERTIARY_FACE_INDEX + 4) < MOVEMENT_NUM_FACES) ? (MOVEMENT_TERTIARY_FACE_INDEX + 4) : 0xFF)
#endif
#endif

#if __EMSCRIPTEN__
#include <emscripten.h>
void _wake_up_simulator(void);
#else
#include "watch_usb_cdc.h"
#endif

volatile movement_state_t movement_state;
void * watch_face_contexts[MOVEMENT_NUM_FACES];
watch_date_time_t scheduled_tasks[MOVEMENT_NUM_FACES];
const int32_t movement_le_inactivity_deadlines[8] = {INT_MAX, 600, 3600, 7200, 21600, 43200, 86400, 604800};
const int16_t movement_timeout_inactivity_deadlines[4] = {60, 120, 300, 1800};

const uint32_t _movement_mode_button_events_mask = 0b11111 << EVENT_MODE_BUTTON_DOWN;
const uint32_t _movement_light_button_events_mask = 0b11111 << EVENT_LIGHT_BUTTON_DOWN;
const uint32_t _movement_alarm_button_events_mask = 0b11111 << EVENT_ALARM_BUTTON_DOWN;
const uint32_t _movement_button_events_mask = _movement_mode_button_events_mask | _movement_light_button_events_mask | _movement_alarm_button_events_mask;

typedef struct {
    movement_event_type_t down_event;
    watch_cb_t cb_longpress;
    movement_timeout_index_t timeout_index;
    volatile bool is_down;
    volatile rtc_counter_t down_timestamp;
#if MOVEMENT_DEBOUNCE_TICKS
    volatile rtc_counter_t up_timestamp;
#endif
} movement_button_t;

/* Pieces of state that can be modified by the various interrupt callbacks.
   The interrupt writes state changes here, and it will be acted upon on the next app_loop invokation.
*/
typedef struct {
    volatile uint32_t pending_events;
    volatile bool turn_led_off;
    volatile bool has_pending_sequence;
    volatile bool has_pending_raw_source;
    volatile bool has_pending_env_source;
    volatile bool enter_sleep_mode;
    volatile bool exit_sleep_mode;
    volatile bool is_sleeping;
    volatile uint8_t subsecond;
    volatile rtc_counter_t minute_counter;
    volatile bool minute_alarm_fired;
    volatile bool is_buzzing;
    volatile uint8_t pending_sequence_priority;
    volatile bool schedule_next_comp;
    volatile bool has_pending_accelerometer;
    volatile bool accelerometer_woke;  // set in ISR; I2C reads deferred to app_loop

    // button tracking for long press
    movement_button_t mode_button;
    movement_button_t light_button;
    movement_button_t alarm_button;

    // button events that will not be passed to the current face loop, but will instead passed directly to the default loop handler.
    volatile uint32_t passthrough_events;

#ifdef SMOOTH_LED_FADE
    // LED fade state (5 bytes) - MR-G inspired premium animation (shared with 64 Hz TC0 ISR)
    struct {
        volatile uint8_t mode;       // 0=off, 1=fade-in (20 steps), 2=fade-out (32 steps)
        volatile uint8_t step;       // current step in fade sequence
        volatile uint8_t target_r;   // target red value (0-255)
        volatile uint8_t target_g;   // target green value (0-255)
        volatile uint8_t target_b;   // target blue value (0-255)
    } led_fade;
#endif
} movement_volatile_state_t;

movement_volatile_state_t movement_volatile_state;

// The last sequence or raw/enveloped buzzer source requested while the watch was in deep sleep
static int8_t *_pending_sequence;
static watch_buzzer_raw_source_t _pending_raw_source;
static void *_pending_raw_userdata;
static watch_buzzer_env_source_t _pending_env_source;
static void *_pending_env_userdata;
#ifndef MOVEMENT_LOW_ENERGY_MODE_FORBIDDEN
static watch_buzzer_volume_t _pending_sequence_volume;
static watch_buzzer_volume_t _pending_raw_volume;
static watch_buzzer_volume_t _pending_env_volume;
#endif

// The note sequence of the default alarm
int8_t alarm_tune[] = {
    BUZZER_NOTE_C8, 3,
    BUZZER_NOTE_REST, 4,
    BUZZER_NOTE_C8, 3,
    BUZZER_NOTE_REST, 4,
    BUZZER_NOTE_C8, 3,
    BUZZER_NOTE_REST, 4,
    BUZZER_NOTE_C8, 5,
    BUZZER_NOTE_REST, 38,
    -8, 9,
    0
};

int8_t _movement_dst_offset_cache[NUM_ZONE_NAMES] = {0};
#define TIMEZONE_DOES_NOT_OBSERVE (-127)

// Sleep tracking data (70 bytes)
static sleep_data_t sleep_data;
static bool sleep_data_dirty = false;  // Tracks if we need to save to flash

// Circadian Score Data (receives completed sleep sessions)
static circadian_data_t global_circadian_data = {0};
static bool circadian_data_initialized = false;

/* Sleep tracker state (Cole-Kripke algorithm) */
static sleep_tracker_state_t global_sleep_tracker = {0};
static uint32_t last_sleep_tick = 0;
static uint16_t sleep_minute_counter = 0;

// Active Hours configuration (BKUP[2] storage)
// Format: 17 bits packed (7-bit start, 7-bit end, 1-bit enabled, 17 reserved)
typedef struct {
    uint8_t start;   // 0-95 (15-min increments, 0=00:00, 95=23:45)
    uint8_t end;     // 0-95
    bool enabled;    // True = use Active Hours, False = 24h active
} active_hours_config_t;

static active_hours_config_t get_active_hours(void) {
    uint32_t reg = watch_get_backup_data(2);
    active_hours_config_t config;
    
    // Extract from BKUP[2]
    config.start = (reg & 0x7F);         // Bits 0-6
    config.end = ((reg >> 7) & 0x7F);    // Bits 7-13
    config.enabled = ((reg >> 14) & 0x1); // Bit 14
    
    // Validate or set defaults (04:00-23:00)
    if (config.start > 95 || config.end > 95 || config.start == config.end) {
        config.start = 16;   // 04:00 (4 * 4)
        config.end = 92;     // 23:00 (23 * 4)
        config.enabled = true;
        
        // Save defaults
        uint32_t default_reg = config.start | (config.end << 7) | (config.enabled << 14);
        watch_store_backup_data(default_reg, 2);
    }
    
    return config;
}

void cb_mode_btn_interrupt(void);
void cb_light_btn_interrupt(void);
void cb_alarm_btn_interrupt(void);
void cb_alarm_btn_extwake(void);
void cb_minute_alarm_fired(void);
void cb_tick(void);
void cb_mode_btn_timeout_interrupt(void);
void cb_light_btn_timeout_interrupt(void);
void cb_alarm_btn_timeout_interrupt(void);
void cb_led_timeout_interrupt(void);
void cb_resign_timeout_interrupt(void);
void cb_sleep_timeout_interrupt(void);
void cb_buzzer_start(void);
void cb_buzzer_stop(void);

#ifdef SMOOTH_LED_FADE
void cb_led_fade_step(void);
#endif

void cb_accelerometer_event(void);
void cb_accelerometer_wake(void);
static bool is_sleep_window(void);
static bool is_confirmed_asleep(void);

#ifdef PHASE_ENGINE_ENABLED
static uint8_t _movement_get_zone_face_index(phase_zone_t zone);
#endif


// Expose sleep tracker state for smart alarm integration
sleep_tracker_state_t* movement_get_sleep_tracker_state(void) {
    return &global_sleep_tracker;
}

#if __EMSCRIPTEN__
void yield(void) {
}
#else
void yield(void) {
    tud_task();
    cdc_task();
}
#endif

static udatetime_t _movement_convert_date_time_to_udate(watch_date_time_t date_time) {
    return (udatetime_t) {
        .date.dayofmonth = date_time.unit.day,
        .date.dayofweek = dayofweek(UYEAR_FROM_YEAR(date_time.unit.year + WATCH_RTC_REFERENCE_YEAR), date_time.unit.month, date_time.unit.day),
        .date.month = date_time.unit.month,
        .date.year = UYEAR_FROM_YEAR(date_time.unit.year + WATCH_RTC_REFERENCE_YEAR),
        .time.hour = date_time.unit.hour,
        .time.minute = date_time.unit.minute,
        .time.second = date_time.unit.second
    };
}

static bool is_sleep_window(void);

static watch_buzzer_volume_t _movement_effective_signal_volume(void) {
    if (is_sleep_window() && movement_is_quiet_hours_whisper_enabled()) {
        return WATCH_BUZZER_VOLUME_WHISPER;
    }
    return movement_signal_volume();
}

static watch_buzzer_volume_t _movement_get_buzzer_volume(movement_buzzer_priority_t priority) {
    switch (priority) {
        case BUZZER_PRIORITY_BUTTON:
            return movement_button_volume();
        case BUZZER_PRIORITY_SIGNAL:
            return _movement_effective_signal_volume();
        case BUZZER_PRIORITY_ALARM:
            return movement_alarm_volume();
        default:
            return WATCH_BUZZER_VOLUME_LOUD;
    }
}

static void _movement_set_top_of_minute_alarm() {
    uint32_t counter = watch_rtc_get_counter();
    uint32_t next_minute_counter;
    watch_date_time_t date_time = watch_rtc_get_date_time();
    uint32_t freq = watch_rtc_get_frequency();
    uint32_t half_freq = freq >> 1;
    uint32_t subsecond_mask = freq - 1;
    uint32_t ticks_per_minute = watch_rtc_get_ticks_per_minute();

    // get the counter at the last second tick
    next_minute_counter = counter & (~subsecond_mask);
    // add/subtract half second shift to sync up second tick with the 1Hz interrupt
    next_minute_counter += (counter & subsecond_mask) >= half_freq ? half_freq : -half_freq;
    // counter at the next top of the minute
    next_minute_counter += (60 - date_time.unit.second) * freq;

    // Since the minute alarm is very important, double/triple check to make sure that it will fire.
    // These are theoretical corner cases that probably can't even happen, but since we do a subtraction
    // above I wanna be certain that we don't schedule the next alarm at a counter value just before the
    // current counter, which would result in the alarm firing after more than one year.
    // This should be robust to the counter overflow, and we should ever iterate once at most.
    if (next_minute_counter == counter) {
        next_minute_counter += ticks_per_minute;
    }

    while ((next_minute_counter - counter) > ticks_per_minute) {
        next_minute_counter += ticks_per_minute;
    }

    movement_volatile_state.minute_counter = next_minute_counter;

    watch_rtc_register_comp_callback_no_schedule(cb_minute_alarm_fired, next_minute_counter, MINUTE_TIMEOUT);
    movement_volatile_state.schedule_next_comp = true;
}

static bool _movement_update_dst_offset_cache(void) {
    uzone_t local_zone;
    udatetime_t udate_time;
    bool dst_changed = false;
    watch_date_time_t system_date_time = watch_rtc_get_date_time();

    for (uint8_t i = 0; i < NUM_ZONE_NAMES; i++) {
        unpack_zone(&zone_defns[i], "", &local_zone);
        watch_date_time_t date_time = watch_utility_date_time_convert_zone(system_date_time, 0, local_zone.offset.hours * 3600 + local_zone.offset.minutes * 60);

        if (!!local_zone.rules_len) {
            // if local zone has DST rules, we need to see if DST applies.
            udate_time = _movement_convert_date_time_to_udate(date_time);
            uoffset_t offset;
            get_current_offset(&local_zone, &udate_time, &offset);
            int8_t new_offset = (offset.hours * 60 + offset.minutes) / 15;
            if (_movement_dst_offset_cache[i] != new_offset) {
                _movement_dst_offset_cache[i] = new_offset;
                dst_changed = true;
            }
        } else {
            // otherwise set the cache to a constant value that indicates no DST check needs to be performed.
            _movement_dst_offset_cache[i] = TIMEZONE_DOES_NOT_OBSERVE;
        }
    }

    return dst_changed;
}

static inline void _movement_reset_inactivity_countdown(void) {
    rtc_counter_t counter = watch_rtc_get_counter();
    uint32_t freq = watch_rtc_get_frequency();

    watch_rtc_register_comp_callback_no_schedule(
        cb_resign_timeout_interrupt,
        counter + movement_timeout_inactivity_deadlines[movement_state.settings.bit.to_interval] * freq,
        RESIGN_TIMEOUT
    );

    movement_volatile_state.enter_sleep_mode = false;

    watch_rtc_register_comp_callback_no_schedule(
        cb_sleep_timeout_interrupt,
        counter + movement_le_inactivity_deadlines[movement_state.settings.bit.le_interval] * freq,
        SLEEP_TIMEOUT
    );

    movement_volatile_state.schedule_next_comp = true;
}

static inline void _movement_disable_inactivity_countdown(void) {
    watch_rtc_disable_comp_callback_no_schedule(RESIGN_TIMEOUT);
    watch_rtc_disable_comp_callback_no_schedule(SLEEP_TIMEOUT);
    movement_volatile_state.schedule_next_comp = true;
}

static void _movement_renew_top_of_minute_alarm(void) {
    // Renew the alarm for a minute from the previous one (ensures no drift)
    movement_volatile_state.minute_counter += watch_rtc_get_ticks_per_minute();
    watch_rtc_register_comp_callback_no_schedule(cb_minute_alarm_fired, movement_volatile_state.minute_counter, MINUTE_TIMEOUT);
    movement_volatile_state.schedule_next_comp = true;
}

// Forward declarations -- defined after app_loop (depends on sleep helpers below).
static void _movement_handle_accelerometer_wake(void);
static bool is_sleep_window(void);

static uint32_t _movement_get_accelerometer_events() {
    uint32_t accelerometer_events = 0;

    uint8_t int_src = lis2dw_get_interrupt_source();

    if (int_src & LIS2DW_REG_ALL_INT_SRC_DOUBLE_TAP) {
        accelerometer_events |= 1 << EVENT_DOUBLE_TAP;
        // Wake display on tap
        _movement_reset_inactivity_countdown();
    }

    if (int_src & LIS2DW_REG_ALL_INT_SRC_SINGLE_TAP) {
        accelerometer_events |= 1 << EVENT_SINGLE_TAP;
        // Wake display on tap
        _movement_reset_inactivity_countdown();
    }

    return accelerometer_events;
}

static void _movement_handle_button_presses(uint32_t pending_events) {
    bool any_up = false;
    bool any_down = false;
    bool any_long = false;

    movement_button_t* buttons[3] = {
        &movement_volatile_state.mode_button,
        &movement_volatile_state.light_button,
        &movement_volatile_state.alarm_button
    };

    uint32_t button_events_masks[3] = {
        _movement_mode_button_events_mask,
        _movement_light_button_events_mask,
        _movement_alarm_button_events_mask,
    };

    for (uint8_t i = 0; i < 3; i++) {
        movement_button_t* button = buttons[i];

        // If a button down occurred
        if (pending_events & (1 << button->down_event)) {
            watch_rtc_register_comp_callback_no_schedule(button->cb_longpress, button->down_timestamp + MOVEMENT_LONG_PRESS_TICKS, button->timeout_index);
            any_down = true;
            // this button's events will start getting passed to the face
            movement_volatile_state.passthrough_events &= ~button_events_masks[i];
        }

        // If a long press occurred
        if (pending_events & (1 << (button->down_event + 2))) {
            watch_rtc_register_comp_callback_no_schedule(button->cb_longpress, button->down_timestamp + MOVEMENT_REALLY_LONG_PRESS_TICKS, button->timeout_index);
            any_long = true;
        }

        // If a really long press occurred
        if (pending_events & (1 << (button->down_event + 4))) {
            watch_rtc_register_comp_callback_no_schedule(button->cb_longpress, button->down_timestamp + MOVEMENT_MAX_LONG_PRESS_TICKS, button->timeout_index);
            any_long = true;
        }

        // If a button up or button long up occurred
        if (pending_events & (
            (1 << (button->down_event + 1)) |
            (1 << (button->down_event + 3))
            // (1 << (button->down_event + 5))
        )) {
            // We cancel the timeout if it hasn't fired yet
            watch_rtc_disable_comp_callback_no_schedule(button->timeout_index);
            any_up = true;
        }
    }

    if (any_down) {
        // force alarm off if the user pressed a button.
        watch_buzzer_abort_sequence();

        // Delay auto light off if the user is still interacting with the watch.
        if (movement_state.light_on) {
            movement_illuminate_led();
        }
    }

    if (any_down || any_up || any_long) {
        _movement_reset_inactivity_countdown();
        movement_volatile_state.schedule_next_comp = true;
    }
}

static void _movement_service_motion_fifo(bool allow_upshift);

static void _movement_steps_load_from_flash(void) {
    motion_gait_hist_t tmp;
    if (filesystem_file_exists("steps.bin") &&
        filesystem_read_file("steps.bin", (char *)&tmp, sizeof(tmp)) &&
        motion_gait_hist_validate(&tmp)) {
        movement_state.motion_gait_hist = tmp;
    } else {
        motion_gait_hist_init((motion_gait_hist_t *)&movement_state.motion_gait_hist);
    }
}

static void _movement_steps_save_to_flash(void) {
    motion_gait_hist_seal((motion_gait_hist_t *)&movement_state.motion_gait_hist);
    filesystem_write_file("steps.bin", (char *)&movement_state.motion_gait_hist, sizeof(motion_gait_hist_t));
}

bool movement_has_lis2dw(void) {
    return movement_state.has_lis2dw;
}

const motion_gait_state_t *movement_get_motion_gait(void) {
    return (const motion_gait_state_t *)&movement_state.motion_gait;
}

const motion_gait_hist_t *movement_get_motion_gait_hist(void) {
    return (const motion_gait_hist_t *)&movement_state.motion_gait_hist;
}

#ifdef PHASE_ENGINE_ENABLED
static uint8_t _movement_local_weekday_mon0(watch_date_time_t dt) {
    uint8_t wd = watch_utility_get_iso8601_weekday_number(
        dt.unit.year + WATCH_RTC_REFERENCE_YEAR, dt.unit.month, dt.unit.day);
    return (wd >= 1u && wd <= 7u) ? (uint8_t)(wd - 1u) : 0u;
}

static void _movement_routine_load_from_flash(void) {
    routine_schedule_t tmp_sched;
    if (filesystem_file_exists("routine.bin") &&
        filesystem_read_file("routine.bin", (char *)&tmp_sched, sizeof(tmp_sched)) &&
        routine_schedule_validate(&tmp_sched)) {
        movement_state.routine_sched = tmp_sched;
    } else {
        movement_active_hours_t ah = movement_get_active_hours();
        routine_schedule_init_default((routine_schedule_t *)&movement_state.routine_sched,
                                      ah.bit.start_quarter_hours, ah.bit.end_quarter_hours);
    }
    routine_live_init((routine_live_t *)&movement_state.routine_live,
                      (const routine_schedule_t *)&movement_state.routine_sched);

    routine_hist_t hist;
    if (filesystem_file_exists("rout_log.bin") &&
        filesystem_read_file("rout_log.bin", (char *)&hist, sizeof(hist)) &&
        routine_hist_validate(&hist)) {
        movement_state.routine_live.valid_days = hist.count;
        if (hist.count >= 14u) movement_state.routine_live.phase = ROUTINE_PHASE_LOCKED;
        else if (hist.count >= 4u) movement_state.routine_live.phase = ROUTINE_PHASE_CALIBRATING;
    }
}

static void _movement_routine_save_schedule(void) {
    routine_schedule_seal((routine_schedule_t *)&movement_state.routine_sched);
    filesystem_write_file("routine.bin", (char *)&movement_state.routine_sched, sizeof(routine_schedule_t));
}

const routine_schedule_t *movement_get_routine_schedule(void) {
    return (const routine_schedule_t *)&movement_state.routine_sched;
}

const routine_live_t *movement_get_routine_live(void) {
    return (const routine_live_t *)&movement_state.routine_live;
}

void movement_set_routine_schedule(const routine_schedule_t *sched) {
    if (!sched) return;
    routine_schedule_t copy = *sched;
    routine_schedule_seal(&copy);
    if (!routine_schedule_validate(&copy)) return;
    movement_state.routine_sched = copy;
    _movement_routine_save_schedule();

    // Mirror ER (Wake) and SL (Sleep Curfew) into Active Hours (BKUP[2] + env_cfg.bin)
    movement_active_hours_t ah = movement_get_active_hours();
    ah.bit.start_quarter_hours = copy.wk_qh[ROUTINE_ANCHOR_ER];
    ah.bit.end_quarter_hours = copy.wk_qh[ROUTINE_ANCHOR_SL];
    ah.bit.enabled = true;
    movement_set_active_hours(ah);
    movement_sync_env_config();
}

void movement_routine_ack_drift(void) {
    routine_ack_drift((routine_live_t *)&movement_state.routine_live);
}

void movement_routine_adopt_baseline(void) {
    routine_schedule_t copy = movement_state.routine_sched;
    routine_adopt_baseline((routine_live_t *)&movement_state.routine_live, &copy);
    movement_set_routine_schedule(&copy);
}
#endif

// Dual-Rate Adaptive LIS2DW12 FIFO drain (1.6 Hz idle -> 25 Hz active gait/bouts -> auto-downshift).
static void _movement_service_motion_fifo(bool allow_upshift) {
    if (!movement_state.has_lis2dw || !movement_state.motion_gait.initialized) return;
#ifdef I2C_SERCOM
    lis2dw_fifo_t fifo;
    memset(&fifo, 0, sizeof(fifo));
    lis2dw_read_fifo(&fifo, LIS2DW_FIFO_TIMEOUT);
    if (fifo.count > 0) {
        motion_sample_t samples[32];
        uint8_t n = (fifo.count > 32) ? 32u : (uint8_t)fifo.count;
        for (uint8_t i = 0; i < n; i++) {
            samples[i].x = fifo.readings[i].x;
            samples[i].y = fifo.readings[i].y;
            samples[i].z = fifo.readings[i].z;
        }
        motion_gait_process_batch((motion_gait_state_t *)&movement_state.motion_gait,
                                  samples, n,
                                  (motion_odr_mode_t)movement_state.motion_gait.odr_mode);
    }

    // Apply adaptive ODR transitions
    if (allow_upshift && movement_state.motion_gait.want_high_rate &&
        movement_state.motion_gait.odr_mode != MOTION_ODR_ACTIVE_25HZ) {
        lis2dw_set_data_rate(LIS2DW_DATA_RATE_25_HZ);
        movement_state.motion_gait.odr_mode = MOTION_ODR_ACTIVE_25HZ;
    } else if (!movement_state.motion_gait.want_high_rate &&
               movement_state.motion_gait.odr_mode != MOTION_ODR_IDLE_1_6HZ) {
        lis2dw_set_data_rate(LIS2DW_DATA_RATE_LOWEST);
        movement_state.motion_gait.odr_mode = MOTION_ODR_IDLE_1_6HZ;
    }
#else
    (void)allow_upshift;
#endif
}

static void _symp_apply_dither_step(bool sample_temp);

static void _movement_handle_top_of_minute(void) {
    watch_date_time_t date_time = watch_rtc_get_date_time();

    // Update DST offset cache at top of hour (avoids scanning 41 zones every 30 min)
    if (date_time.unit.minute == 0) {
        _movement_update_dst_offset_cache();
    }

    // Breguet Pendule Sympathique + Harrison H4 thermal parabola: 10-min sigma-delta dither
    if (date_time.unit.minute % 10 == 0) {
        _symp_apply_dither_step(true);
    }

    // Use local time for all circadian, active-hours, and sleep-window boundaries
    watch_date_time_t local_dt = movement_get_local_date_time();
    
    // Stream 4: Commit sleep orientation log once at end-of-sleep (protects RWWEE wear budget)
    if (movement_state.has_lis2dw) {
        movement_active_hours_t active_hours = movement_get_active_hours();
        uint8_t sleep_end_hour = active_hours.bit.start_quarter_hours / 4;
        uint8_t sleep_end_min = (active_hours.bit.start_quarter_hours % 4) * 15;
        bool is_end_of_sleep = (active_hours.bit.enabled &&
                                local_dt.unit.hour == sleep_end_hour &&
                                local_dt.unit.minute == sleep_end_min);
        if (is_end_of_sleep) {
            sleep_tracking_save_to_flash();
        }
    }

    for(uint8_t i = 0; i < MOVEMENT_NUM_FACES; i++) {
        // For each face that offers an advisory...
        if (watch_faces[i].advise != NULL) {
            // ...we ask for one.
            movement_watch_face_advisory_t advisory = watch_faces[i].advise(watch_face_contexts[i]);

            // If it wants a background task...
            if (advisory.wants_background_task) {
                // we give it one. pretty straightforward!
                movement_event_t background_event = { EVENT_BACKGROUND_TASK, 0 };
                watch_faces[i].loop(background_event, watch_face_contexts[i]);
            }

            // TODO: handle other advisory types
        }
    }
    
    // Dual-Rate Adaptive LIS2DW12 FIFO top-of-minute drain (1.6 Hz idle -> 5s HDCZA + ENMO)
    // and midnight steps/bouts rollup (runs independently of PHASE_ENGINE_ENABLED).
    if (movement_state.has_lis2dw) {
#ifdef I2C_SERCOM
        bool reenable_i2c_fifo = movement_volatile_state.is_sleeping;
        if (reenable_i2c_fifo) watch_enable_i2c();
#endif
        _movement_service_motion_fifo(!is_sleep_window());
#ifdef I2C_SERCOM
        if (reenable_i2c_fifo) watch_disable_i2c();
#endif
    }
    {
        static uint8_t last_steps_day = 0xFFu;
        if (last_steps_day != 0xFFu && last_steps_day != local_dt.unit.day) {
            motion_gait_midnight_rollup((motion_gait_state_t *)&movement_state.motion_gait,
                                        (motion_gait_hist_t *)&movement_state.motion_gait_hist);
            _movement_steps_save_to_flash();
        }
        last_steps_day = local_dt.unit.day;
    }

    // Sleep Tracking Session Management
    // Track state transitions to start/end sleep sessions
    static bool was_in_sleep_window = false;
    bool now_in_sleep_window = is_sleep_window();
    
    // 1-minute Cole-Kripke + Phase 4E actigraphy epoch classification while sleep session is active
    if (global_sleep_tracker.tracking_active) {
        uint16_t epoch_activity = 0;
        uint8_t epoch_light = 0;
#ifdef PHASE_ENGINE_ENABLED
        epoch_activity = movement_state.sensors.epoch_movement_count;
        movement_state.sensors.epoch_movement_count = 0;
        uint16_t lux = sensors_get_lux((const struct sensor_state_t *)&movement_state.sensors);
        epoch_light = (lux > 255) ? 255u : (uint8_t)lux;
        // Record two 30-second actigraphy epochs per minute (works in both Active and LE sleep)
        sleep_data_record_epoch((sleep_telemetry_state_t *)&movement_state.sleep_telemetry,
                                (uint8_t)((epoch_activity + 1u) / 2u));
        sleep_data_record_epoch((sleep_telemetry_state_t *)&movement_state.sleep_telemetry,
                                (uint8_t)(epoch_activity / 2u));
#endif
        bool epoch_asleep = sleep_tracker_classify_epoch(&global_sleep_tracker, epoch_activity, epoch_light);
        sleep_tracker_update_metrics(&global_sleep_tracker, epoch_asleep);
    }

    if (now_in_sleep_window && !was_in_sleep_window) {
        // Entering sleep window (e.g., 23:00) - start new session
        sleep_tracker_start_session(&global_sleep_tracker);
#ifdef PHASE_ENGINE_ENABLED
        sleep_data_reset_night((sleep_telemetry_state_t *)&movement_state.sleep_telemetry);
        movement_state.sensors.epoch_movement_count = 0;
#endif
        last_sleep_tick = watch_rtc_get_counter();
        sleep_minute_counter = 0;
    } else if (!now_in_sleep_window && was_in_sleep_window) {
        // Leaving sleep window (e.g., 04:00) - end session
        sleep_tracker_end_session(&global_sleep_tracker);
#ifdef PHASE_ENGINE_ENABLED
        sleep_data_finalize_night((sleep_telemetry_state_t *)&movement_state.sleep_telemetry);
        // Wire wake onset into metrics engine (fixes metric_wk and powers ultradian tracking)
        if (global_sleep_tracker.sleep_offset_time != 0) {
            watch_date_time_t wake_dt = watch_utility_date_time_from_unix_time(
                global_sleep_tracker.sleep_offset_time,
                movement_get_current_timezone_offset()
            );
            metrics_set_wake_onset((metrics_engine_t *)&movement_state.metrics, wake_dt.unit.hour, wake_dt.unit.minute);
        } else {
            metrics_set_wake_onset((metrics_engine_t *)&movement_state.metrics, local_dt.unit.hour, local_dt.unit.minute);
        }
#endif
        
        // Export completed night data to Circadian Score system
        if (global_sleep_tracker.total_sleep_minutes > 0) {
            // Calculate derived metrics
            uint16_t total_minutes = global_sleep_tracker.total_sleep_minutes + 
                                    global_sleep_tracker.total_wake_minutes;
            uint8_t efficiency = (total_minutes > 0) ? 
                (global_sleep_tracker.total_sleep_minutes * 100 / total_minutes) : 0;
            uint8_t light_quality = (total_minutes > 0) ?
                (global_sleep_tracker.total_dark_minutes * 100 / total_minutes) : 0;
            
            circadian_sleep_night_t night = {
                .onset_timestamp = global_sleep_tracker.sleep_onset_time,
                .offset_timestamp = global_sleep_tracker.sleep_offset_time,
                .duration_min = global_sleep_tracker.total_sleep_minutes,
                .efficiency = efficiency,
                .waso_min = global_sleep_tracker.total_wake_minutes,
                .awakenings = global_sleep_tracker.num_awakenings,
                .light_quality = light_quality,
                .valid = true
            };
            
            // Load circadian data if not initialized
            if (!circadian_data_initialized) {
                circadian_data_load_from_flash(&global_circadian_data);
                circadian_data_initialized = true;
            }
            
            // Add night and persist
            circadian_data_add_night(&global_circadian_data, &night);
        }
    }
    
    was_in_sleep_window = now_in_sleep_window;

#ifdef PHASE_ENGINE_ENABLED
    // Honor runtime Phase Engine ON/OFF toggle from Settings face (BKUP[3])
    if (movement_get_reserved().bit.phase_engine_enabled) {
        // Horarium transition cues (fires once per anchor boundary, never nags)
        if (movement_state.routine_sched.flags & ROUTINE_FLAG_CUES_ENABLED) {
            uint16_t cur_min = (uint16_t)local_dt.unit.hour * 60u + (uint16_t)local_dt.unit.minute;
            bool is_free_now = routine_is_free_day(
                (const routine_schedule_t *)&movement_state.routine_sched,
                _movement_local_weekday_mon0(local_dt));
            for (uint8_t a = 0; a < ROUTINE_NUM_ANCHORS; a++) {
                if (a == ROUTINE_ANCHOR_AC && !(movement_state.routine_sched.flags & ROUTINE_FLAG_A3_CHIME)) {
                    continue; // A3 (AC) silent by default unless wearer opts in
                }
                uint16_t target_min = (uint16_t)routine_schedule_effective_qh(
                    (const routine_schedule_t *)&movement_state.routine_sched, a, is_free_now) * 15u;
                if (cur_min == target_min) {
                    if (a == ROUTINE_ANCHOR_SL) {
                        // Curfew: gentle whisper descent cue
                        movement_play_phase_tone(3);
                    } else if (movement_chime_should_sound()) {
                        uint8_t z = (a == ROUTINE_ANCHOR_ER) ? 0u :
                                    (a == ROUTINE_ANCHOR_SO) ? 1u :
                                    (a == ROUTINE_ANCHOR_AC) ? 2u : 3u;
                        movement_play_phase_tone(z);
                    }
                    break;
                }
            }
        }

        // Phase 3: Update metrics engine every 15 minutes
        movement_state.metric_tick_count++;

        // Phase 4E: Latch hourly boundaries across minutes so the 15-minute
        // update block never misses an hourly or midnight rollover.
        static uint8_t last_telemetry_hour = 255;  // Initialize to invalid hour
        static bool hourly_tick_pending = false;
        if (last_telemetry_hour != local_dt.unit.hour) {
            last_telemetry_hour = local_dt.unit.hour;
            hourly_tick_pending = true;
        }

        if (movement_state.metric_tick_count < 15) {
            // Sample lux every 5 min when awake (or every 5 min if tracking sleep; skip confirmed sleep storms)
            if ((movement_state.metric_tick_count % 5 == 0) &&
                (!now_in_sleep_window || global_sleep_tracker.tracking_active)) {
                sensors_sample_lux((struct sensor_state_t *)&movement_state.sensors);
            }
            if (sensors_get_lux((const struct sensor_state_t *)&movement_state.sensors) > 10 &&
                movement_state.sensors.hourly_light_minutes < 60) {
                movement_state.sensors.hourly_light_minutes++;
            }
        } else {
            movement_state.metric_tick_count = 0;

            // Temporarily re-enable I2C if waking inside deep sleep (SDA/SCL pins are disabled in sleep)
#ifdef I2C_SERCOM
            bool reenable_i2c = movement_volatile_state.is_sleeping && movement_state.has_lis2dw;
            if (reenable_i2c) watch_enable_i2c();
#endif
            // PR #65 + #66: Full sensor update (motion + lux + temperature)
            sensors_update((struct sensor_state_t *)&movement_state.sensors);
#ifdef I2C_SERCOM
            if (reenable_i2c) watch_disable_i2c();
#endif
            if (sensors_get_lux((const struct sensor_state_t *)&movement_state.sensors) > 10 &&
                movement_state.sensors.hourly_light_minutes < 60) {
                movement_state.sensors.hourly_light_minutes++;
            }

            // Accumulate daily activity from gravity-subtracted ENMO motion intensity (mg)
            uint16_t motion_delta = sensors_get_motion_intensity((const struct sensor_state_t *)&movement_state.sensors) / 4;
            uint32_t next_activity = (uint32_t)movement_state.cumulative_activity + motion_delta;
            movement_state.cumulative_activity = (next_activity > UINT16_MAX) ? UINT16_MAX : (uint16_t)next_activity;

            // Gather current sensor readings with true local day-of-year (1-366)
            uint8_t hour = local_dt.unit.hour;
            uint8_t minute = local_dt.unit.minute;
            uint16_t day_of_year = watch_utility_days_since_new_year(
                local_dt.unit.year + WATCH_RTC_REFERENCE_YEAR,
                local_dt.unit.month,
                local_dt.unit.day
            );
            if (day_of_year < 1) day_of_year = 1;
            if (day_of_year > 366) day_of_year = 366;

            // phase_compute expects current hourly activity density in [0..1000] normalized to personal baseline
            // (instead of monotonically growing cumulative_activity, which mismatched the diurnal bell curve).
            uint8_t wk_base = wk_baseline_get_per_hour((const wk_baseline_t *)&movement_state.wk_baseline);
            if (wk_base < 8u) wk_base = 8u;
            uint32_t hourly_cnt = (uint32_t)sensors_get_hourly_movement_count((const struct sensor_state_t *)&movement_state.sensors);
            uint32_t density = (hourly_cnt * 500UL) / (uint32_t)wk_base;
            if (density < motion_delta) density = motion_delta;
            uint16_t activity_level = (density > 1000UL) ? 1000u : (uint16_t)density;
            int16_t temp_c10 = (int16_t)sensors_get_temperature_c10((const struct sensor_state_t *)&movement_state.sensors);
            uint16_t light_lux = sensors_get_lux((const struct sensor_state_t *)&movement_state.sensors);
            homebase_entry_t effective_homebase;
            homebase_get_effective_entry(day_of_year, &effective_homebase);
            const homebase_entry_t *homebase = &effective_homebase;

            // Compute phase score from real sensor data (Phase 4E/4F integration)
            uint16_t phase_score = phase_compute((phase_state_t *)&movement_state.phase,
                                                 hour,
                                                 day_of_year,
                                                 activity_level,
                                                 temp_c10,
                                                 light_lux);

            // Update metrics engine with real homebase entry
            metrics_update((metrics_engine_t *)&movement_state.metrics,
                          (const struct sensor_state_t *)&movement_state.sensors,
                          hour, minute, day_of_year,
                          (uint8_t)phase_score,
                          movement_state.cumulative_activity,
                          &global_circadian_data,
                          homebase,
                          movement_state.has_lis2dw);

            // Update playlist controller
            metrics_snapshot_t snapshot;
            metrics_get((const metrics_engine_t *)&movement_state.metrics, &snapshot);

            // Get previous zone before update
            phase_zone_t prev_zone = playlist_get_zone((const playlist_state_t *)&movement_state.playlist);

            // Phase 4F: Get active hours configuration for sleep mode enforcement
            movement_active_hours_t active_hours = movement_get_active_hours();

            // Clamp to valid range before division (96 quarter-hours = 24 hours)
            uint8_t start_qh = active_hours.bit.start_quarter_hours;
            uint8_t end_qh = active_hours.bit.end_quarter_hours;

            if (start_qh > 95) start_qh = 95;
            if (end_qh > 95) end_qh = 95;

            uint8_t active_start = start_qh / 4;  // Convert to hours
            uint8_t active_end = end_qh / 4;      // Convert to hours

            // Update playlist truthfully from time-of-day position within Active Hours
            // (decoupled from the 0-100 alignment score so high alignment at 2 PM stays Active, not Descent).
            phase_zone_t target_zone = playlist_zone_from_schedule(
                hour, minute, active_hours.bit.enabled, start_qh, end_qh);
            playlist_update_scheduled((playlist_state_t *)&movement_state.playlist, target_zone, &snapshot);

            // Zone transition handling: switch playlist face and play 5-limit JI Phase tone (gated by global chime)
            phase_zone_t new_zone = playlist_get_zone((const playlist_state_t *)&movement_state.playlist);
            if (new_zone != prev_zone) {
                if (movement_state.playlist_mode_active) {
                    uint8_t zone_face_idx = _movement_get_zone_face_index(new_zone);
                    movement_move_to_face(zone_face_idx);
                }
                movement_play_phase_tone((uint8_t)new_zone);
            }

            // Feed Routine Engine quarter-hour observation (passive Horarium anchor detection)
            {
                bool is_free_q = routine_is_free_day(
                    (const routine_schedule_t *)&movement_state.routine_sched,
                    _movement_local_weekday_mon0(local_dt));
                bool is_rest_q = motion_gait_is_resting_sib((const motion_gait_state_t *)&movement_state.motion_gait) ||
                                 is_confirmed_asleep();
                uint8_t q_motion = sensors_get_hourly_movement_count((const struct sensor_state_t *)&movement_state.sensors);
                bool bright_q = (light_lux >= 120u);
                uint16_t bmin_q = motion_gait_get_bout_minutes((const motion_gait_state_t *)&movement_state.motion_gait);
                routine_record_quarter_hour((routine_live_t *)&movement_state.routine_live,
                                            (const routine_schedule_t *)&movement_state.routine_sched,
                                            hour, minute, is_free_q, is_rest_q,
                                            (q_motion > 60u) ? 60u : q_motion,
                                            bright_q,
                                            (bmin_q > 255u) ? 255u : (uint8_t)bmin_q,
                                            movement_state.phase.off_wrist);
            }

            // Phase 4D: Detect anomalies and trigger chimes if needed
            phase_detect_anomalies((phase_state_t *)&movement_state.phase,
                                  snapshot.sd,
                                  snapshot.em,
                                  snapshot.energy,
                                  snapshot.comfort,
                                  hour,
                                  active_hours.bit.enabled,
                                  active_start,
                                  active_end);

            // Phase 4E: Accumulate telemetry once per hour (latched across 15-min boundary)
            if (hourly_tick_pending) {
                hourly_tick_pending = false;

                // Get current zone
                phase_zone_t current_zone = playlist_get_zone((const playlist_state_t *)&movement_state.playlist);

                // Get hourly sensor data
                uint8_t light_minutes = sensors_get_hourly_light_minutes((const struct sensor_state_t *)&movement_state.sensors);
                uint8_t motion_interrupts = sensors_get_hourly_movement_count((const struct sensor_state_t *)&movement_state.sensors);

                // Get battery voltage (in millivolts)
                uint16_t battery_mv = watch_get_vcc_voltage();

                static metrics_snapshot_t prev_snapshot = {0};
                static bool prev_snapshot_valid = false;
                static phase_zone_t prev_zone_hourly = 0;

                // Calculate dominant metric based on deviation from neutral
                dominant_metric_t dominant = (dominant_metric_t)metrics_get_dominant(&snapshot, current_zone);

                // Check if any anomaly fired this hour
                bool anomaly_fired = (movement_state.phase.anomaly_flags != ANOMALY_NONE);

                // Accumulate telemetry
                if (prev_snapshot_valid) {
                    sleep_data_accumulate_telemetry((sleep_telemetry_state_t *)&movement_state.sleep_telemetry,
                                                   hour,
                                                   current_zone,
                                                   prev_zone_hourly,
                                                   dominant,
                                                   anomaly_fired,
                                                   light_minutes,
                                                   motion_interrupts,
                                                   battery_mv,
                                                   snapshot.sd, prev_snapshot.sd,
                                                   snapshot.em, prev_snapshot.em,
                                                   snapshot.wk, prev_snapshot.wk,
                                                   snapshot.comfort, prev_snapshot.comfort);
                }

                // Save current snapshot for next hour
                prev_snapshot = snapshot;
                prev_snapshot_valid = true;
                prev_zone_hourly = current_zone;

                // Accumulate daily movement for 7-day rolling wk_baseline
                uint32_t next_daily_mv = (uint32_t)movement_state.daily_movement_total + (uint32_t)motion_interrupts;
                movement_state.daily_movement_total = (next_daily_mv > UINT16_MAX) ? UINT16_MAX : (uint16_t)next_daily_mv;

                // Reset hourly sensor counters
                sensors_reset_hourly_counters((struct sensor_state_t *)&movement_state.sensors);

                // Reset daily accumulators at midnight (hour 0)
                if (hour == 0) {
                    wk_baseline_update_daily((wk_baseline_t *)&movement_state.wk_baseline,
                                             movement_state.daily_movement_total);
                    movement_state.daily_movement_total = 0;
                    movement_state.cumulative_activity = 0;
                    sleep_data_reset_daily_telemetry((sleep_telemetry_state_t *)&movement_state.sleep_telemetry);

                    // Routine Engine midnight rollup (loads 14-day log to stack -> 1 flash write/day)
                    uint16_t prev14_doy = (day_of_year > 14u) ? (uint16_t)(day_of_year - 14u) : (uint16_t)(365u + day_of_year - 14u);
                    homebase_entry_t hb_prev14;
                    homebase_get_effective_entry(prev14_doy, &hb_prev14);
                    // Dawn shift is half of negative daylight change (more daylight = earlier dawn)
                    int16_t d_sunrise_14d = (int16_t)(((int32_t)hb_prev14.expected_daylight_min - (int32_t)homebase->expected_daylight_min) / 2);
                    uint8_t yest_wd = (uint8_t)((_movement_local_weekday_mon0(local_dt) + 6u) % 7u);
                    bool was_free_yest = routine_is_free_day((const routine_schedule_t *)&movement_state.routine_sched, yest_wd);

                    routine_hist_t hist_buf;
                    if (!(filesystem_file_exists("rout_log.bin") &&
                          filesystem_read_file("rout_log.bin", (char *)&hist_buf, sizeof(hist_buf)) &&
                          routine_hist_validate(&hist_buf))) {
                        routine_hist_init(&hist_buf);
                    }
                    routine_midnight_rollup((routine_live_t *)&movement_state.routine_live,
                                            &hist_buf,
                                            (const routine_schedule_t *)&movement_state.routine_sched,
                                            was_free_yest,
                                            d_sunrise_14d);
                    filesystem_write_file("rout_log.bin", (char *)&hist_buf, sizeof(hist_buf));
                }
            }
        }
    }
#endif

}

static void _movement_handle_scheduled_tasks(void) {
    watch_date_time_t date_time = watch_rtc_get_date_time();
    uint8_t num_active_tasks = 0;

    for(uint8_t i = 0; i < MOVEMENT_NUM_FACES; i++) {
        if (scheduled_tasks[i].reg) {
            if (scheduled_tasks[i].reg <= date_time.reg) {
                scheduled_tasks[i].reg = 0;
                movement_event_t background_event = { EVENT_BACKGROUND_TASK, 0 };
                watch_faces[i].loop(background_event, watch_face_contexts[i]);
                // check if loop scheduled a new task
                if (scheduled_tasks[i].reg) {
                    num_active_tasks++;
                }
            } else {
                num_active_tasks++;
            }
        }
    }

    if (num_active_tasks == 0) {
        movement_state.has_scheduled_background_task = false;
    } else {
        _movement_reset_inactivity_countdown();
    }
}

void movement_request_tick_frequency(uint8_t freq) {
    // Movement requires at least a 1 Hz tick.
    // If we are asked for an invalid frequency, default back to 1 Hz.
    if (freq == 0 || __builtin_popcount(freq) != 1) freq = 1;

    // disable all periodic callbacks
    watch_rtc_disable_matching_periodic_callbacks(0xFF);

    // this left-justifies the period in a 32-bit integer.
    uint32_t tmp = (freq & 0xFF) << 24;
    // now we can count the leading zeroes to get the value we need.
    // 0x01 (1 Hz) will have 7 leading zeros for PER7. 0x80 (128 Hz) will have no leading zeroes for PER0.
    uint8_t per_n = __builtin_clz(tmp);

    movement_state.tick_frequency = freq;
    movement_state.tick_pern = per_n;

    // Never arm periodic RTC tick interrupts while inside deep sleep (_sleep_mode_app_loop)
    if (!movement_volatile_state.is_sleeping) {
        watch_rtc_register_periodic_callback(cb_tick, freq);
    }
}

static void _movement_resolve_backlight_rgb(uint8_t *out_r, uint8_t *out_g, uint8_t *out_b) {
    uint8_t r = movement_state.settings.bit.led_red_color | (movement_state.settings.bit.led_red_color << 4);
    uint8_t g = movement_state.settings.bit.led_green_color | (movement_state.settings.bit.led_green_color << 4);
    uint8_t b = movement_state.settings.bit.led_blue_color | (movement_state.settings.bit.led_blue_color << 4);

#ifdef PHASE_ENGINE_ENABLED
    if (movement_get_reserved().bit.phase_engine_enabled &&
        movement_is_circadian_spectral_led_enabled()) {
        phase_zone_t zone = playlist_get_zone((const playlist_state_t *)&movement_state.playlist);
        bool night = is_sleep_window();

        // Circadian spectral backlight: capped Red PWM (perceptually ~80%, -37% CR2016 sag)
        // Amber (Emergence/Active) -> Deep 2200K (Momentum) -> 630nm Red (Descent/Sleep)
        if (night || zone == ZONE_DESCENT) {
            r = 160; g = 0; b = 0;
        } else if (zone == ZONE_MOMENTUM) {
            r = 160; g = 56; b = 0;
        } else {
            r = 160; g = 94; b = 0;
        }

        // Ambient-adaptive dimming (Pro ALS-PT19 photopic sensor, or soft ember in sleep window)
        uint8_t scale = 100;
#ifdef HAS_IR_SENSOR
        if (sensors_is_lux_healthy((const struct sensor_state_t *)&movement_state.sensors)) {
            uint16_t lux = sensors_get_lux((const struct sensor_state_t *)&movement_state.sensors);
            if (lux > 250) {
                scale = 30; // Bright daylight: save CR2016 current
            } else if (lux < 5) {
                scale = night ? 25 : 40;
            } else if (lux < 100) {
                scale = night ? 40 : 70;
            }
        } else if (night) {
            scale = 35;
        }
#else
        if (night) {
            scale = 35;
        }
#endif
        if (scale < 100) {
            r = (uint8_t)(((uint16_t)r * scale) / 100u);
            g = (uint8_t)(((uint16_t)g * scale) / 100u);
            b = (uint8_t)(((uint16_t)b * scale) / 100u);
            if (r < 40) r = 40; // Always keep a clearly legible dark-adapted ember
        }
    }
#endif

    *out_r = r;
    *out_g = g;
    *out_b = b;
}

void movement_illuminate_led(void) {
    if (movement_state.settings.bit.led_duration != 0b111) {
        uint8_t r, g, b;
        _movement_resolve_backlight_rgb(&r, &g, &b);
        movement_state.light_on = true;
        
#ifdef SMOOTH_LED_FADE
        // Disarm TC0 fade ISR before mutating target/step, then arm fade-in and start TC0 on demand
        movement_volatile_state.led_fade.mode = 0;
        movement_volatile_state.led_fade.step = 0;
        movement_volatile_state.led_fade.target_r = r;
        movement_volatile_state.led_fade.target_g = g;
        movement_volatile_state.led_fade.target_b = b;
        watch_set_led_color_rgb(0, 0, 0);
        movement_volatile_state.led_fade.mode = 1;  // fade-in (300ms, 20 steps @ 64 Hz)
        watch_led_fade_start();
#else
        // Instant-on (original behavior)
        watch_set_led_color_rgb(r, g, b);
#endif
        
        if (movement_state.settings.bit.led_duration == 0) {
            // Do nothing it'll be turned off on button release
        } else {
            // Set a timeout to turn off the light
            rtc_counter_t counter = watch_rtc_get_counter();
            uint32_t freq = watch_rtc_get_frequency();
            watch_rtc_register_comp_callback_no_schedule(
                cb_led_timeout_interrupt,
                counter + (movement_state.settings.bit.led_duration * 2 - 1) * freq,
                LED_TIMEOUT
            );
            movement_volatile_state.schedule_next_comp = true;
        }
    }
}

void movement_force_led_on(uint8_t red, uint8_t green, uint8_t blue) {
    // this is hacky, we need a way for watch faces to set an arbitrary color and prevent Movement from turning it right back off.
    movement_state.light_on = true;
#ifdef SMOOTH_LED_FADE
    movement_volatile_state.led_fade.mode = 0;
    watch_led_fade_stop();
    movement_volatile_state.led_fade.target_r = red;
    movement_volatile_state.led_fade.target_g = green;
    movement_volatile_state.led_fade.target_b = blue;
#endif
    watch_set_led_color_rgb(red, green, blue);
    // The led will stay on until movement_force_led_off is called, so disable the led timeout in case we were in the middle of it.
    watch_rtc_disable_comp_callback_no_schedule(LED_TIMEOUT);
    movement_volatile_state.schedule_next_comp = true;
}

void movement_force_led_off(void) {
    // The led timeout probably already triggered, but still disable just in case we are switching off the light by other means
    watch_rtc_disable_comp_callback_no_schedule(LED_TIMEOUT);
    movement_volatile_state.schedule_next_comp = true;
    
#ifdef SMOOTH_LED_FADE
    if (movement_state.light_on) {
        // Disarm TC0 fade ISR before mutating step/target, then arm fade-out last
        movement_volatile_state.led_fade.mode = 0;
        movement_volatile_state.led_fade.step = 0;
        // Fallback to settings color only if target was never captured (all zero)
        if (movement_volatile_state.led_fade.target_r == 0 &&
            movement_volatile_state.led_fade.target_g == 0 &&
            movement_volatile_state.led_fade.target_b == 0) {
            movement_volatile_state.led_fade.target_r = movement_state.settings.bit.led_red_color | (movement_state.settings.bit.led_red_color << 4);
            movement_volatile_state.led_fade.target_g = movement_state.settings.bit.led_green_color | (movement_state.settings.bit.led_green_color << 4);
            movement_volatile_state.led_fade.target_b = movement_state.settings.bit.led_blue_color | (movement_state.settings.bit.led_blue_color << 4);
        }
        movement_volatile_state.led_fade.mode = 2;  // fade-out (500ms, 32 steps @ 64 Hz)
        watch_led_fade_start();
        // Note: movement_state.light_on will be set to false and TC0 stopped when fade completes
    } else {
        movement_volatile_state.led_fade.mode = 0;
        watch_led_fade_stop();
        watch_set_led_off();
    }
#else
    // Instant-off (original behavior)
    movement_state.light_on = false;
    watch_set_led_off();
#endif
}

bool movement_default_loop_handler(movement_event_t event) {
    switch (event.event_type) {
        case EVENT_MODE_BUTTON_UP:
            movement_move_to_next_face();
            break;
        case EVENT_LIGHT_BUTTON_DOWN:
            movement_illuminate_led();
            break;
        case EVENT_LIGHT_BUTTON_UP:
        case EVENT_LIGHT_LONG_UP:
            if (movement_state.settings.bit.led_duration == 0) {
                movement_force_led_off();
            }
            break;
        case EVENT_MODE_LONG_PRESS:
#ifdef PHASE_ENGINE_ENABLED
            // Phase 4D: Long-press MODE from any face → exit playlist mode if active
            if (movement_state.playlist_mode_active) {
                movement_state.playlist_mode_active = false;
                movement_move_to_face(0);  // Return to face 0 (wyoscan)
                break;
            }
#endif
            if (MOVEMENT_SECONDARY_FACE_INDEX && movement_state.current_face_idx == 0) {
                // From face 0 -> enter secondary
                movement_move_to_face(MOVEMENT_SECONDARY_FACE_INDEX);
            } else {
                // From any other face (primary, secondary, tertiary) -> return to face 0
                movement_move_to_face(0);
            }
            break;
        case EVENT_ALARM_LONG_PRESS:
        case EVENT_ALARM_REALLY_LONG_PRESS:
            // Long-press ALARM from face 0 -> generic tertiary navigation (available on all builds)
            // Also handles REALLY_LONG_PRESS for face-0 clocks (e.g. clock_face) that bind LONG_UP to chime.
            if (MOVEMENT_TERTIARY_FACE_INDEX && movement_state.current_face_idx == 0) {
                movement_move_to_face(MOVEMENT_TERTIARY_FACE_INDEX);
                break;
            }
#ifdef PHASE_ENGINE_ENABLED
            // Phase 4B: Long-press ALARM from clock face -> enter phase playlist mode
            if (movement_state.current_face_idx == MOVEMENT_CLOCK_FACE_INDEX &&
                MOVEMENT_TERTIARY_FACE_INDEX > 0) {
                movement_state.playlist_mode_active = true;

                // Jump to zone face for current zone
                phase_zone_t zone = playlist_get_zone((const playlist_state_t *)&movement_state.playlist);
                uint8_t zone_face_idx = _movement_get_zone_face_index(zone);
                movement_move_to_face(zone_face_idx);
            }
#endif
            break;
#ifdef PHASE_ENGINE_ENABLED
        case EVENT_ALARM_BUTTON_UP:
            // Phase 4B: If in playlist mode, short-press ALARM cycles through zone metrics
            if (movement_state.playlist_mode_active) {
                playlist_advance((playlist_state_t *)&movement_state.playlist);
                // Stay on the same zone face, metric changes internally via ALARM button
            }
            break;
#endif

        default:
            break;
    }

    return true;
}

#ifdef PHASE_ENGINE_ENABLED
/**
 * Get the watch face index for the current zone.
 * Uses generated PHASE_ZONE_FACE_*_INDEX macros (contiguous Tertiary layout by default)
 * with bounds-safe fallback if a custom build omits one or more zone faces.
 */
static uint8_t _movement_get_zone_face_index(phase_zone_t zone) {
    const uint8_t zone_to_face[4] = {
        PHASE_ZONE_FACE_EMERGENCE_INDEX,
        PHASE_ZONE_FACE_MOMENTUM_INDEX,
        PHASE_ZONE_FACE_ACTIVE_INDEX,
        PHASE_ZONE_FACE_DESCENT_INDEX,
    };
    if (zone < 4 && zone_to_face[zone] < MOVEMENT_NUM_FACES) {
        return zone_to_face[zone];
    }
    for (uint8_t i = 0; i < 4; i++) {
        if (zone_to_face[i] < MOVEMENT_NUM_FACES) {
            return zone_to_face[i];
        }
    }
    if (MOVEMENT_TERTIARY_FACE_INDEX > 0 && MOVEMENT_TERTIARY_FACE_INDEX < MOVEMENT_NUM_FACES) {
        return MOVEMENT_TERTIARY_FACE_INDEX;
    }
    return 0;
}
#endif


void movement_move_to_face(uint8_t watch_face_index) {
    if (watch_face_index >= MOVEMENT_NUM_FACES) {
        watch_face_index = 0;
    }
    movement_state.watch_face_changed = true;
    movement_state.next_face_idx = watch_face_index;
}

void movement_move_to_next_face(void) {
    uint8_t cur = (uint8_t)movement_state.current_face_idx;
    uint8_t sec = MOVEMENT_SECONDARY_FACE_INDEX;
    uint8_t ter = MOVEMENT_TERTIARY_FACE_INDEX;
    uint8_t num = (uint8_t)MOVEMENT_NUM_FACES;

    // Determine exact [start, end) tier span regardless of whether sec < ter or ter < sec
    uint8_t tier_start = 0;
    uint8_t tier_end = num;
    if (sec > 0 && sec < num) {
        if (cur >= sec && sec >= tier_start) tier_start = sec;
        if (sec > cur && sec < tier_end) tier_end = sec;
    }
    if (ter > 0 && ter < num) {
        if (cur >= ter && ter >= tier_start) tier_start = ter;
        if (ter > cur && ter < tier_end) tier_end = ter;
    }

    uint8_t next_idx = (uint8_t)((cur + 1 < tier_end) ? (cur + 1) : tier_start);
    movement_move_to_face(next_idx);
}

void movement_schedule_background_task(watch_date_time_t date_time) {
    movement_schedule_background_task_for_face(movement_state.current_face_idx, date_time);
}

void movement_cancel_background_task(void) {
    movement_cancel_background_task_for_face(movement_state.current_face_idx);
}

void movement_schedule_background_task_for_face(uint8_t watch_face_index, watch_date_time_t date_time) {
    watch_date_time_t now = watch_rtc_get_date_time();
    if (date_time.reg > now.reg) {
        movement_state.has_scheduled_background_task = true;
        scheduled_tasks[watch_face_index].reg = date_time.reg;
    }
}

void movement_cancel_background_task_for_face(uint8_t watch_face_index) {
    scheduled_tasks[watch_face_index].reg = 0;
    bool other_tasks_scheduled = false;
    for(uint8_t i = 0; i < MOVEMENT_NUM_FACES; i++) {
        if (scheduled_tasks[i].reg != 0) {
            other_tasks_scheduled = true;
            break;
        }
    }
    movement_state.has_scheduled_background_task = other_tasks_scheduled;
}

void movement_request_sleep(void) {
    movement_volatile_state.enter_sleep_mode = true;
}

void movement_request_wake() {
    movement_volatile_state.exit_sleep_mode = true;
    _movement_reset_inactivity_countdown();
}

void cb_buzzer_start(void) {
    movement_volatile_state.is_buzzing = true;
}

void cb_buzzer_stop(void) {
    movement_volatile_state.is_buzzing = false;
    movement_volatile_state.pending_sequence_priority = 0;
}

void movement_play_note(watch_buzzer_note_t note, uint16_t duration_ms) {
    static int8_t single_note_sequence[3];

    single_note_sequence[0] = note;
    // 64 ticks per second for the tc0
    // Each tick is approximately 15ms
    uint16_t duration = duration_ms / 15;
    if (duration > 127) duration = 127;
    single_note_sequence[1] = (int8_t)duration;
    single_note_sequence[2] = 0;

    movement_play_sequence(single_note_sequence, BUZZER_PRIORITY_BUTTON);
}

#ifdef SIGNAL_TUNE_USES_RAW_SOURCE
static bool _signal_raw_source(uint16_t position, void *userdata, uint16_t *period, uint16_t *duration) {
    const signal_raw_step_t *seq = (const signal_raw_step_t *)userdata;
    if (!seq || seq[position].ticks == 0) {
        *period = 0;
        *duration = 0;
        return true;
    }
    *period = seq[position].period_us;
    *duration = seq[position].ticks;
    return false;
}

static void _movement_play_raw_signal(watch_buzzer_raw_source_t src, void *userdata, watch_buzzer_volume_t vol) {
    if (movement_is_quiet_muted()) {
        return;
    }
    if (BUZZER_PRIORITY_SIGNAL < movement_volatile_state.pending_sequence_priority) {
        return;
    }

    if (movement_volatile_state.is_sleeping) {
#ifndef MOVEMENT_LOW_ENERGY_MODE_FORBIDDEN
        movement_volatile_state.pending_sequence_priority = BUZZER_PRIORITY_SIGNAL;
        movement_volatile_state.has_pending_sequence = false;
        _pending_sequence = NULL;
        movement_volatile_state.has_pending_env_source = false;
        _pending_env_source = NULL;
        _pending_env_userdata = NULL;
        _pending_raw_source = src;
        _pending_raw_userdata = userdata;
        _pending_raw_volume = vol;
        movement_volatile_state.has_pending_raw_source = true;
        movement_volatile_state.exit_sleep_mode = true;
#endif
    } else {
        watch_buzzer_play_raw_source_with_volume(src, userdata, NULL, vol);
        // Set priority AFTER play() so preemption abort's cb_buzzer_stop() cannot zero it
        movement_volatile_state.pending_sequence_priority = BUZZER_PRIORITY_SIGNAL;
    }
}
#endif

#if defined(SIGNAL_TUNE_USES_ENV_SOURCE) || defined(ALARM_TUNE_USES_ENV_SOURCE) || defined(SMART_ALARM_TUNE_USES_ENV_SOURCE)
static const uint8_t _signal_bell_lut[16] = {
    25, 21, 18, 15, 13, 11, 9, 8, 6, 5, 4, 3, 2, 2, 1, 1
};
static const uint8_t _signal_bowl_lut[16] = {
    2, 5, 9, 14, 20, 25, 23, 20, 17, 14, 11, 8, 6, 4, 2, 1
};

static bool _signal_env_source(uint16_t position, void *userdata, uint16_t *period, uint16_t *duration, uint8_t *duty) {
    const signal_env_note_t *seq = (const signal_env_note_t *)userdata;
    if (!seq) {
        *period = 0; *duration = 0; *duty = 0;
        return true;
    }
    uint16_t acc = 0;
    for (uint8_t i = 0; seq[i].ticks != 0; i++) {
        uint16_t next = (uint16_t)(acc + seq[i].ticks);
        if (position < next) {
            uint16_t k = (uint16_t)(position - acc);
            *duration = 1;
            if (seq[i].period_us == WATCH_BUZZER_PERIOD_REST) {
                *period = WATCH_BUZZER_PERIOD_REST;
                *duty = 0;
            } else {
                int16_t off = (k == 0) ? seq[i].glide0 : (k == 1 ? (int16_t)(seq[i].glide0 / 2) : 0);
                *period = (uint16_t)((int32_t)seq[i].period_us + off);
                if (seq[i].env_mode == SIGNAL_ENV_TICK_3PCT) {
                    *duty = 3;
                } else if (seq[i].env_mode == SIGNAL_ENV_FLAT) {
                    *duty = 25;
                } else {
                    uint8_t idx = (seq[i].ticks > 1)
                        ? (uint8_t)(((uint32_t)k * 15u) / (uint32_t)(seq[i].ticks - 1u))
                        : 0u;
                    *duty = (seq[i].env_mode == SIGNAL_ENV_BOWL_SWELL)
                        ? _signal_bowl_lut[idx]
                        : _signal_bell_lut[idx];
                }
            }
            return false;
        }
        acc = next;
    }
    *period = 0; *duration = 0; *duty = 0;
    return true;
}
#endif

#if defined(ALARM_TUNE_USES_ENV_SOURCE) || defined(SMART_ALARM_TUNE_USES_ENV_SOURCE)
static bool _alarm_repeat_env_source(uint16_t position, void *userdata, uint16_t *period, uint16_t *duration, uint8_t *duty) {
    const alarm_env_loop_t *loop = (const alarm_env_loop_t *)userdata;
    if (!loop || !loop->notes || loop->repeats == 0) {
        *period = 0; *duration = 0; *duty = 0;
        return true;
    }
    uint16_t cycle_ticks = 0;
    for (uint8_t i = 0; loop->notes[i].ticks != 0; i++) {
        cycle_ticks = (uint16_t)(cycle_ticks + loop->notes[i].ticks);
    }
    if (cycle_ticks == 0 || position >= (uint32_t)cycle_ticks * (uint32_t)loop->repeats) {
        *period = 0; *duration = 0; *duty = 0;
        return true;
    }
    return _signal_env_source((uint16_t)(position % cycle_ticks), (void *)loop->notes, period, duration, duty);
}
#endif

#if defined(SIGNAL_TUNE_USES_ENV_SOURCE) || defined(ALARM_TUNE_USES_ENV_SOURCE) || defined(SMART_ALARM_TUNE_USES_ENV_SOURCE) || defined(PHASE_ENGINE_ENABLED)
static void _movement_play_env_with_priority(watch_buzzer_env_source_t src, void *userdata, watch_buzzer_volume_t vol, movement_buzzer_priority_t priority) {
    if (priority == BUZZER_PRIORITY_SIGNAL && movement_is_quiet_muted()) {
        return;
    }
    if (priority < movement_volatile_state.pending_sequence_priority) {
        return;
    }

    if (movement_volatile_state.is_sleeping) {
#ifndef MOVEMENT_LOW_ENERGY_MODE_FORBIDDEN
        movement_volatile_state.pending_sequence_priority = priority;
        movement_volatile_state.has_pending_sequence = false;
        _pending_sequence = NULL;
        movement_volatile_state.has_pending_raw_source = false;
        _pending_raw_source = NULL;
        _pending_raw_userdata = NULL;
        _pending_env_source = src;
        _pending_env_userdata = userdata;
        _pending_env_volume = vol;
        movement_volatile_state.has_pending_env_source = true;
        movement_volatile_state.exit_sleep_mode = true;
#endif
    } else {
        watch_buzzer_play_env_source_with_volume(src, userdata, NULL, vol);
        movement_volatile_state.pending_sequence_priority = priority;
    }
}

#if defined(SIGNAL_TUNE_USES_ENV_SOURCE) || defined(PHASE_ENGINE_ENABLED)
static void _movement_play_env_signal(watch_buzzer_env_source_t src, void *userdata, watch_buzzer_volume_t vol) {
    _movement_play_env_with_priority(src, userdata, vol, BUZZER_PRIORITY_SIGNAL);
}
#endif
#endif

static void _movement_play_sequence_with_volume(int8_t *note_sequence, movement_buzzer_priority_t priority, watch_buzzer_volume_t vol) {
    // Global quiet mute silences non-alarm signals/chimes while keeping safety alarms audible.
    if (priority == BUZZER_PRIORITY_SIGNAL && movement_is_quiet_muted()) {
        return;
    }

    // Priority is used to ensure that lower priority sequences don't cancel higher priority ones
    // Priority order: alarm(2) > signal(1) > note(0)
    if (priority < movement_volatile_state.pending_sequence_priority) {
        return;
    }

    // The tcc is off during sleep, we can't play immediately.
    // Ask to wake up the watch.
    if (movement_volatile_state.is_sleeping) {
#ifndef MOVEMENT_LOW_ENERGY_MODE_FORBIDDEN
        movement_volatile_state.pending_sequence_priority = priority;
        movement_volatile_state.has_pending_raw_source = false;
        _pending_raw_source = NULL;
        _pending_raw_userdata = NULL;
        movement_volatile_state.has_pending_env_source = false;
        _pending_env_source = NULL;
        _pending_env_userdata = NULL;
        _pending_sequence = note_sequence;
        _pending_sequence_volume = vol;
        movement_volatile_state.has_pending_sequence = true;
        movement_volatile_state.exit_sleep_mode = true;
#endif
    } else {
        watch_buzzer_play_sequence_with_volume(note_sequence, NULL, vol);
        movement_volatile_state.pending_sequence_priority = priority;
    }
}

void movement_play_signal_at_volume(uint8_t hour, watch_buzzer_volume_t vol) {
    (void)hour;
#ifdef SIGNAL_TUNE_HOUR_AWARE
    uint8_t tier = (hour == 12u) ? 2u : (hour == 6u) ? 1u : (hour == 18u || hour == 0u) ? 3u : 0u;
    _movement_play_env_signal(_signal_env_source, (void *)signal_sonnerie_tiers[tier], vol);
#elif defined(SIGNAL_TUNE_PHASE_ORCHESTRAL)
#ifdef PHASE_ENGINE_ENABLED
    if (movement_get_reserved().bit.phase_engine_enabled) {
        uint8_t zone = (uint8_t)playlist_get_zone((const playlist_state_t *)&movement_state.playlist);
        void *userdata = NULL;
        watch_buzzer_volume_t eff_vol = vol;
        watch_buzzer_env_source_t src = psg_phase_ji_get_env_source(zone, &userdata, eff_vol, &eff_vol);
        _movement_play_env_signal(src, userdata, eff_vol);
        return;
    }
#endif
    _movement_play_env_signal(_signal_env_source, (void *)signal_env_tune, vol);
#elif defined(SIGNAL_TUNE_USES_ENV_SOURCE)
    _movement_play_env_signal(_signal_env_source, (void *)signal_env_tune, vol);
#elif defined(SIGNAL_TUNE_USES_RAW_SOURCE)
#ifdef SIGNAL_TUNE_FORCE_VOLUME
    _movement_play_raw_signal(_signal_raw_source, (void *)signal_raw_tune,
        (vol == WATCH_BUZZER_VOLUME_WHISPER) ? WATCH_BUZZER_VOLUME_WHISPER : SIGNAL_TUNE_FORCE_VOLUME);
#else
    _movement_play_raw_signal(_signal_raw_source, (void *)signal_raw_tune, vol);
#endif
#else
    _movement_play_sequence_with_volume(signal_tune, BUZZER_PRIORITY_SIGNAL, vol);
#endif
}

void movement_play_signal_for_hour(uint8_t hour) {
    movement_play_signal_at_volume(hour, _movement_effective_signal_volume());
}

void movement_play_signal(void) {
    movement_play_signal_for_hour(movement_get_local_date_time().unit.hour);
}

void movement_play_alarm(void) {
#if defined(ALARM_TUNE_USES_ENV_SOURCE)
    _movement_play_env_with_priority(_alarm_repeat_env_source, (void *)&alarm_env_loop, movement_alarm_volume(), BUZZER_PRIORITY_ALARM);
#elif defined(ALARM_TUNE_USES_SEQ)
    movement_play_sequence(alarm_custom_seq, BUZZER_PRIORITY_ALARM);
#else
    movement_play_sequence(alarm_tune, BUZZER_PRIORITY_ALARM);
#endif
}

bool movement_has_custom_alarm_tune(void) {
#ifdef ALARM_TUNE_CUSTOM_ACTIVE
    return true;
#else
    return false;
#endif
}

void movement_play_smart_alarm(void) {
#if defined(SMART_ALARM_TUNE_USES_ENV_SOURCE)
    _movement_play_env_with_priority(_alarm_repeat_env_source, (void *)&smart_alarm_env_loop, movement_alarm_volume(), BUZZER_PRIORITY_ALARM);
#elif defined(SMART_ALARM_TUNE_USES_CLASSIC)
    movement_play_sequence(alarm_tune, BUZZER_PRIORITY_ALARM);
#else
    movement_play_sequence(smart_alarm_custom_seq, BUZZER_PRIORITY_ALARM);
#endif
}

void movement_play_alarm_beeps(uint8_t rounds, watch_buzzer_note_t alarm_note) {
    // Ugly but necessary to avoid breaking backward compatibility with some faces.
    // Create an alarm tune on the fly with the specified note and repetition.
    static int8_t custom_alarm_tune[19];

    if (rounds == 0) rounds = 1;
    if (rounds > 20) rounds = 20;

    for (uint8_t i = 0; i < 9; i++) {
        uint8_t note_idx = i * 2;
        uint8_t duration_idx = note_idx + 1;

        int8_t note = alarm_tune[note_idx];
        int8_t duration = alarm_tune[duration_idx];

        if (note == BUZZER_NOTE_C8) {
            note = alarm_note;
        } else if (note < 0) {
            duration = rounds;
        }

        custom_alarm_tune[note_idx] = note;
        custom_alarm_tune[duration_idx] = duration;
    }

    custom_alarm_tune[18] = 0;

    movement_play_sequence(custom_alarm_tune, BUZZER_PRIORITY_ALARM);
}

void movement_play_sequence(int8_t *note_sequence, movement_buzzer_priority_t priority) {
    _movement_play_sequence_with_volume(note_sequence, priority, _movement_get_buzzer_volume(priority));
}

uint8_t movement_claim_backup_register(void) {
    // We use backup register 7 in watch_rtc to keep track of the reference time
    if (movement_state.next_available_backup_register >= 7) return 0;
    return movement_state.next_available_backup_register++;
}

int32_t movement_get_current_timezone_offset_for_zone(uint8_t zone_index) {
    int8_t cached_dst_offset = _movement_dst_offset_cache[zone_index];

    if (cached_dst_offset == TIMEZONE_DOES_NOT_OBSERVE) {
        // if time zone doesn't observe DST, we can just return the standard time offset from the zone definition.
        return (int32_t)zone_defns[zone_index].offset_inc_minutes * OFFSET_INCREMENT * 60;
    } else {
        // otherwise, we've precalculated the offset for this zone and can return it.
        return (int32_t)cached_dst_offset * OFFSET_INCREMENT * 60;
    }
}

int32_t movement_get_current_timezone_offset(void) {
    return movement_get_current_timezone_offset_for_zone(movement_state.settings.bit.time_zone);
}

int32_t movement_get_timezone_index(void) {
    return movement_state.settings.bit.time_zone;
}

void movement_set_timezone_index(uint8_t value) {
    if (value >= NUM_ZONE_NAMES) {
        return;
    }
    movement_state.settings.bit.time_zone = value;
    _movement_update_dst_offset_cache();
}

watch_date_time_t movement_get_utc_date_time(void) {
    return watch_rtc_get_date_time();
}

watch_date_time_t movement_get_date_time_in_zone(uint8_t zone_index) {
    int32_t offset = movement_get_current_timezone_offset_for_zone(zone_index);
    unix_timestamp_t timestamp = watch_rtc_get_unix_time();
    return watch_utility_date_time_from_unix_time(timestamp, offset);
}

watch_date_time_t movement_get_local_date_time(void) {
    static struct {
        unix_timestamp_t timestamp;
        int32_t offset;
        rtc_date_time_t datetime;
    } cached_date_time = {.datetime.reg = 0, .timestamp = 0, .offset = INT32_MIN};

    unix_timestamp_t timestamp = watch_rtc_get_unix_time();
    int32_t offset = movement_get_current_timezone_offset();

    if (timestamp != cached_date_time.timestamp || offset != cached_date_time.offset) {
        cached_date_time.timestamp = timestamp;
        cached_date_time.offset = offset;
        cached_date_time.datetime = watch_utility_date_time_from_unix_time(timestamp, offset);
    }

    return cached_date_time.datetime;
}

uint32_t movement_get_utc_timestamp(void) {
    return watch_rtc_get_unix_time();
}

void movement_set_utc_date_time(watch_date_time_t date_time) {
    movement_set_utc_timestamp(watch_utility_date_time_to_unix_time(date_time, 0));
}

void movement_set_local_date_time(watch_date_time_t date_time) {
    int32_t current_offset = movement_get_current_timezone_offset();
    movement_set_utc_timestamp(watch_utility_date_time_to_unix_time(date_time, current_offset));
}

void movement_set_utc_timestamp(uint32_t timestamp) {
    watch_rtc_set_unix_time(timestamp);

    // Manual time edits invalidate Breguet Sympathique anchor (prevents false trims)
    movement_reserved_t res = movement_get_reserved();
    if (!res.bit.symp_manual_dirty) {
        res.bit.symp_manual_dirty = true;
        movement_set_reserved(res);
    }

    // If the time was changed, the top of the minute alarm needs to be reset accordingly
    _movement_set_top_of_minute_alarm();

    // Refresh DST offset cache in case a DST boundary was crossed
    _movement_update_dst_offset_cache();
}


bool movement_button_should_sound(void) {
    return movement_state.settings.bit.button_should_sound;
}

void movement_set_button_should_sound(bool value) {
    movement_state.settings.bit.button_should_sound = value;
}

watch_buzzer_volume_t movement_button_volume(void) {
    return movement_state.settings.bit.button_volume;
}

void movement_set_button_volume(watch_buzzer_volume_t value) {
    movement_state.settings.bit.button_volume = value;
}

watch_buzzer_volume_t movement_signal_volume(void) {
    return movement_state.signal_volume;
}
void movement_set_signal_volume(watch_buzzer_volume_t value) {
    movement_state.signal_volume = value;
}

watch_buzzer_volume_t movement_alarm_volume(void) {
    return movement_state.alarm_volume;
}

void movement_set_alarm_volume(watch_buzzer_volume_t value) {
    movement_state.alarm_volume = value;
}

movement_clock_mode_t movement_clock_mode_24h(void) {
    return movement_state.settings.bit.clock_mode_24h ? MOVEMENT_CLOCK_MODE_24H : MOVEMENT_CLOCK_MODE_12H;
}

void movement_set_clock_mode_24h(movement_clock_mode_t value) {
    movement_state.settings.bit.clock_mode_24h = (value == MOVEMENT_CLOCK_MODE_24H);
}

bool movement_use_imperial_units(void) {
    return movement_state.settings.bit.use_imperial_units;
}

void movement_set_use_imperial_units(bool value) {
    movement_state.settings.bit.use_imperial_units = value;
}

uint8_t movement_get_fast_tick_timeout(void) {
    return movement_state.settings.bit.to_interval;
}

void movement_set_fast_tick_timeout(uint8_t value) {
    movement_state.settings.bit.to_interval = value;
}

uint8_t movement_get_low_energy_timeout(void) {
    return movement_state.settings.bit.le_interval;
}

void movement_set_low_energy_timeout(uint8_t value) {
    movement_state.settings.bit.le_interval = value;
}

movement_color_t movement_backlight_color(void) {
    return (movement_color_t) {
        .red = movement_state.settings.bit.led_red_color,
        .green = movement_state.settings.bit.led_green_color,
        .blue = movement_state.settings.bit.led_blue_color
    };
}

void movement_set_backlight_color(movement_color_t color) {
    movement_state.settings.bit.led_red_color = color.red;
    movement_state.settings.bit.led_green_color = color.green;
    movement_state.settings.bit.led_blue_color = color.blue;
}

uint8_t movement_get_backlight_dwell(void) {
    return movement_state.settings.bit.led_duration;
}

void movement_set_backlight_dwell(uint8_t value) {
    movement_state.settings.bit.led_duration = value;
}

void movement_store_settings(void) {
    movement_settings_t old_settings;
    filesystem_read_file("settings.u32", (char *)&old_settings, sizeof(movement_settings_t));
    if (movement_state.settings.reg != old_settings.reg) {
        filesystem_write_file("settings.u32", (char *)&movement_state.settings, sizeof(movement_settings_t));
    }
}

bool movement_alarm_enabled(void) {
    return movement_state.alarm_enabled;
}

void movement_set_alarm_enabled(bool value) {
    movement_state.alarm_enabled = value;
}

bool movement_enable_tap_detection_if_available(void) {
    if (movement_state.has_lis2dw) {
        // configure tap duration threshold and enable Z axis
        lis2dw_configure_tap_threshold(0, 0, 12, LIS2DW_REG_TAP_THS_Z_Z_AXIS_ENABLE);
        lis2dw_configure_tap_duration(2, 2, 2);

        // Configure for low power operation BEFORE ramping to 400 Hz
        // This ensures we stay in LP mode and achieve ~45-90µA instead of ~400µA
        lis2dw_set_mode(LIS2DW_MODE_LOW_POWER);
        lis2dw_set_low_power_mode(LIS2DW_LP_MODE_1);  // 12-bit, lowest power
        lis2dw_set_low_noise_mode(false);  // Low noise increases power consumption
        lis2dw_set_data_rate(LIS2DW_DATA_RATE_HP_400_HZ);  // 400 Hz needed for tap detection
        lis2dw_enable_double_tap();

        // Settling time (1 sample duration, i.e. 1/400Hz)
        delay_ms(3);

        // enable tap detection on INT1/A3.
        lis2dw_configure_int1(LIS2DW_CTRL4_INT1_SINGLE_TAP | LIS2DW_CTRL4_INT1_DOUBLE_TAP);

        return true;
    }

    return false;
}

bool movement_disable_tap_detection_if_available(void) {
    if (movement_state.has_lis2dw) {
        // Ramp data rate back down to the usual lowest rate to save power.
        lis2dw_set_low_noise_mode(false);
        lis2dw_set_data_rate(movement_state.accelerometer_background_rate);
        lis2dw_set_mode(LIS2DW_MODE_LOW_POWER);
        lis2dw_disable_double_tap();
        // ...disable Z axis (not sure if this is needed, does this save power?)...
        lis2dw_configure_tap_threshold(0, 0, 0, 0);

        return true;
    }

    return false;
}

lis2dw_data_rate_t movement_get_accelerometer_background_rate(void) {
    if (movement_state.has_lis2dw) return movement_state.accelerometer_background_rate;
    else return LIS2DW_DATA_RATE_POWERDOWN;
}

bool movement_set_accelerometer_background_rate(lis2dw_data_rate_t new_rate) {
    if (movement_state.has_lis2dw) {
        if (movement_state.accelerometer_background_rate != new_rate) {
            lis2dw_set_data_rate(new_rate);
            movement_state.accelerometer_background_rate = new_rate;

            return true;
        }
    }

    return false;
}

uint8_t movement_get_accelerometer_motion_threshold(void) {
    if (movement_state.has_lis2dw) return movement_state.accelerometer_motion_threshold;
    else return 0;
}

bool movement_set_accelerometer_motion_threshold(uint8_t new_threshold) {
    if (movement_state.has_lis2dw) {
        if (movement_state.accelerometer_motion_threshold != new_threshold) {
            lis2dw_configure_wakeup_threshold(new_threshold);
            movement_state.accelerometer_motion_threshold = new_threshold;

            return true;
        }
    }

    return false;
}

movement_active_hours_t movement_get_active_hours(void) {
    movement_active_hours_t settings;
    settings.reg = watch_get_backup_data(2);
    
    // Check if backup register is uninitialized (all zeros or all ones)
    // Initialize with defaults from movement_defaults.h
    if (settings.reg == 0 || settings.reg == 0xFFFFFFFF) {
        settings.bit.start_quarter_hours = MOVEMENT_DEFAULT_ACTIVE_HOURS_START;
        settings.bit.end_quarter_hours = MOVEMENT_DEFAULT_ACTIVE_HOURS_END;
        settings.bit.enabled = MOVEMENT_DEFAULT_ACTIVE_HOURS_ENABLED;
        settings.bit.reserved = 0;
        movement_set_active_hours(settings);
    }

    // Validate values are in range (0-95)
    if (settings.bit.start_quarter_hours > 95) settings.bit.start_quarter_hours = MOVEMENT_DEFAULT_ACTIVE_HOURS_START;
    if (settings.bit.end_quarter_hours > 95) settings.bit.end_quarter_hours = MOVEMENT_DEFAULT_ACTIVE_HOURS_END;
    
    return settings;
}

void movement_set_active_hours(movement_active_hours_t settings) {
    // Clamp values to valid range
    if (settings.bit.start_quarter_hours > 95) settings.bit.start_quarter_hours = 95;
    if (settings.bit.end_quarter_hours > 95) settings.bit.end_quarter_hours = 95;
    
    watch_store_backup_data(settings.reg, 2);
    // Keep circadian compliance reference synchronized immediately on runtime edit
    global_circadian_data.active_hours_start_min = (uint16_t)settings.bit.start_quarter_hours * 15u;
    global_circadian_data.active_hours_end_min = (uint16_t)settings.bit.end_quarter_hours * 15u;
}

#define MOVEMENT_RESERVED_LEGACY_MAGIC 0x5045u  // Legacy "PE" sentinel (bit 0 only)
#define MOVEMENT_RESERVED_V2_MAGIC     0x5046u  // Previous "PF" sentinel (bits 0..2 valid)
#define MOVEMENT_RESERVED_V3_MAGIC     0x5047u  // Previous "PG" sentinel (bits 0..5 valid)
#define MOVEMENT_RESERVED_INIT_MAGIC   0x5048u  // Extended "PH" sentinel (bits 0..6 valid)

movement_reserved_t movement_get_reserved(void) {
    movement_reserved_t settings;
    settings.reg = watch_get_backup_data(3);

    uint16_t magic = (uint16_t)(settings.reg >> 16);
    if (settings.reg == 0 || settings.reg == 0xFFFFFFFF ||
        (magic != MOVEMENT_RESERVED_INIT_MAGIC &&
         magic != MOVEMENT_RESERVED_V3_MAGIC &&
         magic != MOVEMENT_RESERVED_V2_MAGIC &&
         magic != MOVEMENT_RESERVED_LEGACY_MAGIC)) {
        settings.reg = ((uint32_t)MOVEMENT_RESERVED_INIT_MAGIC << 16);
        settings.bit.phase_engine_enabled = MOVEMENT_DEFAULT_PHASE_ENGINE_BOOT;
        settings.bit.circadian_spectral_led = MOVEMENT_DEFAULT_CIRCADIAN_SPECTRAL_LED;
        settings.bit.quiet_mute = MOVEMENT_DEFAULT_QUIET_MUTE;
        settings.bit.no_sweep = MOVEMENT_DEFAULT_NO_SWEEP;
        settings.bit.chime_enabled = MOVEMENT_DEFAULT_CHIME_ENABLED;
        settings.bit.symp_manual_dirty = false;
        settings.bit.quiet_hours_whisper = MOVEMENT_DEFAULT_QUIET_HOURS_WHISPER;
        movement_set_reserved(settings);
    } else if (magic == MOVEMENT_RESERVED_LEGACY_MAGIC) {
        bool pe_enabled = (bool)(settings.reg & 1u);
        settings.reg = ((uint32_t)MOVEMENT_RESERVED_INIT_MAGIC << 16);
        settings.bit.phase_engine_enabled = pe_enabled;
        settings.bit.circadian_spectral_led = MOVEMENT_DEFAULT_CIRCADIAN_SPECTRAL_LED;
        settings.bit.quiet_mute = MOVEMENT_DEFAULT_QUIET_MUTE;
        settings.bit.no_sweep = MOVEMENT_DEFAULT_NO_SWEEP;
        settings.bit.chime_enabled = MOVEMENT_DEFAULT_CHIME_ENABLED;
        settings.bit.symp_manual_dirty = false;
        settings.bit.quiet_hours_whisper = MOVEMENT_DEFAULT_QUIET_HOURS_WHISPER;
        movement_set_reserved(settings);
    } else if (magic == MOVEMENT_RESERVED_V2_MAGIC) {
        uint32_t low3 = settings.reg & 0x07u;
        settings.reg = ((uint32_t)MOVEMENT_RESERVED_INIT_MAGIC << 16) | low3;
        settings.bit.no_sweep = MOVEMENT_DEFAULT_NO_SWEEP;
        settings.bit.chime_enabled = MOVEMENT_DEFAULT_CHIME_ENABLED;
        settings.bit.symp_manual_dirty = false;
        settings.bit.quiet_hours_whisper = MOVEMENT_DEFAULT_QUIET_HOURS_WHISPER;
        movement_set_reserved(settings);
    } else if (magic == MOVEMENT_RESERVED_V3_MAGIC) {
        uint32_t low6 = settings.reg & 0x3Fu;
        settings.reg = ((uint32_t)MOVEMENT_RESERVED_INIT_MAGIC << 16) | low6;
        settings.bit.quiet_hours_whisper = MOVEMENT_DEFAULT_QUIET_HOURS_WHISPER;
        movement_set_reserved(settings);
    }

    return settings;
}

void movement_set_reserved(movement_reserved_t settings) {
    settings.reg = (settings.reg & 0x0000FFFFu) | ((uint32_t)MOVEMENT_RESERVED_INIT_MAGIC << 16);
    watch_store_backup_data(settings.reg, 3);
}

bool movement_is_circadian_spectral_led_enabled(void) {
    return movement_get_reserved().bit.circadian_spectral_led;
}

void movement_set_circadian_spectral_led_enabled(bool enabled) {
    movement_reserved_t res = movement_get_reserved();
    res.bit.circadian_spectral_led = enabled;
    movement_set_reserved(res);
}

bool movement_is_quiet_muted(void) {
    return movement_get_reserved().bit.quiet_mute;
}

void movement_set_quiet_muted(bool muted) {
    movement_reserved_t res = movement_get_reserved();
    res.bit.quiet_mute = muted;
    movement_set_reserved(res);
}

bool movement_is_no_sweep_enabled(void) {
    return movement_get_reserved().bit.no_sweep;
}

void movement_set_no_sweep_enabled(bool disabled) {
    movement_reserved_t res = movement_get_reserved();
    res.bit.no_sweep = disabled;
    movement_set_reserved(res);
}

bool movement_is_chime_enabled(void) {
    return movement_get_reserved().bit.chime_enabled;
}

void movement_set_chime_enabled(bool enabled) {
    movement_reserved_t res = movement_get_reserved();
    res.bit.chime_enabled = enabled;
    movement_set_reserved(res);
}

bool movement_is_quiet_hours_whisper_enabled(void) {
    return movement_get_reserved().bit.quiet_hours_whisper;
}

void movement_set_quiet_hours_whisper_enabled(bool enabled) {
    movement_reserved_t res = movement_get_reserved();
    res.bit.quiet_hours_whisper = enabled;
    movement_set_reserved(res);
}

bool movement_chime_should_sound(void) {
    return movement_is_chime_enabled() &&
           !movement_is_quiet_muted() &&
           (!is_sleep_window() || movement_is_quiet_hours_whisper_enabled());
}

const struct circadian_data_t* movement_get_circadian_data(void) {
    if (!circadian_data_initialized) {
        circadian_data_load_from_flash(&global_circadian_data);
        circadian_data_initialized = true;
    }
    return &global_circadian_data;
}

#ifdef PHASE_ENGINE_ENABLED
void movement_play_phase_tone(uint8_t zone_idx) {
    if (movement_is_quiet_muted() || !movement_is_chime_enabled()) {
        return;
    }
    if (is_sleep_window()) {
        // Silent 630nm Red optical ember pulse in sleep window (zero audio disruption)
#ifdef SMOOTH_LED_FADE
        if (!movement_volatile_state.is_sleeping) {
            movement_volatile_state.led_fade.mode = 0;
            movement_volatile_state.led_fade.step = 0;
            movement_volatile_state.led_fade.target_r = 64;
            movement_volatile_state.led_fade.target_g = 0;
            movement_volatile_state.led_fade.target_b = 0;
            movement_state.light_on = true;
            movement_volatile_state.led_fade.mode = 2; // gentle ember fade-out
            watch_led_fade_start();
        }
#endif
        return;
    }
    if (movement_volatile_state.is_buzzing) {
        return;
    }
    void *userdata = NULL;
    watch_buzzer_volume_t eff_vol = movement_signal_volume();
    watch_buzzer_env_source_t src = psg_phase_ji_get_env_source(zone_idx, &userdata, eff_vol, &eff_vol);
    _movement_play_env_signal(src, userdata, eff_vol);
}
#endif

// --- Unified Runtime Environment Config (env_cfg.bin + BKUP[0..3] mirror) ---

static movement_env_config_t _env_cfg;
static bool _env_cfg_loaded = false;

static uint8_t _env_cfg_crc8(const uint8_t *data, size_t len) {
    uint8_t crc = 0;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (uint8_t j = 0; j < 8; j++) {
            crc = (crc & 0x01u) ? (uint8_t)((crc >> 1) ^ 0x8Cu) : (uint8_t)(crc >> 1);
        }
    }
    return crc;
}

static bool _env_cfg_is_valid(const movement_env_config_t *cfg) {
    if (cfg->magic != MOVEMENT_ENV_CONFIG_MAGIC || cfg->version != MOVEMENT_ENV_CONFIG_VERSION) {
        return false;
    }
    if (cfg->timezone_index >= NUM_ZONE_NAMES) return false;
    if (cfg->latitude < -9000 || cfg->latitude > 9000) return false;
    if (cfg->longitude < -18000 || cfg->longitude > 18000) return false;
    if (cfg->mag_declination_deg10 < -1800 || cfg->mag_declination_deg10 > 1800) return false;
    if (cfg->lunitidal_min > 745 || cfg->tide_range_dm > 250) return false;
    if (cfg->active_start_qh > 95 || cfg->active_end_qh > 95) return false;
    uint8_t calc = _env_cfg_crc8((const uint8_t *)cfg, sizeof(movement_env_config_t) - 1);
    return (calc == cfg->crc8);
}

static void _env_cfg_persist_file(void) {
    _env_cfg.magic = MOVEMENT_ENV_CONFIG_MAGIC;
    _env_cfg.version = MOVEMENT_ENV_CONFIG_VERSION;
    _env_cfg.tide_station[3] = '\0';
    _env_cfg.crc8 = _env_cfg_crc8((const uint8_t *)&_env_cfg, sizeof(movement_env_config_t) - 1);

    movement_env_config_t existing = {0};
    if (!filesystem_file_exists("env_cfg.bin") ||
        !filesystem_read_file("env_cfg.bin", (char *)&existing, sizeof(movement_env_config_t)) ||
        memcmp(&existing, &_env_cfg, sizeof(movement_env_config_t)) != 0) {
        filesystem_write_file("env_cfg.bin", (char *)&_env_cfg, sizeof(movement_env_config_t));
    }
}

static void _env_cfg_sync_from_live_state(movement_env_config_t *cfg) {
    cfg->timezone_index = movement_state.settings.bit.time_zone;
    movement_active_hours_t ah = movement_get_active_hours();
    cfg->active_start_qh = ah.bit.start_quarter_hours;
    cfg->active_end_qh = ah.bit.end_quarter_hours;
    movement_reserved_t res = movement_get_reserved();

    uint8_t flags = 0;
    if (ah.bit.enabled) flags |= MOVEMENT_ENV_FLAG_ACTIVE_ENABLED;
    if (movement_state.settings.bit.clock_mode_24h) flags |= MOVEMENT_ENV_FLAG_CLOCK_24H;
    if (movement_state.settings.bit.use_imperial_units) flags |= MOVEMENT_ENV_FLAG_IMPERIAL;
    if (res.bit.circadian_spectral_led) flags |= MOVEMENT_ENV_FLAG_SPECTRAL_LED;
    if (res.bit.phase_engine_enabled) flags |= MOVEMENT_ENV_FLAG_PHASE_ENGINE;
    if (res.bit.quiet_mute) flags |= MOVEMENT_ENV_FLAG_QUIET_MUTE;
    if (movement_state.settings.bit.button_should_sound) flags |= MOVEMENT_ENV_FLAG_BUTTON_SOUND;
    if (res.bit.no_sweep) flags |= MOVEMENT_ENV_FLAG_NO_SWEEP;
    cfg->flags = flags;

    uint8_t flags2 = 0;
    if (res.bit.chime_enabled) flags2 |= MOVEMENT_ENV_FLAG2_CHIME_ENABLED;
    if (res.bit.quiet_hours_whisper) flags2 |= MOVEMENT_ENV_FLAG2_QUIET_WHISPER;
    cfg->flags2 = flags2;
}

typedef struct {
    uint32_t magic;
    uint8_t  version;
    uint8_t  timezone_index;
    int16_t  latitude;
    int16_t  longitude;
    int16_t  mag_declination_deg10;
    uint16_t lunitidal_min;
    uint16_t tide_range_dm;
    char     tide_station[4];
    uint8_t  active_start_qh;
    uint8_t  active_end_qh;
    uint8_t  flags;
    uint8_t  crc8;
} _movement_env_config_v1_t;

static bool _env_cfg_load_v1_compat(movement_env_config_t *out) {
    _movement_env_config_v1_t v1 = {0};
    if (!filesystem_read_file("env_cfg.bin", (char *)&v1, sizeof(v1))) return false;
    if (v1.magic != MOVEMENT_ENV_CONFIG_MAGIC || v1.version != 1u) return false;
    if (v1.timezone_index >= NUM_ZONE_NAMES) return false;
    if (v1.latitude < -9000 || v1.latitude > 9000) return false;
    if (v1.longitude < -18000 || v1.longitude > 18000) return false;
    if (v1.mag_declination_deg10 < -1800 || v1.mag_declination_deg10 > 1800) return false;
    if (v1.lunitidal_min > 745 || v1.tide_range_dm > 250) return false;
    if (v1.active_start_qh > 95 || v1.active_end_qh > 95) return false;
    if (_env_cfg_crc8((const uint8_t *)&v1, sizeof(v1) - 1) != v1.crc8) return false;
    memset(out, 0, sizeof(*out));
    out->magic = MOVEMENT_ENV_CONFIG_MAGIC;
    out->version = MOVEMENT_ENV_CONFIG_VERSION;
    out->timezone_index = v1.timezone_index;
    out->latitude = v1.latitude;
    out->longitude = v1.longitude;
    out->mag_declination_deg10 = v1.mag_declination_deg10;
    out->lunitidal_min = v1.lunitidal_min;
    out->tide_range_dm = v1.tide_range_dm;
    memcpy(out->tide_station, v1.tide_station, 4);
    out->active_start_qh = v1.active_start_qh;
    out->active_end_qh = v1.active_end_qh;
    out->flags = v1.flags;
    out->flags2 = (MOVEMENT_DEFAULT_CHIME_ENABLED ? MOVEMENT_ENV_FLAG2_CHIME_ENABLED : 0u) |
                  (MOVEMENT_DEFAULT_QUIET_HOURS_WHISPER ? MOVEMENT_ENV_FLAG2_QUIET_WHISPER : 0u);
    return true;
}

static void _env_cfg_init_or_load(void) {
    movement_env_config_t loaded = {0};
    bool ok = false;
    bool upgraded_v1 = false;
    if (filesystem_file_exists("env_cfg.bin")) {
        if (filesystem_read_file("env_cfg.bin", (char *)&loaded, sizeof(movement_env_config_t)) &&
            _env_cfg_is_valid(&loaded)) {
            ok = true;
        } else if (_env_cfg_load_v1_compat(&loaded)) {
            ok = true;
            upgraded_v1 = true;
        }
    }
    if (ok) {
        _env_cfg = loaded;
        _env_cfg_loaded = true;
        // Restore mirrored BKUP[1..3] registers if cleared across cold reset / battery swap
        movement_location_t loc;
        loc.bit.latitude = _env_cfg.latitude;
        loc.bit.longitude = _env_cfg.longitude;
        if (loc.reg != 0 && watch_get_backup_data(1) == 0) {
            watch_store_backup_data(loc.reg, 1);
        }
        uint32_t bkup2 = watch_get_backup_data(2);
        if (bkup2 == 0 || bkup2 == 0xFFFFFFFFu) {
            movement_active_hours_t ah = {0};
            ah.bit.start_quarter_hours = _env_cfg.active_start_qh;
            ah.bit.end_quarter_hours = _env_cfg.active_end_qh;
            ah.bit.enabled = (bool)(_env_cfg.flags & MOVEMENT_ENV_FLAG_ACTIVE_ENABLED);
            movement_set_active_hours(ah);
        }
        uint32_t bkup3 = watch_get_backup_data(3);
        uint16_t bkup3_magic = (uint16_t)(bkup3 >> 16);
        bool bkup3_known = (bkup3_magic == MOVEMENT_RESERVED_INIT_MAGIC ||
                            bkup3_magic == MOVEMENT_RESERVED_V3_MAGIC ||
                            bkup3_magic == MOVEMENT_RESERVED_V2_MAGIC ||
                            bkup3_magic == MOVEMENT_RESERVED_LEGACY_MAGIC);
        if (!bkup3_known) {
            movement_reserved_t res = {0};
            res.bit.phase_engine_enabled = (bool)(_env_cfg.flags & MOVEMENT_ENV_FLAG_PHASE_ENGINE);
            res.bit.circadian_spectral_led = (bool)(_env_cfg.flags & MOVEMENT_ENV_FLAG_SPECTRAL_LED);
            res.bit.quiet_mute = (bool)(_env_cfg.flags & MOVEMENT_ENV_FLAG_QUIET_MUTE);
            res.bit.no_sweep = (bool)(_env_cfg.flags & MOVEMENT_ENV_FLAG_NO_SWEEP);
            res.bit.chime_enabled = (bool)(_env_cfg.flags2 & MOVEMENT_ENV_FLAG2_CHIME_ENABLED);
            res.bit.quiet_hours_whisper = (bool)(_env_cfg.flags2 & MOVEMENT_ENV_FLAG2_QUIET_WHISPER);
            movement_set_reserved(res);
        } else if (upgraded_v1) {
            // Preserve live migrated BKUP[3] bits when upgrading env_cfg.bin v1 -> v2
            _env_cfg_sync_from_live_state(&_env_cfg);
            _env_cfg_persist_file();
        }
        return;
    }

    // Seed from build-time defaults, legacy location.u32 / BKUP[1], or compiled homebase
    memset(&_env_cfg, 0, sizeof(_env_cfg));
    _env_cfg.magic = MOVEMENT_ENV_CONFIG_MAGIC;
    _env_cfg.version = MOVEMENT_ENV_CONFIG_VERSION;
    _env_cfg.mag_declination_deg10 = MOVEMENT_DEFAULT_DECLINATION_DEG10;
    _env_cfg.lunitidal_min = MOVEMENT_DEFAULT_LUNITIDAL_MIN;
    _env_cfg.tide_range_dm = MOVEMENT_DEFAULT_TIDE_RANGE_DM;
    strncpy(_env_cfg.tide_station, MOVEMENT_DEFAULT_TIDE_STATION, 3);
    _env_cfg.tide_station[3] = '\0';

    movement_location_t loc = {0};
    loc.reg = watch_get_backup_data(1);
    if (loc.reg == 0 && filesystem_file_exists("location.u32")) {
        filesystem_read_file("location.u32", (char *)&loc.reg, sizeof(movement_location_t));
    }
    if (loc.reg == 0 && (MOVEMENT_DEFAULT_LATITUDE != 0 || MOVEMENT_DEFAULT_LONGITUDE != 0)) {
        loc.bit.latitude = MOVEMENT_DEFAULT_LATITUDE;
        loc.bit.longitude = MOVEMENT_DEFAULT_LONGITUDE;
    }
#ifdef PHASE_ENGINE_ENABLED
    if (loc.reg == 0 && (homebase_metadata.latitude_e6 != 0 || homebase_metadata.longitude_e6 != 0)) {
        loc.bit.latitude = (int16_t)(homebase_metadata.latitude_e6 / 10000);
        loc.bit.longitude = (int16_t)(homebase_metadata.longitude_e6 / 10000);
    }
#endif
    int16_t lat_v = (int16_t)loc.bit.latitude;
    int16_t lon_v = (int16_t)loc.bit.longitude;
    if (lat_v >= -9000 && lat_v <= 9000 &&
        lon_v >= -18000 && lon_v <= 18000) {
        _env_cfg.latitude = lat_v;
        _env_cfg.longitude = lon_v;
        if (loc.reg != 0) {
            watch_store_backup_data(loc.reg, 1);
        }
    }

    _env_cfg_sync_from_live_state(&_env_cfg);
    _env_cfg_loaded = true;
    _env_cfg_persist_file();
}

movement_location_t movement_get_location(void) {
    if (!_env_cfg_loaded) {
        _env_cfg_init_or_load();
    }
    movement_location_t loc = {0};
    loc.bit.latitude = _env_cfg.latitude;
    loc.bit.longitude = _env_cfg.longitude;
    if (loc.reg == 0) {
        loc.reg = watch_get_backup_data(1);
    }
    return loc;
}

void movement_set_location(movement_location_t location) {
    if (!_env_cfg_loaded) {
        _env_cfg_init_or_load();
    }
    int16_t lat_v = (int16_t)location.bit.latitude;
    int16_t lon_v = (int16_t)location.bit.longitude;
    if (lat_v < -9000 || lat_v > 9000 ||
        lon_v < -18000 || lon_v > 18000) {
        return;
    }
    _env_cfg.latitude = lat_v;
    _env_cfg.longitude = lon_v;
    watch_store_backup_data(location.reg, 1);

    // Keep legacy location.u32 in sync for any upstream/third-party face
    movement_location_t maybe_loc = {0};
    if (!filesystem_file_exists("location.u32") ||
        !filesystem_read_file("location.u32", (char *)&maybe_loc.reg, sizeof(movement_location_t)) ||
        maybe_loc.reg != location.reg) {
        filesystem_write_file("location.u32", (char *)&location.reg, sizeof(movement_location_t));
    }

    _env_cfg_sync_from_live_state(&_env_cfg);
    _env_cfg_persist_file();
}

void movement_get_env_config(movement_env_config_t *out) {
    if (out == NULL) return;
    if (!_env_cfg_loaded) {
        _env_cfg_init_or_load();
    }
    _env_cfg_sync_from_live_state(&_env_cfg);
    *out = _env_cfg;
}

bool movement_set_env_config(const movement_env_config_t *cfg) {
    if (cfg == NULL) return false;
    if (cfg->timezone_index >= NUM_ZONE_NAMES) return false;
    if (cfg->latitude < -9000 || cfg->latitude > 9000) return false;
    if (cfg->longitude < -18000 || cfg->longitude > 18000) return false;
    if (cfg->mag_declination_deg10 < -1800 || cfg->mag_declination_deg10 > 1800) return false;
    if (cfg->lunitidal_min > 745 || cfg->tide_range_dm > 250) return false;
    if (cfg->active_start_qh > 95 || cfg->active_end_qh > 95) return false;

    _env_cfg = *cfg;
    _env_cfg.tide_station[3] = '\0';
    _env_cfg_loaded = true;

    movement_set_timezone_index(_env_cfg.timezone_index);
    movement_state.settings.bit.clock_mode_24h = (bool)(_env_cfg.flags & MOVEMENT_ENV_FLAG_CLOCK_24H);
    movement_state.settings.bit.use_imperial_units = (bool)(_env_cfg.flags & MOVEMENT_ENV_FLAG_IMPERIAL);
    movement_state.settings.bit.button_should_sound = (bool)(_env_cfg.flags & MOVEMENT_ENV_FLAG_BUTTON_SOUND);
    movement_store_settings();

    movement_active_hours_t ah = movement_get_active_hours();
    ah.bit.start_quarter_hours = _env_cfg.active_start_qh;
    ah.bit.end_quarter_hours = _env_cfg.active_end_qh;
    ah.bit.enabled = (bool)(_env_cfg.flags & MOVEMENT_ENV_FLAG_ACTIVE_ENABLED);
    movement_set_active_hours(ah);

    movement_reserved_t res = movement_get_reserved();
    res.bit.phase_engine_enabled = (bool)(_env_cfg.flags & MOVEMENT_ENV_FLAG_PHASE_ENGINE);
    res.bit.circadian_spectral_led = (bool)(_env_cfg.flags & MOVEMENT_ENV_FLAG_SPECTRAL_LED);
    res.bit.quiet_mute = (bool)(_env_cfg.flags & MOVEMENT_ENV_FLAG_QUIET_MUTE);
    res.bit.no_sweep = (bool)(_env_cfg.flags & MOVEMENT_ENV_FLAG_NO_SWEEP);
    res.bit.chime_enabled = (bool)(_env_cfg.flags2 & MOVEMENT_ENV_FLAG2_CHIME_ENABLED);
    res.bit.quiet_hours_whisper = (bool)(_env_cfg.flags2 & MOVEMENT_ENV_FLAG2_QUIET_WHISPER);
    movement_set_reserved(res);

    movement_location_t loc;
    loc.bit.latitude = _env_cfg.latitude;
    loc.bit.longitude = _env_cfg.longitude;
    movement_set_location(loc);
    return true;
}

void movement_sync_env_config(void) {
    if (!_env_cfg_loaded) {
        _env_cfg_init_or_load();
    }
    _env_cfg_sync_from_live_state(&_env_cfg);
    _env_cfg_persist_file();
}

// --- Breguet Pendule Sympathique Auto-Regulation + Harrison H4 Thermal Parabola ---

#define SYMP_STATE_FILE "symp.bin"
#define SYMP_STEP_CAP_Q8 6711      // +-25.0 ppm per sync in Q8 FREQCORR LSBs
#define SYMP_BASE_CAP_Q8 21475     // +-80.0 ppm total envelope in Q8 FREQCORR LSBs
#define SYMP_OBS_CAP_Q8  26844     // +-100.0 ppm plausibility gate

static movement_symp_state_t _symp;
static bool _symp_loaded = false;
static int32_t _symp_dither_err_q8 = 0;
static int32_t _symp_last_thermal_q8 = 0;
static int16_t _symp_last_hw_corr = 0;

int32_t movement_symp_q8_to_cppm(int32_t q8) {
    // 1 Q8 = 10^6 / 2^28 = 0.00372529 ppm = 0.372529 cppm -> exact scale 24414 / 65536
    return (int32_t)(((int64_t)q8 * 24414LL) >> 16);
}

static bool _symp_is_valid(const movement_symp_state_t *s) {
    if (s->magic != MOVEMENT_SYMP_MAGIC || s->version != MOVEMENT_SYMP_VERSION) return false;
    if (s->mode > 2 || s->beta_num > 200) return false;
    if (s->base_q8 < -SYMP_BASE_CAP_Q8 || s->base_q8 > SYMP_BASE_CAP_Q8) return false;
    if (s->hist_head >= MOVEMENT_SYMP_HIST_MAX || s->hist_count > MOVEMENT_SYMP_HIST_MAX) return false;
    uint8_t calc = _env_cfg_crc8((const uint8_t *)s, sizeof(movement_symp_state_t) - 1);
    return (calc == s->crc8);
}

static void _symp_persist(void) {
    _symp.magic = MOVEMENT_SYMP_MAGIC;
    _symp.version = MOVEMENT_SYMP_VERSION;
    _symp.crc8 = _env_cfg_crc8((const uint8_t *)&_symp, sizeof(movement_symp_state_t) - 1);
    movement_symp_state_t existing = {0};
    if (!filesystem_file_exists(SYMP_STATE_FILE) ||
        !filesystem_read_file(SYMP_STATE_FILE, (char *)&existing, sizeof(movement_symp_state_t)) ||
        memcmp(&existing, &_symp, sizeof(movement_symp_state_t)) != 0) {
        filesystem_write_file(SYMP_STATE_FILE, (char *)&_symp, sizeof(movement_symp_state_t));
    }
}

static void _symp_init_or_load(bool cold_rtc_reset) {
    if (!_symp_loaded) {
        movement_symp_state_t loaded = {0};
        if (filesystem_file_exists(SYMP_STATE_FILE) &&
            filesystem_read_file(SYMP_STATE_FILE, (char *)&loaded, sizeof(movement_symp_state_t)) &&
            _symp_is_valid(&loaded)) {
            _symp = loaded;
        } else {
            memset(&_symp, 0, sizeof(_symp));
            _symp.magic = MOVEMENT_SYMP_MAGIC;
            _symp.version = MOVEMENT_SYMP_VERSION;
            _symp.mode = (uint8_t)MOVEMENT_DEFAULT_SYMP_MODE;
            _symp.beta_num = 94u; // -0.035 ppm/C^2 in Q8/1000
            _symp.t0_c10_offset = 0;
            _symp.anchor_subsec128 = 0xFFu;
            _symp.anchor_mode = _symp.mode;
        }
        _symp_loaded = true;
    }

    if (cold_rtc_reset) {
        movement_reserved_t res = movement_get_reserved();
        res.bit.symp_manual_dirty = true;
        movement_set_reserved(res);
    }

    // Restore learned crystal rate into hardware FREQCORR immediately on boot
    _symp_apply_dither_step(false);
}

static int32_t _symp_compute_thermal_q8(void) {
    if (_symp.mode != 2 || _symp.beta_num == 0) {
        return 0;
    }
    int32_t temp_c10 = 250;
#ifdef PHASE_ENGINE_ENABLED
    if (movement_state.sensors.initialized) {
        temp_c10 = (int32_t)sensors_get_temperature_c10((const struct sensor_state_t *)&movement_state.sensors);
    } else
#endif
    {
        float tc = movement_get_temperature();
        if (tc < -50.0f || tc > 85.0f) {
            return 0;
        }
        temp_c10 = (int32_t)(tc * 10.0f + (tc >= 0.0f ? 0.5f : -0.5f));
    }
    int32_t dt_c10 = temp_c10 - (250 + (int32_t)_symp.t0_c10_offset);
    if (dt_c10 < -600) dt_c10 = -600;
    if (dt_c10 > 600) dt_c10 = 600;
    return -((int32_t)_symp.beta_num * dt_c10 * dt_c10) / 1000;
}

static void _symp_apply_dither_step(bool sample_temp) {
    if (!_symp_loaded || _symp.mode == 0) {
        return;
    }
    if (sample_temp) {
        _symp_last_thermal_q8 = _symp_compute_thermal_q8();
    } else if (_symp.mode != 2) {
        _symp_last_thermal_q8 = 0;
    }
    int32_t acc = _symp.base_q8 + _symp_last_thermal_q8 + _symp_dither_err_q8;
    int32_t hw = (acc >= 0) ? ((acc + 128) >> 8) : -(((-acc) + 128) >> 8);
    if (hw > 127) hw = 127;
    if (hw < -127) hw = -127;
    _symp_dither_err_q8 = acc - (hw << 8);
    _symp_last_hw_corr = (int16_t)hw;
    watch_rtc_freqcorr_write((int16_t)(hw < 0 ? -hw : hw), (int16_t)(hw < 0 ? 1 : 0));
}

void movement_get_symp_state(movement_symp_state_t *out) {
    if (!out) return;
    if (!_symp_loaded) _symp_init_or_load(false);
    *out = _symp;
}

int16_t movement_symp_get_hw_corr(void) {
    return _symp_last_hw_corr;
}

int32_t movement_symp_get_thermal_q8(void) {
    return _symp_last_thermal_q8;
}

bool movement_set_symp_config(uint8_t mode, int8_t t0_c10_off, uint8_t beta_num, bool reset_trim) {
    if (mode > 2 || beta_num > 200) return false;
    if (!_symp_loaded) _symp_init_or_load(false);
    _symp.mode = mode;
    _symp.t0_c10_offset = t0_c10_off;
    _symp.beta_num = beta_num;
    if (reset_trim) {
        _symp.base_q8 = 0;
        _symp.sync_count = 0;
        _symp.hist_head = 0;
        _symp.hist_count = 0;
        _symp_dither_err_q8 = 0;
        memset(_symp.hist, 0, sizeof(_symp.hist));
    }
    if (mode == 0) {
        _symp_last_thermal_q8 = 0;
        _symp_last_hw_corr = 0;
        watch_rtc_freqcorr_write(0, 0);
    } else {
        _symp_apply_dither_step(true);
    }
    _symp_persist();
    return true;
}

void movement_sync_utc_timestamp_subsec(uint32_t utc, uint8_t subsec_128, uint8_t sync_flags) {
    if (!_symp_loaded) _symp_init_or_load(false);

    bool subsec_valid = (subsec_128 < 128) && ((sync_flags & MOVEMENT_SYMP_SYNC_SUBSEC_VALID) != 0);
    uint8_t eff_subsec = subsec_valid ? subsec_128 : 0xFFu;

    int64_t watch_ticks128 = watch_rtc_get_ticks128();
    int64_t true_ticks128 = ((int64_t)utc << 7) + (int64_t)(subsec_valid ? subsec_128 : 0);
    int64_t delta_ticks128 = watch_ticks128 - true_ticks128; // >0 = watch ran fast

    movement_reserved_t res = movement_get_reserved();
    bool dirty = res.bit.symp_manual_dirty;

    // Preserve phase & anchor on quick non-time config re-sync (<1h and |delta| < 0.25s)
    if (_symp.anchor_utc != 0 && !dirty &&
        (sync_flags & MOVEMENT_SYMP_SYNC_RESET_TRIM) == 0 &&
        utc >= _symp.anchor_utc && (utc - _symp.anchor_utc) < 3600UL &&
        delta_ticks128 > -32 && delta_ticks128 < 32) {
        return;
    }

    if (sync_flags & MOVEMENT_SYMP_SYNC_RESET_TRIM) {
        _symp.base_q8 = 0;
        _symp.sync_count = 0;
        _symp.hist_head = 0;
        _symp.hist_count = 0;
        _symp_dither_err_q8 = 0;
        memset(_symp.hist, 0, sizeof(_symp.hist));
    } else if (_symp.mode > 0 &&
               !dirty &&
               (sync_flags & MOVEMENT_SYMP_SYNC_NO_TRIM) == 0 &&
               _symp.anchor_utc != 0 &&
               _symp.anchor_mode == _symp.mode &&
               utc > _symp.anchor_utc) {
        uint32_t dt_sec = utc - _symp.anchor_utc;
        // Strict guardrails: 24h <= dt <= 180d, |delta_t| <= 120s (15360 ticks)
        if (dt_sec >= 86400UL && dt_sec <= (180UL * 86400UL) &&
            delta_ticks128 >= -15360 && delta_ticks128 <= 15360) {
            int64_t rate_err_q8 = (delta_ticks128 << 21) / (int64_t)dt_sec;
            if (rate_err_q8 >= -SYMP_OBS_CAP_Q8 && rate_err_q8 <= SYMP_OBS_CAP_Q8) {
                uint32_t tau0 = 604800UL; // 7d for legacy whole-second
                if (_symp.sync_count == 0) {
                    tau0 = 86400UL;       // 1d fast initial convergence
                } else if (subsec_valid && (sync_flags & MOVEMENT_SYMP_SYNC_TIME_IS_CAL)) {
                    tau0 = 259200UL;      // 3d time.is calibrated subsec
                } else if (subsec_valid) {
                    tau0 = 432000UL;      // 5d uncalibrated OS subsec
                }

                // Gain K = min(4/5, dt / (dt + tau0)) in integer Q16
                uint64_t k_q16 = ((uint64_t)dt_sec << 16) / ((uint64_t)dt_sec + (uint64_t)tau0);
                if (k_q16 > 52429ULL) k_q16 = 52429ULL; // 0.80 cap

                int64_t raw_step = (rate_err_q8 * (int64_t)k_q16) >> 16;
                if (raw_step > SYMP_STEP_CAP_Q8) raw_step = SYMP_STEP_CAP_Q8;
                if (raw_step < -SYMP_STEP_CAP_Q8) raw_step = -SYMP_STEP_CAP_Q8;

                int32_t next_base = _symp.base_q8 + (int32_t)raw_step;
                if (next_base > SYMP_BASE_CAP_Q8) next_base = SYMP_BASE_CAP_Q8;
                if (next_base < -SYMP_BASE_CAP_Q8) next_base = -SYMP_BASE_CAP_Q8;
                _symp.base_q8 = next_base;

                if (_symp.sync_count < 255) _symp.sync_count++;

                // Record residual into 10-entry Observatory Rate Graph ring buffer
                uint32_t dt_h = dt_sec / 3600UL;
                movement_symp_hist_entry_t *e = &_symp.hist[_symp.hist_head];
                e->dt_hours = (dt_h > 65535UL) ? 65535u : (uint16_t)dt_h;
                e->err_ticks128 = (int16_t)delta_ticks128;
                int32_t cppm = movement_symp_q8_to_cppm(_symp.base_q8);
                if (cppm > 32767) cppm = 32767;
                if (cppm < -32768) cppm = -32768;
                e->base_cppm = (int16_t)cppm;

                _symp.hist_head = (uint8_t)((_symp.hist_head + 1u) % MOVEMENT_SYMP_HIST_MAX);
                if (_symp.hist_count < MOVEMENT_SYMP_HIST_MAX) _symp.hist_count++;
            }
        }
    }

    // Apply authoritative UTC + subsecond phase alignment
    watch_rtc_set_unix_time_subsec(utc, eff_subsec);
    _movement_set_top_of_minute_alarm();
    _movement_reset_inactivity_countdown();
    _movement_update_dst_offset_cache();

    // Re-anchor cleanly and clear manual-dirty flag
    _symp.anchor_utc = utc;
    _symp.anchor_subsec128 = eff_subsec;
    _symp.anchor_mode = _symp.mode;
    if (res.bit.symp_manual_dirty) {
        res.bit.symp_manual_dirty = false;
        movement_set_reserved(res);
    }
    _symp_apply_dither_step(true);
    _symp_persist();
}

uint8_t movement_find_timezone_index_for_offset_min(int16_t offset_min) {
    uint8_t best_idx = UTZ_UTC;
    int32_t best_diff = INT32_MAX;
    int32_t target_sec = (int32_t)offset_min * 60;

    for (uint8_t i = 0; i < NUM_ZONE_NAMES; i++) {
        int32_t z_sec = movement_get_current_timezone_offset_for_zone(i);
        int32_t diff = z_sec - target_sec;
        if (diff < 0) diff = -diff;
        if (diff < best_diff) {
            best_diff = diff;
            best_idx = i;
            if (diff == 0) break;
        }
    }
    return best_idx;
}

bool movement_apply_config_tlv(const uint8_t *buf, uint8_t len) {
    if (buf == NULL || len < 2) {
        return false;
    }

    movement_env_config_t next_cfg;
    movement_get_env_config(&next_cfg);

    bool env_dirty = false;
    bool applied_any = false;
    uint32_t pending_utc = 0;
    uint8_t pending_subsec128 = 0xFFu;
    uint8_t pending_sync_flags = 0u;
    bool has_pending_utc = false;
    bool has_pending_symp = false;
    uint8_t pending_symp_mode = 0;
    int8_t pending_symp_t0 = 0;
    uint8_t pending_symp_beta = 94;
    bool pending_symp_reset = false;
    bool has_pending_chime = false;
    bool pending_chime_enabled = false;
#ifdef PHASE_ENGINE_ENABLED
    homebase_entry_t pending_fc[7];
    bool has_pending_fc = false;
    routine_schedule_t pending_routine;
    bool has_pending_routine = false;
#endif

    // Pass 1: validate entire TLV stream atomically before mutating state
    uint8_t pos = 0;
    while (pos < len) {
        if ((uint8_t)(len - pos) < 2) return false;
        uint8_t tag = buf[pos++];
        uint8_t vlen = buf[pos++];
        if (vlen > (uint8_t)(len - pos)) return false;
        const uint8_t *val = &buf[pos];
        pos = (uint8_t)(pos + vlen);

        switch (tag) {
            case MOVEMENT_CFG_TLV_TIME_UTC: {
                if (vlen != 5 && vlen != 7) return false;
                uint32_t ts = ((uint32_t)val[0] << 0) |
                              ((uint32_t)val[1] << 8) |
                              ((uint32_t)val[2] << 16) |
                              ((uint32_t)val[3] << 24);
                uint8_t utz_idx = val[4];
                uint8_t ss = (vlen == 7) ? val[5] : 0xFFu;
                uint8_t sf = (vlen == 7) ? val[6] : 0u;
                if (ts != 0 && (ts < 1577836800UL || ts > 4133980799UL)) return false;
                if (utz_idx != 0xFFu && utz_idx >= NUM_ZONE_NAMES) return false;
                if (ss >= 128 && ss != 0xFFu) return false;
                if (ts != 0) {
                    pending_utc = ts;
                    pending_subsec128 = ss;
                    pending_sync_flags = sf;
                    has_pending_utc = true;
                }
                if (utz_idx != 0xFFu) {
                    next_cfg.timezone_index = utz_idx;
                    env_dirty = true;
                }
                applied_any = true;
                break;
            }
            case MOVEMENT_CFG_TLV_LOCATION: {
                if (vlen != 6) return false;
                int16_t lat = (int16_t)((uint16_t)val[0] | ((uint16_t)val[1] << 8));
                int16_t lon = (int16_t)((uint16_t)val[2] | ((uint16_t)val[3] << 8));
                int16_t dec = (int16_t)((uint16_t)val[4] | ((uint16_t)val[5] << 8));
                if (lat < -9000 || lat > 9000 || lon < -18000 || lon > 18000 || dec < -1800 || dec > 1800) {
                    return false;
                }
                next_cfg.latitude = lat;
                next_cfg.longitude = lon;
                next_cfg.mag_declination_deg10 = dec;
                env_dirty = true;
                applied_any = true;
                break;
            }
            case MOVEMENT_CFG_TLV_ACTIVE_HOURS: {
                if (vlen != 3) return false;
                if (val[0] > 95 || val[1] > 95 || val[2] > 1) return false;
                next_cfg.active_start_qh = val[0];
                next_cfg.active_end_qh = val[1];
                if (val[2]) next_cfg.flags |= MOVEMENT_ENV_FLAG_ACTIVE_ENABLED;
                else next_cfg.flags &= (uint8_t)~MOVEMENT_ENV_FLAG_ACTIVE_ENABLED;
                env_dirty = true;
                applied_any = true;
                break;
            }
            case MOVEMENT_CFG_TLV_TIDE_PORT: {
                if (vlen != 7) return false;
                uint16_t lti = (uint16_t)val[0] | ((uint16_t)val[1] << 8);
                uint16_t rng = (uint16_t)val[2] | ((uint16_t)val[3] << 8);
                if (lti > 745 || rng > 250) return false;
                for (uint8_t c = 0; c < 3; c++) {
                    if (val[4 + c] < 0x20 || val[4 + c] > 0x7E) return false;
                }
                next_cfg.lunitidal_min = lti;
                next_cfg.tide_range_dm = rng;
                next_cfg.tide_station[0] = (char)val[4];
                next_cfg.tide_station[1] = (char)val[5];
                next_cfg.tide_station[2] = (char)val[6];
                next_cfg.tide_station[3] = '\0';
                env_dirty = true;
                applied_any = true;
                break;
            }
            case MOVEMENT_CFG_TLV_DISPLAY_PREFS: {
                if (vlen != 2 && vlen != 4) return false;
                uint8_t mask = val[0];
                uint8_t bits = val[1] & mask;
                next_cfg.flags = (uint8_t)((next_cfg.flags & (uint8_t)~mask) | bits);
                if (vlen == 4) {
                    uint8_t mask2 = val[2] & (MOVEMENT_ENV_FLAG2_CHIME_ENABLED | MOVEMENT_ENV_FLAG2_QUIET_WHISPER);
                    uint8_t bits2 = val[3] & mask2;
                    next_cfg.flags2 = (uint8_t)((next_cfg.flags2 & (uint8_t)~mask2) | bits2);
                    if (val[2] & 0x01u) {
                        has_pending_chime = true;
                        pending_chime_enabled = (val[3] & 0x01u) != 0;
                    }
                }
                env_dirty = true;
                applied_any = true;
                break;
            }
            case MOVEMENT_CFG_TLV_FORECAST_7DAY: {
                if (vlen != 28 && vlen != 35) return false;
#ifdef PHASE_ENGINE_ENABLED
                uint8_t stride = (vlen == 35) ? 5u : 4u;
                for (uint8_t d = 0; d < 7; d++) {
                    const uint8_t *e = &val[d * stride];
                    uint16_t dl = (uint16_t)e[0] | ((uint16_t)e[1] << 8);
                    int16_t t10 = (int16_t)((uint16_t)e[2] | ((uint16_t)e[3] << 8));
                    uint8_t base = (stride == 5) ? e[4] : (uint8_t)(40 + ((int32_t)(dl > 1440 ? 1440 : dl) * 55) / 1440);
                    if (dl > 1440 || t10 < -700 || t10 > 700 || base > 100) return false;
                    pending_fc[d].expected_daylight_min = dl;
                    pending_fc[d].avg_temp_c10 = t10;
                    pending_fc[d].seasonal_baseline = base;
                }
                has_pending_fc = true;
#endif
                applied_any = true;
                break;
            }
            case MOVEMENT_CFG_TLV_SYMP_CFG: {
                if (vlen != 4) return false;
                if (val[0] > 2 || val[2] > 200) return false;
                pending_symp_mode = val[0];
                pending_symp_t0 = (int8_t)val[1];
                pending_symp_beta = val[2];
                pending_symp_reset = (val[3] & 1u) != 0;
                has_pending_symp = true;
                applied_any = true;
                break;
            }
            case MOVEMENT_CFG_TLV_ROUTINE_SCHEDULE: {
                if (vlen != 12) return false;
#ifdef PHASE_ENGINE_ENABLED
                if (!routine_schedule_from_tlv(val, vlen, &pending_routine)) return false;
                has_pending_routine = true;
#endif
                applied_any = true;
                break;
            }
            default:
                return false;
        }
    }

    if (!applied_any) return false;

    // Pass 2: commit validated changes
    if (has_pending_symp) {
        if (!movement_set_symp_config(pending_symp_mode, pending_symp_t0, pending_symp_beta, pending_symp_reset)) {
            return false;
        }
    }
    if (has_pending_utc) {
        movement_sync_utc_timestamp_subsec(pending_utc, pending_subsec128, pending_sync_flags);
    }
    if (env_dirty) {
        if (!movement_set_env_config(&next_cfg)) return false;
    }
    if (has_pending_chime) {
        movement_set_chime_enabled(pending_chime_enabled);
    }
#ifdef PHASE_ENGINE_ENABLED
    if (has_pending_fc) {
        forecast_table_update(pending_fc, 7);
        forecast_last_update = movement_get_utc_timestamp();
    }
    if (has_pending_routine) {
        movement_set_routine_schedule(&pending_routine);
    }
#endif
    return true;
}

float movement_get_temperature(void) {
    float temperature_c = (float)0xFFFFFFFF;
#if __EMSCRIPTEN__
    temperature_c = EM_ASM_DOUBLE({
        return temp_c || 25.0;
    });
#else

    if (movement_state.has_thermistor) {
        thermistor_driver_enable();
        temperature_c = thermistor_driver_get_temperature();
        thermistor_driver_disable();
    } else if (movement_state.has_lis2dw) {
#ifdef I2C_SERCOM
            bool reenable_i2c = movement_volatile_state.is_sleeping;
            if (reenable_i2c) watch_enable_i2c();
#endif
            int16_t val = lis2dw_get_temperature();
#ifdef I2C_SERCOM
            if (reenable_i2c) watch_disable_i2c();
#endif
            val = val >> 4;
            temperature_c = 25 + (float)val / 16.0;
    }
#endif

    return temperature_c;
}

void app_init(void) {
    _watch_init();

    filesystem_init();

    // check if we are plugged into USB power.
    HAL_GPIO_VBUS_DET_in();
    HAL_GPIO_VBUS_DET_pulldown();
    delay_ms(100);
    if (HAL_GPIO_VBUS_DET_read()){
        /// if so, enable USB functionality.
        _watch_enable_usb();
    }
    HAL_GPIO_VBUS_DET_off();

    memset((void *)&movement_state, 0, sizeof(movement_state));

    movement_volatile_state.pending_events = 0;
    movement_volatile_state.turn_led_off = false;

    movement_volatile_state.minute_alarm_fired = false;
    movement_volatile_state.minute_counter = 0;

    movement_volatile_state.enter_sleep_mode = false;
    movement_volatile_state.exit_sleep_mode = false;
    movement_volatile_state.has_pending_sequence = false;
    movement_volatile_state.has_pending_raw_source = false;
    movement_volatile_state.has_pending_env_source = false;
    movement_volatile_state.has_pending_accelerometer = false;
    movement_volatile_state.accelerometer_woke = false;
    movement_volatile_state.is_sleeping = false;

    movement_volatile_state.is_buzzing = false;
    movement_volatile_state.pending_sequence_priority = 0;

    movement_volatile_state.mode_button.down_event = EVENT_MODE_BUTTON_DOWN;
    movement_volatile_state.mode_button.is_down = false;
    movement_volatile_state.mode_button.down_timestamp = 0;
    movement_volatile_state.mode_button.timeout_index = MODE_BUTTON_TIMEOUT;
    movement_volatile_state.mode_button.cb_longpress = cb_mode_btn_timeout_interrupt;

    movement_volatile_state.light_button.down_event = EVENT_LIGHT_BUTTON_DOWN;
    movement_volatile_state.light_button.is_down = false;
    movement_volatile_state.light_button.down_timestamp = 0;
    movement_volatile_state.light_button.timeout_index = LIGHT_BUTTON_TIMEOUT;
    movement_volatile_state.light_button.cb_longpress = cb_light_btn_timeout_interrupt;

    movement_volatile_state.alarm_button.down_event = EVENT_ALARM_BUTTON_DOWN;
    movement_volatile_state.alarm_button.is_down = false;
    movement_volatile_state.alarm_button.down_timestamp = 0;
    movement_volatile_state.alarm_button.timeout_index = ALARM_BUTTON_TIMEOUT;
    movement_volatile_state.alarm_button.cb_longpress = cb_alarm_btn_timeout_interrupt;

    movement_state.has_thermistor = thermistor_driver_init();

    bool settings_file_exists = filesystem_file_exists("settings.u32");
    movement_settings_t maybe_settings = {0};
    bool settings_read_ok = false;
    if (settings_file_exists) {
        settings_read_ok = filesystem_read_file("settings.u32", (char *) &maybe_settings, sizeof(movement_settings_t));
    }

    if (settings_read_ok && maybe_settings.bit.version == 0) {
        // If settings file exists and has a valid version, restore it!
        movement_state.settings.reg = maybe_settings.reg;
    } else {
        // Otherwise set default values.
        movement_state.settings.bit.version = 0;
        movement_state.settings.bit.clock_mode_24h = MOVEMENT_DEFAULT_24H_MODE;
        movement_state.settings.bit.use_imperial_units = MOVEMENT_DEFAULT_USE_IMPERIAL_UNITS;
        movement_state.settings.bit.time_zone = MOVEMENT_DEFAULT_TIMEZONE;
        movement_state.settings.bit.led_red_color = MOVEMENT_DEFAULT_RED_COLOR;
        movement_state.settings.bit.led_green_color = MOVEMENT_DEFAULT_GREEN_COLOR;
    #if defined(WATCH_BLUE_TCC_CHANNEL) && !defined(WATCH_GREEN_TCC_CHANNEL)
        // If there is a blue LED but no green LED, this is a blue Special Edition board.
        // In the past, the "green color" showed up as the blue color on the blue board.
        if (MOVEMENT_DEFAULT_RED_COLOR == 0 && MOVEMENT_DEFAULT_BLUE_COLOR == 0) {
            // If the red color is 0 and the blue color is 0, we'll fall back to the old
            // behavior, since otherwise there would be no default LED color.
            movement_state.settings.bit.led_blue_color = MOVEMENT_DEFAULT_GREEN_COLOR;
        } else {
            // however if either the red or blue color is nonzero, we'll assume the user
            // has used the new defaults and knows what color they want. this could be red
            // if blue is 0, or a custom color if both are nonzero.
            movement_state.settings.bit.led_blue_color = MOVEMENT_DEFAULT_BLUE_COLOR;
        }
    #else
        movement_state.settings.bit.led_blue_color = MOVEMENT_DEFAULT_BLUE_COLOR;
    #endif
        movement_state.settings.bit.button_should_sound = MOVEMENT_DEFAULT_BUTTON_SOUND;
        movement_state.settings.bit.button_volume = MOVEMENT_DEFAULT_BUTTON_VOLUME;
        movement_state.settings.bit.to_interval = MOVEMENT_DEFAULT_TIMEOUT_INTERVAL;
#ifdef MOVEMENT_LOW_ENERGY_MODE_FORBIDDEN
        movement_state.settings.bit.le_interval = 0;
#else
        movement_state.settings.bit.le_interval = MOVEMENT_DEFAULT_LOW_ENERGY_INTERVAL;
#endif
        movement_state.settings.bit.led_duration = MOVEMENT_DEFAULT_LED_DURATION;

        movement_store_settings();
    }

    // Initialize or load unified runtime environment config (env_cfg.bin + BKUP[1..3] mirror)
    _env_cfg_init_or_load();

    // Populate DST offset cache before converting cold-boot local init time to UTC
    _movement_update_dst_offset_cache();

    watch_date_time_t date_time = watch_rtc_get_date_time();
    bool cold_rtc_reset = (date_time.reg == 0);
    if (cold_rtc_reset) {
        date_time = watch_get_init_date_time();
        // convert from default local timezone to UTC
        date_time = watch_utility_date_time_convert_zone(date_time, movement_get_current_timezone_offset(), 0);
        watch_rtc_set_date_time(date_time);
        _movement_update_dst_offset_cache();
    }

    // Restore Breguet Pendule Sympathique crystal trim (and mark dirty on cold RTC reset)
    _symp_init_or_load(cold_rtc_reset);

    // register callbacks to be notified when buzzer starts/stops playing.
    // this is so movement can be notified even when triggered by a face bypassing movement
    watch_buzzer_register_global_callbacks(cb_buzzer_start, cb_buzzer_stop);

#ifdef SMOOTH_LED_FADE
    // Register LED fade callback for premium animation (64 Hz via TC0)
    watch_register_led_fade_callback(cb_led_fade_step);
#endif

#ifdef PHASE_ENGINE_ENABLED
    if (movement_state.accelerometer_motion_threshold == 0) movement_state.accelerometer_motion_threshold = 7;
#else
    if (movement_state.accelerometer_motion_threshold == 0) movement_state.accelerometer_motion_threshold = 32;
#endif

    movement_state.signal_volume = MOVEMENT_DEFAULT_SIGNAL_VOLUME;
    movement_state.alarm_volume = MOVEMENT_DEFAULT_ALARM_VOLUME;
    movement_state.light_on = false;
    // Reserve BKUP[0-4]: settings (0), location (1), active_hours (2), reserved/PE (3), smart_alarm (4).
    // Dynamic allocations (metrics SD/WK) start at BKUP[5..6]; BKUP[7] is TB_BKUP_REG.
    movement_state.next_available_backup_register = 5;
    _movement_reset_inactivity_countdown();

    // set up the 1 minute alarm (for background tasks and low power updates)
    _movement_set_top_of_minute_alarm();
}

void app_wake_from_backup(void) {
}

void app_setup(void) {
    watch_store_backup_data(movement_state.settings.reg, 0);

    static bool is_first_launch = true;

    if (is_first_launch) {
        #ifdef MOVEMENT_CUSTOM_BOOT_COMMANDS
        MOVEMENT_CUSTOM_BOOT_COMMANDS()
        #endif

        for(uint8_t i = 0; i < MOVEMENT_NUM_FACES; i++) {
            watch_face_contexts[i] = NULL;
            scheduled_tasks[i].reg = 0;
            is_first_launch = false;
        }

#if __EMSCRIPTEN__
        int32_t time_zone_offset = EM_ASM_INT({
            return -new Date().getTimezoneOffset();
        });
        for (int i = 0; i < NUM_ZONE_NAMES; i++) {
            if (movement_get_current_timezone_offset_for_zone(i) == time_zone_offset * 60) {
                movement_state.settings.bit.time_zone = i;
                break;
            }
        }
#endif
    }

    // LCD autodetect uses the buttons as a a failsafe, so we should run it before we enable the button interrupts
    watch_enable_display();

    if (!movement_volatile_state.is_sleeping) {
        watch_disable_extwake_interrupt(HAL_GPIO_BTN_ALARM_pin());

        watch_enable_external_interrupts();
        watch_register_interrupt_callback(HAL_GPIO_BTN_MODE_pin(), cb_mode_btn_interrupt, INTERRUPT_TRIGGER_BOTH);
        watch_register_interrupt_callback(HAL_GPIO_BTN_LIGHT_pin(), cb_light_btn_interrupt, INTERRUPT_TRIGGER_BOTH);
        watch_register_interrupt_callback(HAL_GPIO_BTN_ALARM_pin(), cb_alarm_btn_interrupt, INTERRUPT_TRIGGER_BOTH);

#ifdef I2C_SERCOM
        static bool lis2dw_checked = false;
        if (!lis2dw_checked) {
            watch_enable_i2c();
            if (lis2dw_begin()) {
                movement_state.has_lis2dw = true;
            } else {
                movement_state.has_lis2dw = false;
                watch_disable_i2c();
            }
            lis2dw_checked = true;
        } else if (movement_state.has_lis2dw) {
            watch_enable_i2c();
            lis2dw_begin();
        }

        if (movement_state.has_lis2dw) {
            lis2dw_set_mode(LIS2DW_MODE_LOW_POWER);         // select low power (not high performance) mode
            lis2dw_set_low_power_mode(LIS2DW_LP_MODE_1);    // lowest power mode, 12-bit
            lis2dw_set_low_noise_mode(false);               // low noise mode raises power consumption slightly; we don't need it
            lis2dw_enable_stationary_motion_detection();    // stationary/motion detection mode keeps the data rate at 1.6 Hz even in sleep
            lis2dw_set_range(LIS2DW_RANGE_2_G);             // Application note AN5038 recommends 2g range
            lis2dw_enable_sleep();                          // allow acceleromter to sleep and wake on activity
            lis2dw_configure_wakeup_threshold(movement_state.accelerometer_motion_threshold); // g threshold to wake up: (THS * FS / 64) where FS is "full scale" of ±2g.
            lis2dw_configure_6d_threshold(3);               // 0-3 is 80, 70, 60, or 50 degrees. 50 is least precise, hopefully most sensitive?

            // set up interrupts:
            // INT1 is wired to pin A3. We'll configure the accelerometer to output an interrupt on INT1 when it detects an orientation change.
            /// TODO: We had routed this interrupt to TC2 to count orientation changes, but TC2 consumed too much power.
            /// Orientation changes helped with sleep tracking; would love to bring this back if we can find a low power solution.
            /// For now, commenting these lines out; check commit 27f0c629d865f4bc56bc6e678da1eb8f4b919093 for power-hungry but working code.
            // lis2dw_configure_int1(LIS2DW_CTRL4_INT1_6D);
            // HAL_GPIO_A3_in();

            // next: INT2 is wired to pin A4. We'll configure the accelerometer to output the sleep state on INT2.
            // a falling edge on INT2 indicates the accelerometer has woken up.
            lis2dw_configure_int2(LIS2DW_CTRL5_INT2_SLEEP_STATE | LIS2DW_CTRL5_INT2_SLEEP_CHG);
            HAL_GPIO_A4_in();

            // Wake on motion for hybrid tap-to-wake: motion detection on INT2/A4 wakes the device,
            // then software polls tap registers to determine if it was a tap event.
            watch_register_extwake_callback(HAL_GPIO_A4_pin(), cb_accelerometer_wake, false);

            // later on, we are going to use INT1 for tap detection. We'll set up that interrupt here,
            // but it will only fire once tap recognition is enabled.
            watch_register_interrupt_callback(HAL_GPIO_A3_pin(), cb_accelerometer_event, INTERRUPT_TRIGGER_RISING);

            // Enable the interrupts...
            lis2dw_enable_interrupts();

            // Initialize sleep tracking (Stream 4)
            sleep_tracking_init();

            // Keep LIS2DW12 at configured low-power background rate (do NOT permanently arm
            // 400 Hz tap polling on boot; 400 Hz draws 45-90 uA on CR2016).
            lis2dw_set_data_rate(movement_state.accelerometer_background_rate);

            // Enable Continuous Hardware FIFO (FTH=30) for Dual-Rate Adaptive HDCZA & Gait
            lis2dw_enable_fifo_continuous(30);
            static bool motion_gait_booted = false;
            if (!motion_gait_booted) {
                motion_gait_init((motion_gait_state_t *)&movement_state.motion_gait);
                _movement_steps_load_from_flash();
                motion_gait_booted = true;
            }
        }
#endif

#ifdef PHASE_ENGINE_ENABLED
        // One-time RAM & BKUP initialization (must NOT reset on subsequent deep-sleep wakes)
        static bool phase_ram_initialized = false;
        if (!phase_ram_initialized) {
            memset((void *)&movement_state.metrics, 0, sizeof(metrics_engine_t));
            memset((void *)&movement_state.playlist, 0, sizeof(playlist_state_t));
            metrics_init((metrics_engine_t *)&movement_state.metrics);
            playlist_init((playlist_state_t *)&movement_state.playlist);
            movement_state.metric_tick_count = 0;
            movement_state.cumulative_activity = 0;
            movement_state.playlist_mode_active = false;

            memset((void *)&movement_state.phase, 0, sizeof(phase_state_t));
            phase_engine_init((phase_state_t *)&movement_state.phase);

            sleep_data_init((sleep_telemetry_state_t *)&movement_state.sleep_telemetry);
            memset((void *)&movement_state.wk_baseline, 0, sizeof(wk_baseline_t));
            movement_state.wk_baseline.baseline_per_hour = 30;
            movement_state.daily_movement_total = 0;
            sensors_init((struct sensor_state_t *)&movement_state.sensors, movement_state.has_lis2dw);
            _movement_routine_load_from_flash();
            phase_ram_initialized = true;
        }
        if (movement_state.has_lis2dw) {
            sensors_configure_accel((struct sensor_state_t *)&movement_state.sensors);
        }
#endif


        movement_request_tick_frequency(1);

        for(uint8_t i = 0; i < MOVEMENT_NUM_FACES; i++) {
            watch_faces[i].setup(i, &watch_face_contexts[i]);
        }

        watch_faces[movement_state.current_face_idx].activate(watch_face_contexts[movement_state.current_face_idx]);
        movement_volatile_state.pending_events |=  1 << EVENT_ACTIVATE;
        
        // One-time initialization of Cole-Kripke sleep tracker (preserve active sessions across deep sleep)
        static bool sleep_tracker_initialized = false;
        if (!sleep_tracker_initialized) {
            static const int16_t default_light_modifiers[4] = {-200, -50, +100, +400};
            memcpy(global_sleep_tracker.light_modifiers, default_light_modifiers, sizeof(default_light_modifiers));
            global_sleep_tracker.tracking_active = false;
            sleep_minute_counter = 0;
            last_sleep_tick = 0;
            sleep_tracker_initialized = true;
        }
        
        // Initialize circadian data (or load from flash; write only if active hours changed)
        if (!circadian_data_initialized) {
            circadian_data_load_from_flash(&global_circadian_data);
            
            // Sync Active Hours from BKUP[2]
            active_hours_config_t config = get_active_hours();
            uint16_t ah_start = (uint16_t)(config.start * 15);
            uint16_t ah_end = (uint16_t)(config.end * 15);
            if (global_circadian_data.active_hours_start_min != ah_start ||
                global_circadian_data.active_hours_end_min != ah_end) {
                global_circadian_data.active_hours_start_min = ah_start;
                global_circadian_data.active_hours_end_min = ah_end;
                circadian_data_save_to_flash(&global_circadian_data);
            }
            
            circadian_data_initialized = true;
        }
    }
}

#ifndef MOVEMENT_LOW_ENERGY_MODE_FORBIDDEN

static bool _movement_face_allows_sleep = true;

#ifdef PHASE_ENGINE_ENABLED
static bool _movement_ps_lcd_blanked = false;
#endif

static void _sleep_mode_app_loop(void) {
    bool first_entry = true;
    // as long as we are in low energy mode, we wake up here, update the screen on minute ticks, and go right back to sleep.
    while (movement_volatile_state.is_sleeping) {
        // if we need to wake immediately, do it!
        if (movement_volatile_state.exit_sleep_mode) {
            movement_volatile_state.exit_sleep_mode = false;
            movement_volatile_state.is_sleeping = false;

            return;
        }

        // Service deferred accelerometer wake inside LE sleep mode (fixes Smart Alarm pre-wake,
        // Stream 4 orientation logging, and overnight wake classification during deep sleep).
        if (movement_volatile_state.accelerometer_woke) {
            movement_volatile_state.accelerometer_woke = false;
#ifdef I2C_SERCOM
            bool reenable_i2c = movement_state.has_lis2dw;
            if (reenable_i2c) watch_enable_i2c();
#endif
            _movement_handle_accelerometer_wake();
#ifdef I2C_SERCOM
            if (reenable_i2c) watch_disable_i2c();
#endif
        }

        // we also have to handle top-of-the-minute tasks here in the mini-runloop
        bool minute_ticked = movement_volatile_state.minute_alarm_fired;
        if (minute_ticked) {
            movement_volatile_state.minute_alarm_fired = false;
            _movement_renew_top_of_minute_alarm();
            _movement_handle_top_of_minute();
        }

        // If a top-of-minute task requested wake (e.g. alarm or chime), exit sleep immediately
        if (movement_volatile_state.exit_sleep_mode) {
            movement_volatile_state.exit_sleep_mode = false;
            movement_volatile_state.is_sleeping = false;

            return;
        }

        // Only update LCD/sleep-blank state on initial LE entry or actual 1-minute alarm
        // (prevents spurious peripheral wakes from hammering I2C or SLCD).
        if (first_entry || minute_ticked) {
            first_entry = false;
#ifdef PHASE_ENGINE_ENABLED
            // Casio MR-G PS Power Save: blank LCD while confirmed asleep in the sleep window
            if (movement_get_reserved().bit.phase_engine_enabled && is_sleep_window() && is_confirmed_asleep()) {
                if (!_movement_ps_lcd_blanked) {
                    watch_stop_sleep_animation();
                    watch_stop_blink();
                    watch_clear_display();
                    _movement_ps_lcd_blanked = true;
                }
            } else {
                if (_movement_ps_lcd_blanked) {
                    _movement_ps_lcd_blanked = false;
                    // Once-per-morning exit from sleep window: wake cleanly through app_setup()
                    // so peripherals and arbitrary faces restore safely without I2C/tick races in sleep.
                    if (!is_sleep_window()) {
                        movement_request_wake();
                    } else {
                        movement_event_t event = { EVENT_LOW_ENERGY_UPDATE, 0 };
                        watch_faces[movement_state.current_face_idx].loop(event, watch_face_contexts[movement_state.current_face_idx]);
                    }
                } else {
                    movement_event_t event = { EVENT_LOW_ENERGY_UPDATE, 0 };
                    watch_faces[movement_state.current_face_idx].loop(event, watch_face_contexts[movement_state.current_face_idx]);
                }
            }
#else
            movement_event_t event;
            event.event_type = EVENT_LOW_ENERGY_UPDATE;
            event.subsecond = 0;
            watch_faces[movement_state.current_face_idx].loop(event, watch_face_contexts[movement_state.current_face_idx]);
#endif
        }

        // If any of the previous loops requested to wake up, do it!
        if (movement_volatile_state.exit_sleep_mode) {
            movement_volatile_state.exit_sleep_mode = false;
            movement_volatile_state.is_sleeping = false;

            return;
        }

        // If we have made changes to any of the RTC comp timers, schedule the next one in the queue
        if (movement_volatile_state.schedule_next_comp) {
            movement_volatile_state.schedule_next_comp = false;
            watch_rtc_schedule_next_comp();
        }

        // otherwise enter sleep mode, until either the top of the minute interrupt or extwake wakes us up.
        watch_enter_sleep_mode();
    }
}

#endif

static bool _switch_face(void) {
    const watch_face_t *wf = &watch_faces[movement_state.current_face_idx];

    wf->resign(watch_face_contexts[movement_state.current_face_idx]);
    movement_state.current_face_idx = movement_state.next_face_idx;
    // we have just updated the face idx, so we must recache the watch face pointer.
    wf = &watch_faces[movement_state.current_face_idx];
    watch_clear_display();
    movement_request_tick_frequency(1);

    if (movement_state.settings.bit.button_should_sound) {
        // low note for nonzero case, high note for return to watch_face 0
        movement_play_note(movement_state.next_face_idx ? BUZZER_NOTE_C7 : BUZZER_NOTE_C8, 50);
    }

    wf->activate(watch_face_contexts[movement_state.current_face_idx]);

    movement_event_t event;
    event.subsecond = 0;
    event.event_type = EVENT_ACTIVATE;
    movement_state.watch_face_changed = false;
    bool can_sleep = wf->loop(event, watch_face_contexts[movement_state.current_face_idx]);
#ifndef MOVEMENT_LOW_ENERGY_MODE_FORBIDDEN
    _movement_face_allows_sleep = can_sleep;
#endif

    // Button events that follow a down event that happened on the previous face should not be forwarded to the new face
    movement_volatile_state.passthrough_events = _movement_button_events_mask;

    return can_sleep;
}

bool app_loop(void) {
    const watch_face_t *wf = &watch_faces[movement_state.current_face_idx];

    // default to being allowed to sleep by the face.
    bool can_sleep = true;

    // Any events that have been added by the various interrupts in between app_loop invokations
    uint32_t pending_events = movement_volatile_state.pending_events;
    movement_volatile_state.pending_events = 0;

    movement_event_t event;
    event.event_type = EVENT_NONE;
    // Subsecond is determined by the TICK event, if concurrent events have happened,
    // they will all have the same subsecond as they should to keep backward compatibility.
    event.subsecond = movement_volatile_state.subsecond;

    // if the LED should be off, turn it off
    if (movement_volatile_state.turn_led_off) {
        // unless the user is holding down the LIGHT button, in which case, give them more time.
        if (movement_volatile_state.light_button.is_down) {
        } else {
            movement_volatile_state.turn_led_off = false;
            movement_force_led_off();
        }
    }

    if (movement_volatile_state.has_pending_accelerometer) {
        movement_volatile_state.has_pending_accelerometer = false;
        pending_events |= _movement_get_accelerometer_events();
    }

    // Deferred accelerometer wake handler: do I2C reads now that we're outside the ISR.
    if (movement_volatile_state.accelerometer_woke) {
        movement_volatile_state.accelerometer_woke = false;
        _movement_handle_accelerometer_wake();
    }

    // Active 25 Hz FIFO drain on whole-second ticks (25 samples/s < 32 FIFO slots -> zero overrun)
    if ((pending_events & (1 << EVENT_TICK)) && event.subsecond == 0 &&
        movement_state.has_lis2dw &&
        movement_state.motion_gait.odr_mode == MOTION_ODR_ACTIVE_25HZ) {
        _movement_service_motion_fifo(true);
    }

    // handle any button up/down events that occurred, e.g. schedule longpress timeouts, reset inactivity, etc.
    _movement_handle_button_presses(pending_events);

    // if we have a scheduled background task, handle that here:
    if (
        (pending_events & (1 << EVENT_TICK))
        && event.subsecond == 0
        && movement_state.has_scheduled_background_task
    ) {
        _movement_handle_scheduled_tasks();
    }

    // Pop the EVENT_TIMEOUT out of the pending_events so it can be handled separately
    bool resign_timeout = (pending_events & (1 << EVENT_TIMEOUT)) != 0;
    if (resign_timeout) {
        pending_events &= ~(1 << EVENT_TIMEOUT);
    }

    // Consume all the pending events
    uint32_t passthrough_pending_events = pending_events & movement_volatile_state.passthrough_events;
    pending_events = pending_events & ~movement_volatile_state.passthrough_events;

    movement_event_type_t event_type = 0;
    while (passthrough_pending_events) {
        uint8_t next_event = __builtin_ctz(passthrough_pending_events);
        event.event_type = event_type + next_event;
        can_sleep = movement_default_loop_handler(event) && can_sleep;
        passthrough_pending_events = passthrough_pending_events >> (next_event + 1);
        event_type = event_type + next_event + 1;
    }

    event_type = 0;
    while (pending_events) {
        uint8_t next_event = __builtin_ctz(pending_events);
        event.event_type = event_type + next_event;
        bool face_sleep = wf->loop(event, watch_face_contexts[movement_state.current_face_idx]);
#ifndef MOVEMENT_LOW_ENERGY_MODE_FORBIDDEN
        _movement_face_allows_sleep = face_sleep;
#endif
        can_sleep = face_sleep && can_sleep;
        pending_events = pending_events >> (next_event + 1);
        event_type = event_type + next_event + 1;
    }

    // handle top-of-minute tasks, if the alarm handler told us we need to
    if (movement_volatile_state.minute_alarm_fired) {
        movement_volatile_state.minute_alarm_fired = false;
        _movement_renew_top_of_minute_alarm();
        _movement_handle_top_of_minute();
    }

    // Now handle the EVENT_TIMEOUT
    if (resign_timeout && movement_state.current_face_idx != 0) {
        event.event_type = EVENT_TIMEOUT;
        bool face_sleep = wf->loop(event, watch_face_contexts[movement_state.current_face_idx]);
#ifndef MOVEMENT_LOW_ENERGY_MODE_FORBIDDEN
        _movement_face_allows_sleep = face_sleep;
#endif
        can_sleep = face_sleep && can_sleep;
    }

    // The watch_face_changed flag might be set again by the face loop, so check it again
    if (movement_state.watch_face_changed) {
        can_sleep = _switch_face() && can_sleep;
    }

#ifndef MOVEMENT_LOW_ENERGY_MODE_FORBIDDEN
    // if we have timed out of our low energy mode countdown, enter low energy mode
    // (respect both persistent _movement_face_allows_sleep and per-loop can_sleep so
    // zero-event wakeups like buzzer stop or sleep timeout cannot kill active alarms/transfers).
    if (_movement_face_allows_sleep && can_sleep && movement_volatile_state.enter_sleep_mode && !movement_volatile_state.is_buzzing) {
        movement_volatile_state.enter_sleep_mode = false;
        movement_volatile_state.is_sleeping = true;

        // No need to fire resign and sleep interrupts while in sleep mode
        _movement_disable_inactivity_countdown();

        watch_register_extwake_callback(HAL_GPIO_BTN_ALARM_pin(), cb_alarm_btn_extwake, true);

        // _sleep_mode_app_loop takes over at this point and loops until exit_sleep_mode is set by the extwake handler,
        // or wake is requested using the movement_request_wake function.
        _sleep_mode_app_loop();
        // as soon as _sleep_mode_app_loop returns, we prepare to reactivate
        _movement_face_allows_sleep = true;

        // // this is a hack tho: waking from sleep mode, app_setup does get called, but it happens before we have reset our ticks.
        // // need to figure out if there's a better heuristic for determining how we woke up.
        app_setup();

#ifdef PHASE_ENGINE_ENABLED
        // Dark Whisper: if woken manually out of MR-G PS blanked sleep during night hours,
        // emit a soft night-vision red ember so the display is immediately legible without glare.
        if (_movement_ps_lcd_blanked) {
            _movement_ps_lcd_blanked = false;
            if (is_sleep_window() && !movement_volatile_state.has_pending_sequence &&
                !movement_volatile_state.has_pending_raw_source &&
                !movement_volatile_state.has_pending_env_source &&
                movement_state.settings.bit.led_duration != 0b111) {
                movement_illuminate_led();
                // In instant mode (led_duration == 0), ALARM extwake has no LIGHT_BUTTON_UP;
                // arm a 1-second LED_TIMEOUT so Dark Whisper never latches on.
                if (movement_state.settings.bit.led_duration == 0) {
                    rtc_counter_t counter = watch_rtc_get_counter();
                    uint32_t freq = watch_rtc_get_frequency();
                    watch_rtc_register_comp_callback_no_schedule(
                        cb_led_timeout_interrupt,
                        counter + freq,
                        LED_TIMEOUT
                    );
                    movement_volatile_state.schedule_next_comp = true;
                }
            }
        }
#endif

        // If we woke up to play a note sequence or raw chime, play it now and return to sleep on end.
        if (movement_volatile_state.has_pending_sequence) {
            movement_volatile_state.has_pending_sequence = false;
            watch_buzzer_play_sequence_with_volume(_pending_sequence, movement_request_sleep, _pending_sequence_volume);
            // When this sequence is done playing, movement_request_sleep is invoked and the watch will go,
            // back to sleep (unless the user interacts with it in the meantime)
            _pending_sequence = NULL;
        } else if (movement_volatile_state.has_pending_raw_source) {
            movement_volatile_state.has_pending_raw_source = false;
            watch_buzzer_play_raw_source_with_volume(_pending_raw_source, _pending_raw_userdata, movement_request_sleep, _pending_raw_volume);
            _pending_raw_source = NULL;
            _pending_raw_userdata = NULL;
        } else if (movement_volatile_state.has_pending_env_source) {
            movement_volatile_state.has_pending_env_source = false;
            watch_buzzer_play_env_source_with_volume(_pending_env_source, _pending_env_userdata, movement_request_sleep, _pending_env_volume);
            _pending_env_source = NULL;
            _pending_env_userdata = NULL;
        }

        // don't let the watch sleep when exiting deep sleep mode,
        // so that app_loop will run again and process the events that may have fired.
        can_sleep = false;
    }
#endif

    // If we have made changes to any of the RTC comp timers, schedule the next one in the queue
    if (movement_volatile_state.schedule_next_comp) {
        movement_volatile_state.schedule_next_comp = false;
        watch_rtc_schedule_next_comp();
    }

#if __EMSCRIPTEN__
    shell_task();
#else
    // if we are plugged into USB, handle the serial shell
    if (usb_is_enabled()) {
        shell_task();
    }
#endif

    // if we are plugged into USB, we can't sleep because we need to keep the serial shell running.
    if (usb_is_enabled()) {
        yield();
        can_sleep = false;
    }

    return can_sleep;
}

static movement_event_type_t _process_button_event(bool pin_level, movement_button_t* button) {
    movement_event_type_t event_type = EVENT_NONE;

    // This shouldn't happen normally
    if (pin_level == button->is_down) {
        return event_type;
    }

    uint32_t counter = watch_rtc_get_counter();

#if MOVEMENT_DEBOUNCE_TICKS
    if (
        (counter - button->up_timestamp) <= MOVEMENT_DEBOUNCE_TICKS &&
        (counter - button->down_timestamp) <= MOVEMENT_DEBOUNCE_TICKS
    ) {
        return event_type;
    }
#endif

    button->is_down = pin_level;

    if (pin_level) {
        button->down_timestamp = counter;
        event_type = button->down_event;
    } else {
#if MOVEMENT_DEBOUNCE_TICKS
        button->up_timestamp = counter;
#endif
        if ((counter - button->down_timestamp) >= MOVEMENT_REALLY_LONG_PRESS_TICKS) {
            // event_type = button->down_event + 5;
            event_type = button->down_event + 3; // TODO: swith to REALLY_LONG_UP
        } else if ((counter - button->down_timestamp) >= MOVEMENT_LONG_PRESS_TICKS) {
            event_type = button->down_event + 3;
        } else {
            event_type = button->down_event + 1;
        }
    }

    return event_type;
}

void cb_light_btn_interrupt(void) {
    bool pin_level = HAL_GPIO_BTN_LIGHT_read();

    movement_volatile_state.pending_events |= 1 << _process_button_event(pin_level, &movement_volatile_state.light_button);
}

void cb_mode_btn_interrupt(void) {
    bool pin_level = HAL_GPIO_BTN_MODE_read();

    movement_volatile_state.pending_events |= 1 << _process_button_event(pin_level, &movement_volatile_state.mode_button);
}

void cb_alarm_btn_interrupt(void) {
    bool pin_level = HAL_GPIO_BTN_ALARM_read();

    movement_volatile_state.pending_events |= 1 << _process_button_event(pin_level, &movement_volatile_state.alarm_button);
}

static movement_event_type_t _process_button_longpress_timeout(bool pin_level, movement_button_t* button) {
    if (!button->is_down) {
        return EVENT_NONE;
    }

    uint32_t counter = watch_rtc_get_counter();
    bool max_long_press = (counter - button->down_timestamp) >= MOVEMENT_MAX_LONG_PRESS_TICKS;
    bool really_long_press = (counter - button->down_timestamp) >= MOVEMENT_REALLY_LONG_PRESS_TICKS;

    if (pin_level) {
        if (max_long_press) {
            return EVENT_NONE; // no further events left to emit
        } else if (really_long_press) {
            return button->down_event + 4; // event_really_longpress
        } else {
            return button->down_event + 2; // event_longpress
        }
    } else {
    // hypotetical corner case: if the timeout fired but the pin level is actually up, we may have missed/rejected the up event, so fire it here
#if MOVEMENT_DEBOUNCE_TICKS
        // we're in a corner case, we don't know when the up actually happened.
        button->up_timestamp = button->down_timestamp;
#endif
        button->is_down = false;
        if (max_long_press) {
            // return button->down_event + 5; // event_really_long_up
            return button->down_event + 3; // event_long_up TODO: use really_long_up
        } else if (really_long_press) {
            return button->down_event + 3; // event_long_up
        } else {
            return button->down_event + 1; // event_up
        }
    }
}

void cb_light_btn_timeout_interrupt(void) {
    bool pin_level = HAL_GPIO_BTN_LIGHT_read();
    movement_button_t* button = &movement_volatile_state.light_button;

    movement_volatile_state.pending_events |= 1 << _process_button_longpress_timeout(pin_level, button);
}

void cb_mode_btn_timeout_interrupt(void) {
    bool pin_level = HAL_GPIO_BTN_MODE_read();
    movement_button_t* button = &movement_volatile_state.mode_button;

    movement_volatile_state.pending_events |= 1 << _process_button_longpress_timeout(pin_level, button);
}

void cb_alarm_btn_timeout_interrupt(void) {
    bool pin_level = HAL_GPIO_BTN_ALARM_read();
    movement_button_t* button = &movement_volatile_state.alarm_button;

    movement_volatile_state.pending_events |= 1 << _process_button_longpress_timeout(pin_level, button);
}

void cb_led_timeout_interrupt(void) {
#ifdef SMOOTH_LED_FADE
    // Trigger smooth fade-out instead of instant off
    movement_volatile_state.turn_led_off = true;
#else
    movement_volatile_state.turn_led_off = true;
#endif
}

void cb_resign_timeout_interrupt(void) {
    movement_volatile_state.pending_events |= 1 << EVENT_TIMEOUT;
}

void cb_sleep_timeout_interrupt(void) {
    movement_request_sleep();
}

#ifdef SMOOTH_LED_FADE
void cb_led_fade_step(void) {
    // Advances LED fade animation one step (called at 64 Hz by TC0)
    if (movement_volatile_state.led_fade.mode == 0) return;
    
    movement_volatile_state.led_fade.step++;
    
    uint8_t max_steps = (movement_volatile_state.led_fade.mode == 1) ? 20 : 32;
    
    if (movement_volatile_state.led_fade.step >= max_steps) {
        // Fade complete
        if (movement_volatile_state.led_fade.mode == 1) {
            // Fade-in complete - hold at target color
            watch_set_led_color_rgb(
                movement_volatile_state.led_fade.target_r,
                movement_volatile_state.led_fade.target_g,
                movement_volatile_state.led_fade.target_b
            );
        } else {
            // Fade-out complete - turn off
            watch_set_led_off();
            movement_state.light_on = false;
        }
        movement_volatile_state.led_fade.mode = 0;
        watch_led_fade_stop();
        return;
    }
    
    // Quadratic gamma curve: brightness = (step² × target) / max_steps²
    uint16_t step_sq = movement_volatile_state.led_fade.step * movement_volatile_state.led_fade.step;
    uint16_t max_sq = max_steps * max_steps;
    
    uint8_t r, g, b;
    if (movement_volatile_state.led_fade.mode == 1) {
        // Fade-in
        r = (step_sq * movement_volatile_state.led_fade.target_r) / max_sq;
        g = (step_sq * movement_volatile_state.led_fade.target_g) / max_sq;
        b = (step_sq * movement_volatile_state.led_fade.target_b) / max_sq;
    } else {
        // Fade-out (reverse)
        uint16_t remaining_sq = (max_steps - movement_volatile_state.led_fade.step) * 
                                (max_steps - movement_volatile_state.led_fade.step);
        r = (remaining_sq * movement_volatile_state.led_fade.target_r) / max_sq;
        g = (remaining_sq * movement_volatile_state.led_fade.target_g) / max_sq;
        b = (remaining_sq * movement_volatile_state.led_fade.target_b) / max_sq;
    }
    
    watch_set_led_color_rgb(r, g, b);
}
#endif

void cb_alarm_btn_extwake(void) {
    // wake up!
    movement_request_wake();
}

void cb_minute_alarm_fired(void) {
    movement_volatile_state.minute_alarm_fired = true;

#if __EMSCRIPTEN__
    _wake_up_simulator();
#endif
}

void cb_tick(void) {
    rtc_counter_t counter = watch_rtc_get_counter();
    uint32_t freq = watch_rtc_get_frequency();
    uint32_t half_freq = freq >> 1;
    uint32_t subsecond_mask = freq - 1;
    movement_volatile_state.pending_events |= 1 << EVENT_TICK;
    movement_volatile_state.subsecond = ((counter + half_freq) & subsecond_mask) >> movement_state.tick_pern;
}

void cb_accelerometer_event(void) {
    movement_volatile_state.has_pending_accelerometer = true;
    
#ifdef PHASE_ENGINE_ENABLED
    // Phase 4E: Increment epoch movement counter for sleep tracking
    if (movement_state.sensors.epoch_movement_count < 255) {
        movement_state.sensors.epoch_movement_count++;
    }
    
    // Also increment hourly counter for telemetry
    if (movement_state.sensors.hourly_movement_count < 255) {
        movement_state.sensors.hourly_movement_count++;
    }
#endif

}

// Active Hours Sleep Mode Support (Stream 1: Core Logic)
// This feature prevents wrist motion from waking the display during sleep hours
// while still allowing tap-to-wake and button wake to function normally.

// Sleep Tracking Implementation (Stream 4)
// Logs orientation changes during sleep in 15-minute bins with minimal power overhead.

// Initialize sleep tracking system. Loads data from flash if available.
void sleep_tracking_init(void) {
    // Try to load existing data from flash
    sleep_tracking_load_from_flash();
    sleep_data_dirty = false;
}

// Load sleep orientation data from LittleFS (avoids RWWEE Row 30 collision & 64B truncation)
#define SLEEP_ORIENT_FILE "sleep_ori.bin"

void sleep_tracking_load_from_flash(void) {
    sleep_data_t loaded = {0};
    if (filesystem_file_exists(SLEEP_ORIENT_FILE) &&
        filesystem_read_file(SLEEP_ORIENT_FILE, (char *)&loaded, sizeof(sleep_data_t)) &&
        loaded.current_index < SLEEP_NIGHTS_STORED) {
        sleep_data = loaded;
    } else {
        memset(&sleep_data, 0, sizeof(sleep_data_t));
        sleep_data.current_index = 0;
    }
}

// Save sleep orientation data to LittleFS (only when modified)
void sleep_tracking_save_to_flash(void) {
    if (!sleep_data_dirty) {
        return;
    }
    if (filesystem_write_file(SLEEP_ORIENT_FILE, (char *)&sleep_data, sizeof(sleep_data_t))) {
        sleep_data_dirty = false;
    }
}

// Get which 15-minute bin we're currently in (0-31, or 255 if not in sleep window)
uint8_t sleep_tracking_get_current_bin(void) {
    watch_date_time_t now = movement_get_local_date_time();
    uint8_t hour = now.unit.hour;
    uint8_t minute = now.unit.minute;

    // Sleep window is user-configurable via active hours (BKUP[2])
    // Sleep start = end of active hours, sleep end = start of active hours
    movement_active_hours_t active_hours = movement_get_active_hours();
    uint8_t sleep_start_hour = active_hours.bit.end_quarter_hours / 4;
    uint8_t sleep_end_hour = active_hours.bit.start_quarter_hours / 4;

    // Calculate which 15-minute bin we're in
    int bin = -1;
    
    if (hour >= sleep_start_hour) {
        // Evening portion (e.g. 22:00-23:59) -> bins 0-7
        bin = (hour - sleep_start_hour) * 4 + (minute / SLEEP_BIN_MINUTES);
    } else if (hour < sleep_end_hour) {
        // Post-midnight portion (e.g. 00:00 to wake hour) -> bins 8+
        bin = ((24 - sleep_start_hour) + hour) * 4 + (minute / SLEEP_BIN_MINUTES);
    }
    
    if (bin < 0 || bin >= SLEEP_BINS_PER_NIGHT) {
        return 255;  // Not in sleep window
    }
    
    return (uint8_t)bin;
}

// Get orientation bits from a specific bin (0-31)
static uint8_t get_bin_orientation(const sleep_night_t *night, uint8_t bin) {
    if (bin >= SLEEP_BINS_PER_NIGHT) {
        return SLEEP_ORIENTATION_UNKNOWN;
    }
    
    uint8_t byte_index = bin / 4;  // 4 bins per byte
    uint8_t bit_offset = (bin % 4) * 2;  // 2 bits per bin
    
    uint8_t value = (night->night_data[byte_index] >> bit_offset) & 0x03;
    return value;
}

// Set orientation bits for a specific bin (0-31)
static void set_bin_orientation(sleep_night_t *night, uint8_t bin, uint8_t orientation) {
    if (bin >= SLEEP_BINS_PER_NIGHT || orientation > 3) {
        return;
    }
    
    uint8_t byte_index = bin / 4;
    uint8_t bit_offset = (bin % 4) * 2;
    
    // Clear the 2 bits
    night->night_data[byte_index] &= ~(0x03 << bit_offset);
    // Set the new value
    night->night_data[byte_index] |= (orientation << bit_offset);
}

// Encode date as 16-bit value: ((year-2024) << 9) | (month << 5) | day
// dt.unit.year is offset from 2020 (0=2020, 4=2024, 63=2083), NOT an absolute year.
static uint16_t encode_date(watch_date_time_t dt) {
    uint16_t year_offset = (dt.unit.year > 4) ? (dt.unit.year - 4) : 0;
    return (year_offset << 9) | (dt.unit.month << 5) | dt.unit.day;
}

// Check if we need to start a new night (date changed or first entry)
static void check_and_start_new_night(void) {
    watch_date_time_t now = movement_get_local_date_time();
    uint16_t today_code = encode_date(now);
    
    sleep_night_t *current_night = &sleep_data.nights[sleep_data.current_index];
    
    // If date code doesn't match, we need to start a new night
    if (current_night->date_code != today_code) {
        // Move to next night in circular buffer
        sleep_data.current_index = (sleep_data.current_index + 1) % SLEEP_NIGHTS_STORED;
        current_night = &sleep_data.nights[sleep_data.current_index];
        
        // Clear the new night's data
        memset(current_night->night_data, 0, SLEEP_BYTES_PER_NIGHT);
        current_night->date_code = today_code;
        
        sleep_data_dirty = true;
    }
}

// Get 6D orientation from accelerometer
static uint8_t get_current_orientation(void) {
#ifdef I2C_SERCOM
    /* Read SIXD_SRC register directly; driver has no lis2dw_get_6d_source() wrapper */
    uint8_t source = watch_i2c_read8(LIS2DW_ADDRESS, LIS2DW_REG_SIXD_SRC);
    if (source & LIS2DW_WAKE_UP_SRC_VAL_ZH) {
        return SLEEP_ORIENTATION_FACE_UP;
    } else if (source & LIS2DW_WAKE_UP_SRC_VAL_ZL) {
        return SLEEP_ORIENTATION_FACE_DOWN;
    } else {
        return SLEEP_ORIENTATION_TILTED;
    }
#else
    /* No accelerometer on boards without I2C (e.g. sensorwatch_red) */
    return SLEEP_ORIENTATION_UNKNOWN;
#endif
}

// Log an orientation change during sleep
void sleep_tracking_log_orientation(uint8_t orientation) {
    // Only track if we have an accelerometer
    if (!movement_state.has_lis2dw) {
        return;
    }
    
    // Get current bin
    uint8_t bin = sleep_tracking_get_current_bin();
    if (bin == 255) {
        return;  // Not in sleep window
    }
    
    // Make sure we're tracking the right night
    check_and_start_new_night();
    
    // Update the bin
    sleep_night_t *current_night = &sleep_data.nights[sleep_data.current_index];
    set_bin_orientation(current_night, bin, orientation);
    
    sleep_data_dirty = true;
}

// Get sleep data for a specific night (0 = tonight, 1 = last night, etc.)
bool sleep_tracking_get_night_data(uint8_t days_ago, sleep_night_t *out_night) {
    if (days_ago >= SLEEP_NIGHTS_STORED || out_night == NULL) {
        return false;
    }
    
    // Calculate index in circular buffer
    int index = sleep_data.current_index - days_ago;
    if (index < 0) {
        index += SLEEP_NIGHTS_STORED;
    }
    
    memcpy(out_night, &sleep_data.nights[index], sizeof(sleep_night_t));
    
    // Return true only if this night has data (date_code != 0)
    return (out_night->date_code != 0);
}

// Count orientation changes for a given night (restlessness metric)
uint8_t sleep_tracking_count_orientation_changes(const sleep_night_t *night) {
    uint8_t changes = 0;
    uint8_t prev_orientation = SLEEP_ORIENTATION_UNKNOWN;
    
    for (uint8_t bin = 0; bin < SLEEP_BINS_PER_NIGHT; bin++) {
        uint8_t orientation = get_bin_orientation(night, bin);
        
        if (orientation != SLEEP_ORIENTATION_UNKNOWN && 
            prev_orientation != SLEEP_ORIENTATION_UNKNOWN &&
            orientation != prev_orientation) {
            changes++;
        }
        
        if (orientation != SLEEP_ORIENTATION_UNKNOWN) {
            prev_orientation = orientation;
        }
    }
    
    return changes;
}

// Check if current time is outside active hours window.
// Active hours are configurable via BKUP[2] register.
// Returns true if outside active hours window (i.e., in sleep window).
static bool is_sleep_window(void) {
    // Get active hours settings from BKUP[2]
    movement_active_hours_t settings = movement_get_active_hours();
    
    // If active hours are disabled, never consider it sleep time
    if (!settings.bit.enabled) {
        return false;
    }
    
    // Convert current local time to quarter-hours (15-minute increments)
    watch_date_time_t now = movement_get_local_date_time();
    uint8_t current_quarter_hours = (now.unit.hour * 4) + (now.unit.minute / 15);
    
    uint8_t start = settings.bit.start_quarter_hours;
    uint8_t end = settings.bit.end_quarter_hours;
    
    // Check if current time is in sleep window (outside active hours)
    if (start < end) {
        // Active hours don't wrap midnight (e.g., 08:00-22:00)
        // Sleep window is before start OR after end
        return (current_quarter_hours < start || current_quarter_hours >= end);
    } else if (start > end) {
        // Active hours wrap midnight (e.g., 22:00-08:00)
        // Sleep window is after end AND before start
        return (current_quarter_hours >= end && current_quarter_hours < start);
    } else {
        // start == end means 24-hour active (no sleep window)
        return false;
    }
}

// Check if wearer is confirmed to be asleep.
// Returns true only if BOTH conditions are met:
// 1. Current time is in sleep window (outside active hours)
// 2. Accelerometer reports stationary/sleep state
// This prevents false positives from just lying still during the day.
static bool is_confirmed_asleep(void) {
    // First check: must be in sleep window
    if (!is_sleep_window()) {
        return false;
    }
    
    // Second check: accelerometer must confirm stationary state
    // Only check if we have an accelerometer
    if (!movement_state.has_lis2dw) {
        // No accelerometer: fall back to time-only check
        return true;
    }
    
    // Read non-destructive LIS2DW STATUS register (0x27) SLEEP_STATE bit (1 = stationary/asleep).
    // Temporarily enable I2C if invoked inside deep sleep where SDA/SCL pins are disabled.
#ifdef I2C_SERCOM
    bool reenable_i2c = movement_volatile_state.is_sleeping;
    if (reenable_i2c) watch_enable_i2c();
    uint8_t status = watch_i2c_read8(LIS2DW_ADDRESS, LIS2DW_REG_STATUS);
    if (reenable_i2c) watch_disable_i2c();
    return (status & LIS2DW_STATUS_VAL_SLEEP_STATE) != 0;
#else
    return true;
#endif
}

// Smart Alarm Pre-Wake Detection Support (Stream 3)
// These functions enable the smart alarm to wake the user during light sleep
// within a configured time window, improving wake quality.

// Global state for smart alarm tracking
// This tracks motion events during the pre-wake monitoring period
static struct {
    uint8_t motion_event_count;     // Count of motion events in tracking window
    uint8_t orientation_changes;    // Count of orientation changes
    uint32_t last_motion_time;      // Timestamp of last motion event (minutes of day, 0-1439)
    bool tracking_active;           // Whether we're actively monitoring for light sleep
} smart_alarm_tracking = {0, 0, 0, false};

// Get smart alarm configuration from BKUP[4] register (avoids BKUP[3] Phase Engine toggle)
// Returns true if smart alarm is enabled, false otherwise
// Outputs window_start and window_end in 15-minute increments (0-95)
static bool get_smart_alarm_config(uint8_t *window_start, uint8_t *window_end) {
    uint32_t config = watch_get_backup_data(4);

    
    *window_start = (config >> 0) & 0x7F;   // Bits 0-6
    *window_end = (config >> 7) & 0x7F;     // Bits 7-13
    bool enabled = (config >> 14) & 0x01;   // Bit 14
    
    return enabled;
}

// Check if current time is approaching the alarm window (15 minutes before start).
// Returns true to trigger accelerometer ramp-up for light sleep detection.
static bool is_approaching_alarm_window(void) {
    uint8_t window_start, window_end;
    
    // Check if smart alarm is enabled
    if (!get_smart_alarm_config(&window_start, &window_end)) {
        return false;
    }
    
    // Get current local time and convert to 15-minute increment index
    watch_date_time_t now = movement_get_local_date_time();
    uint8_t current_increment = (now.unit.hour * 4) + (now.unit.minute / 15);
    
    // Calculate 15 minutes before window start
    // Handle wraparound (e.g., window at 00:00 means pre-wake at 23:45)
    uint8_t prewake_increment = (window_start > 0) ? (window_start - 1) : 95;
    
    // We're approaching if we're at the pre-wake time
    // or anywhere between pre-wake and window end
    bool in_prewake_window = false;
    if (prewake_increment < window_end) {
        // Normal case: window doesn't wrap midnight
        in_prewake_window = (current_increment >= prewake_increment && 
                             current_increment <= window_end);
    } else {
        // Window wraps midnight
        in_prewake_window = (current_increment >= prewake_increment || 
                             current_increment <= window_end);
    }
    
    return in_prewake_window;
}

// Check if light sleep is detected based on accelerometer activity.
// Light sleep is characterized by increased motion and orientation changes
// compared to deep sleep baseline.
// Returns true if light sleep indicators are present.
static bool is_light_sleep_detected(void) {
    // Only valid if we have an accelerometer and tracking is active
    if (!movement_state.has_lis2dw || !smart_alarm_tracking.tracking_active) {
        return false;
    }
    
    // Light sleep detection criteria:
    // 1. At least 2 motion events in the last 5 minutes (indicates restlessness)
    // 2. OR at least 1 orientation change (indicates position shift)
    
    // Get current local time as minutes-of-day (0-1439)
    watch_date_time_t now = movement_get_local_date_time();
    uint32_t current_minutes = now.unit.hour * 60 + now.unit.minute;

    // Check if we have recent motion (within last 5 minutes).
    // Use modular arithmetic to handle midnight rollover (e.g., current=0:05, last=23:55 → 10 min).
    uint32_t minutes_since_motion = ((current_minutes - smart_alarm_tracking.last_motion_time + 1440) % 1440);
    bool recent_motion = (minutes_since_motion < 5);
    
    // Light sleep detected if:
    // - Multiple motion events AND recent activity
    // - OR orientation changes detected
    bool light_sleep = (smart_alarm_tracking.motion_event_count >= 2 && recent_motion) ||
                       (smart_alarm_tracking.orientation_changes >= 1);
    
    return light_sleep;
}

// Reset smart alarm tracking state
// Called when alarm fires or user wakes naturally
static void reset_smart_alarm_tracking(void) {
    smart_alarm_tracking.motion_event_count = 0;
    smart_alarm_tracking.orientation_changes = 0;
    smart_alarm_tracking.last_motion_time = 0;
    smart_alarm_tracking.tracking_active = false;
}

// Update smart alarm tracking with new motion event
// Called from the deferred wake handler (not ISR)
static void update_smart_alarm_tracking(bool is_orientation_change) {
    if (!smart_alarm_tracking.tracking_active) {
        return;
    }
    
    // Increment motion event counter
    smart_alarm_tracking.motion_event_count++;
    
    // Track orientation changes separately
    if (is_orientation_change) {
        smart_alarm_tracking.orientation_changes++;
    }
    
    // Update timestamp as local minutes-of-day (matches is_light_sleep_detected rollover math)
    watch_date_time_t now = movement_get_local_date_time();
    smart_alarm_tracking.last_motion_time = now.unit.hour * 60 + now.unit.minute;
}

// Deferred handler for accelerometer wake events.
// Must NOT be called from an ISR — it performs blocking I2C reads.
// Called by app_loop on the next tick after accelerometer_woke is set.
static void _movement_handle_accelerometer_wake(void) {
    // Request 25 Hz adaptive FIFO upshift when awake (stay at 1.6 Hz during confirmed sleep)
    if (movement_state.has_lis2dw && !is_confirmed_asleep()) {
        motion_gait_on_wakeup((motion_gait_state_t *)&movement_state.motion_gait);
        _movement_service_motion_fifo(true);
    }

    // Check interrupt source via I2C (safe here — we are in the main loop).
    lis2dw_interrupt_source_t int_src = lis2dw_get_interrupt_source();

    bool is_tap = (int_src & (LIS2DW_INTERRUPT_SRC_DOUBLE_TAP | LIS2DW_INTERRUPT_SRC_SINGLE_TAP)) != 0;
    bool is_orientation_change = (int_src & LIS2DW_INTERRUPT_SRC_6D) != 0;

    if (is_tap) {
        // This was a tap - set pending accelerometer flag for event processing
        movement_volatile_state.has_pending_accelerometer = true;
    }

    // Smart Alarm Pre-Wake Monitoring (Stream 3)
    // If we're approaching the alarm window, activate tracking and monitor for light sleep
    if (is_approaching_alarm_window()) {
        // Activate tracking if not already active
        if (!smart_alarm_tracking.tracking_active) {
            smart_alarm_tracking.tracking_active = true;
        }

        // Update tracking with this motion event
        update_smart_alarm_tracking(is_orientation_change);

        // Check if light sleep is detected
        if (is_light_sleep_detected()) {
            // Trigger alarm immediately — light sleep detected within window.
            // Dispatch EVENT_BACKGROUND_TASK directly to the smart alarm face
            // so its own handler (not the generic minute-alarm path) fires the alarm.
            movement_event_t bg_event = { EVENT_BACKGROUND_TASK, 0 };
            for (uint8_t fi = 0; fi < MOVEMENT_NUM_FACES; fi++) {
                if (watch_faces[fi].loop == smart_alarm_face_loop) {
                    watch_faces[fi].loop(bg_event, watch_face_contexts[fi]);
                    break;
                }
            }
            reset_smart_alarm_tracking();
        }
    } else {
        // Not in alarm window — reset tracking if it was active
        if (smart_alarm_tracking.tracking_active) {
            reset_smart_alarm_tracking();
        }
    }

    // Active Hours Sleep Mode: Suppress motion wake during confirmed sleep.
    // This prevents wrist rolls from waking the display at night while still
    // allowing tap-to-wake (INT1/A3) and button wake to function normally.
    // Motion wake only suppressed when BOTH time window and accelerometer agree.
    // Exception: Don't suppress during smart alarm pre-wake window (let tracking happen).
    if (is_confirmed_asleep() && !is_approaching_alarm_window()) {
        // Stream 4: Log orientation changes during sleep
        uint8_t orientation = get_current_orientation();
        sleep_tracking_log_orientation(orientation);

        // We're in confirmed sleep — only process tap events, ignore motion.
        return;
    }

    // Not in sleep mode: notify active face, but only reset LE inactivity timeout on explicit tap
    // (prevents everyday arm/desk motion from blocking Low-Energy sleep all day).
    movement_volatile_state.pending_events |= 1 << EVENT_ACCELEROMETER_WAKE;
    if (is_tap) {
        _movement_reset_inactivity_countdown();
    }
}

void cb_accelerometer_wake(void) {
    // ISR — keep this minimal. No I2C reads allowed inside an interrupt handler.
    // Count motion wake directly in RAM so Low Energy sleep mode never loses actigraphy epochs.
#ifdef PHASE_ENGINE_ENABLED
    if (movement_state.sensors.epoch_movement_count < 255) {
        movement_state.sensors.epoch_movement_count++;
    }
    if (movement_state.sensors.hourly_movement_count < 255) {
        movement_state.sensors.hourly_movement_count++;
    }
#endif
    movement_volatile_state.accelerometer_woke = true;
}

uint8_t movement_get_num_faces(void) {
    return (uint8_t)MOVEMENT_NUM_FACES;
}
