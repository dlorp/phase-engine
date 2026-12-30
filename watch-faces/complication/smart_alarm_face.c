/*
 * MIT License
 *
 * Copyright (c) 2026 dlorp
 * Based on alarm_face.c by Josh Berson and Joey Castillo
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

#include <stdlib.h>
#include <string.h>
#include "smart_alarm_face.h"
#include "watch.h"
#include "watch_utility.h"

extern volatile movement_state_t movement_state;

#define SMART_ALARM_BKUP_REG 4

static void _smart_alarm_save(const smart_alarm_state_t *state) {
    uint32_t bkup = (state->window_start  & 0x7F)        |
                    ((state->window_end   & 0x7F) << 7)  |
                    ((state->alarm_enabled & 0x01) << 14);
    watch_store_backup_data(bkup, SMART_ALARM_BKUP_REG);
}

// Fairy Fountain alarm tune - progressive wake sequence
// 3-phase acceleration: Dreamy → Building → Urgent
// B4-E5-A5-B5 warm lower octave, progressing to B5-E6-A6-B6 high cascade
static const int8_t smart_alarm_tune[] = {
    // === CYCLE 1 ===
    // Phase 1: Dreamy harp (B4-E5-A5-B5)
    BUZZER_NOTE_B4, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_E5, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_A5, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_B5, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_B4, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_E5, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_A5, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_B5, 10, BUZZER_NOTE_REST, 2,
    // Phase 2: Building tempo
    BUZZER_NOTE_B4, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E5, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_A5, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B5, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B4, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E5, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_A5, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B5, 6, BUZZER_NOTE_REST, 1,
    // Phase 3: Urgent octave jump (B5-E6-A6-B6)
    BUZZER_NOTE_B5, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E6, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_A6, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B6, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B5, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E6, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_A6, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B6, 3, BUZZER_NOTE_REST, 10,
    
    // === CYCLE 2 ===
    BUZZER_NOTE_B4, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_E5, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_A5, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_B5, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_B4, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_E5, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_A5, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_B5, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_B4, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E5, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_A5, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B5, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B4, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E5, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_A5, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B5, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B5, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E6, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_A6, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B6, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B5, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E6, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_A6, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B6, 3, BUZZER_NOTE_REST, 10,
    
    // === CYCLE 3 ===
    BUZZER_NOTE_B4, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_E5, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_A5, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_B5, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_B4, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_E5, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_A5, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_B5, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_B4, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E5, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_A5, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B5, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B4, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E5, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_A5, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B5, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B5, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E6, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_A6, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B6, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B5, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E6, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_A6, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B6, 3, BUZZER_NOTE_REST, 10,
    0  // End marker
};

// Convert 15-minute increment index to hour and minute
// increment: 0-95 (0=00:00, 4=01:00, 95=23:45)
static void _increment_to_time(uint8_t increment, uint8_t *hour, uint8_t *minute) {
    *hour = (increment * 15) / 60;
    *minute = (increment * 15) % 60;
}

// Convert hour and minute to 15-minute increment index
static uint8_t _time_to_increment(uint8_t hour, uint8_t minute) {
    return (hour * 4) + (minute / 15);
}

// Display the alarm window on screen
// Shows window as "06:45-07:15" or "S 06:45" / "E 07:15" when setting
static void _smart_alarm_display_window(smart_alarm_state_t *state) {
    uint8_t start_hour, start_minute, end_hour, end_minute;
    _increment_to_time(state->window_start, &start_hour, &start_minute);
    _increment_to_time(state->window_end, &end_hour, &end_minute);

    // Handle 12/24 hour display
    uint8_t display_start_hour = start_hour;
    uint8_t display_end_hour = end_hour;
    bool start_pm = false;
    bool end_pm = false;

    if (movement_clock_mode_24h()) {
        watch_set_indicator(WATCH_INDICATOR_24H);
    } else {
        // Convert to 12-hour format
        start_pm = (start_hour >= 12);
        end_pm = (end_hour >= 12);
        display_start_hour = start_hour % 12;
        if (display_start_hour == 0) display_start_hour = 12;
        display_end_hour = end_hour % 12;
        if (display_end_hour == 0) display_end_hour = 12;
    }

    char lcdbuf[8];
    char top_r[6];
    uint8_t width_inc = (state->window_end >= state->window_start)
                      ? (uint8_t)(state->window_end - state->window_start)
                      : (uint8_t)(96 - state->window_start + state->window_end);
    uint16_t width_min = (uint16_t)width_inc * 15u;
    if (width_min <= 30u) {
        // Show window width in minutes (0..30; Classic LCD Pos 2 safe)
        watch_clear_indicator(WATCH_INDICATOR_LAP);
        snprintf(top_r, sizeof(top_r), "%2u", (unsigned)width_min);
    } else {
        // Show rounded whole hours (1..24; Classic LCD Pos 2 safe) with LAP indicator
        uint16_t width_hr = (width_min + 30u) / 60u;
        if (width_hr > 24u) width_hr = 24u;
        watch_set_indicator(WATCH_INDICATOR_LAP);
        snprintf(top_r, sizeof(top_r), "%2u", (unsigned)width_hr);
    }

    if (state->setting_mode == SMART_ALARM_SETTING_WINDOW_START) {
        watch_display_text_with_fallback(WATCH_POSITION_TOP_LEFT, "StA", "St");
        watch_display_text(WATCH_POSITION_TOP_RIGHT, top_r);
        snprintf(lcdbuf, sizeof(lcdbuf), "%2u%02u  ", (unsigned)display_start_hour, (unsigned)start_minute);
        if (!movement_clock_mode_24h() && start_pm) {
            watch_set_indicator(WATCH_INDICATOR_PM);
        } else {
            watch_clear_indicator(WATCH_INDICATOR_PM);
        }
    } else if (state->setting_mode == SMART_ALARM_SETTING_WINDOW_END) {
        watch_display_text_with_fallback(WATCH_POSITION_TOP_LEFT, "EnD", "En");
        watch_display_text(WATCH_POSITION_TOP_RIGHT, top_r);
        snprintf(lcdbuf, sizeof(lcdbuf), "%2u%02u  ", (unsigned)display_end_hour, (unsigned)end_minute);
        if (!movement_clock_mode_24h() && end_pm) {
            watch_set_indicator(WATCH_INDICATOR_PM);
        } else {
            watch_clear_indicator(WATCH_INDICATOR_PM);
        }
    } else {
        watch_display_text_with_fallback(WATCH_POSITION_TOP_LEFT, "SmA", "SA");
        watch_display_text(WATCH_POSITION_TOP_RIGHT, top_r);
        snprintf(lcdbuf, sizeof(lcdbuf), "%2u%02u  ", (unsigned)display_start_hour, (unsigned)start_minute);
        if (!movement_clock_mode_24h() && start_pm) {
            watch_set_indicator(WATCH_INDICATOR_PM);
        } else {
            watch_clear_indicator(WATCH_INDICATOR_PM);
        }
    }

    watch_display_text(WATCH_POSITION_BOTTOM, lcdbuf);
}

static inline void button_beep(void) {
    if (movement_button_should_sound()) {
        watch_buzzer_play_note_with_volume(BUZZER_NOTE_C7, 50, movement_button_volume());
    }
}

// Update LED breathing pattern based on tune phase
static void _update_alarm_led(smart_alarm_state_t *state) {
    // Get user's preferred LED color (4-bit values)
    movement_color_t color = movement_backlight_color();
    
    // Calculate which cycle and phase we're in
    // Each cycle is ~194 ticks (phase1: 96, phase2: 56, phase3: 42)
    uint16_t cycle_tick = state->alarm_ticks % 194;
    uint8_t brightness;
    
    if (cycle_tick < 96) {
        // Phase 1: Slow breathing (10+2 tick notes)
        // Sine wave breathing over 12 ticks per note
        uint16_t phase_tick = cycle_tick % 12;
        brightness = 128 + (127 * phase_tick / 12);  // 128-255 (50-100%)
    } else if (cycle_tick < 152) {
        // Phase 2: Medium breathing (6+1 tick notes)
        uint16_t phase_tick = (cycle_tick - 96) % 7;
        brightness = 192 + (63 * phase_tick / 7);  // 192-255 (75-100%)
    } else {
        // Phase 3: Fast breathing (3+1 tick notes)
        uint16_t phase_tick = (cycle_tick - 152) % 4;
        brightness = 224 + (31 * phase_tick / 4);  // 224-255 (88-100%)
    }
    
    // Convert 4-bit color to 8-bit and apply brightness scaling
    uint8_t red = ((color.red | (color.red << 4)) * brightness) / 255;
    uint8_t green = ((color.green | (color.green << 4)) * brightness) / 255;
    uint8_t blue = ((color.blue | (color.blue << 4)) * brightness) / 255;
    
    movement_force_led_on(red, green, blue);
}

//
// Exported functions
//

void smart_alarm_face_setup(uint8_t watch_face_index, void **context_ptr) {
    if (*context_ptr == NULL) {
        *context_ptr = malloc(sizeof(smart_alarm_state_t));
        smart_alarm_state_t *state = (smart_alarm_state_t *)*context_ptr;
        memset(*context_ptr, 0, sizeof(smart_alarm_state_t));
        state->watch_face_index = watch_face_index;

        // Restore settings from BKUP[4] if previously saved
        // Format: bits 0-6 = window_start, bits 7-13 = window_end, bit 14 = alarm_enabled
        uint32_t bkup = watch_get_backup_data(SMART_ALARM_BKUP_REG);
        if (bkup != 0) {
            state->window_start   = (bkup >> 0)  & 0x7F;
            state->window_end     = (bkup >> 7)  & 0x7F;
            state->alarm_enabled  = (bkup >> 14) & 0x01;
            if (state->window_start >= 96) state->window_start = 27;
            if (state->window_end >= 96)   state->window_end = 29;
        } else {
            state->window_start = 27;  // 06:45
            state->window_end = 29;    // 07:15
            state->alarm_enabled = 0;
        }
        state->setting_mode = SMART_ALARM_SETTING_NONE;
    } else {
        ((smart_alarm_state_t *)*context_ptr)->watch_face_index = watch_face_index;
    }
}

void smart_alarm_face_activate(void *context) {
    smart_alarm_state_t *state = (smart_alarm_state_t *)context;
    state->setting_mode = SMART_ALARM_SETTING_NONE;
}

void smart_alarm_face_resign(void *context) {
    smart_alarm_state_t *state = (smart_alarm_state_t *)context;
    if (state->alarming) {
        state->alarming = false;
        movement_force_led_off();
        watch_buzzer_abort_sequence();
    }
    movement_request_tick_frequency(1);
    _smart_alarm_save(state);
}

bool smart_alarm_face_loop(movement_event_t event, void *context) {
    smart_alarm_state_t *state = (smart_alarm_state_t *)context;

    switch (event.event_type) {
        case EVENT_ACTIVATE:
            if (state->alarming) {
                movement_request_tick_frequency(8);
            }
            watch_display_text_with_fallback(WATCH_POSITION_TOP_LEFT, "SmA", "SA");
            if (state->alarm_enabled) {
                watch_set_indicator(WATCH_INDICATOR_SIGNAL);
            }
            watch_set_colon();
            _smart_alarm_display_window(state);
            break;

        case EVENT_TICK:
            // Handle LED breathing during alarm
            if (state->alarming) {
                state->alarm_ticks++;
                _update_alarm_led(state);
                // Stop alarm after ~600 ticks (~75 seconds, 3 full cycles)
                if (state->alarm_ticks >= 600) {
                    state->alarming = false;
                    movement_force_led_off();
                    watch_buzzer_abort_sequence();
                    movement_request_tick_frequency(1);
                }
                break;
            }
            
            // In normal mode, no action needed
            if (state->setting_mode == SMART_ALARM_SETTING_NONE) {
                break;
            }

            // In setting mode, blink the time being set
            _smart_alarm_display_window(state);
            if (event.subsecond % 2 == 0) {
                watch_display_text(WATCH_POSITION_BOTTOM, "      ");
            }
            break;

        case EVENT_LIGHT_BUTTON_DOWN:
            // If alarm is playing, dismiss it
            if (state->alarming) {
                state->alarming = false;
                movement_force_led_off();
                watch_buzzer_abort_sequence();
                movement_request_tick_frequency(1);
                break;
            }
            
            switch (state->setting_mode) {
                case SMART_ALARM_SETTING_NONE:
                    // Normal mode: illuminate LED
                    movement_illuminate_led();
                    break;
                case SMART_ALARM_SETTING_WINDOW_START:
                    // Move to setting window end
                    state->setting_mode = SMART_ALARM_SETTING_WINDOW_END;
                    break;
                case SMART_ALARM_SETTING_WINDOW_END:
                    // Done setting, return to normal mode
                    state->setting_mode = SMART_ALARM_SETTING_NONE;
                    movement_request_tick_frequency(1);
                    button_beep();
                    // Enable alarm since user just configured it
                    state->alarm_enabled = 1;
                    movement_set_alarm_enabled(true);
                    watch_set_indicator(WATCH_INDICATOR_SIGNAL);
                    _smart_alarm_display_window(state);
                    // Persist settings immediately after window is confirmed
                    _smart_alarm_save(state);
                    break;
            }
            break;

        case EVENT_ALARM_BUTTON_UP:
            // If alarm is playing, dismiss it
            if (state->alarming) {
                state->alarming = false;
                movement_force_led_off();
                watch_buzzer_abort_sequence();
                movement_request_tick_frequency(1);
                break;
            }
            
            if (state->setting_mode == SMART_ALARM_SETTING_NONE) {
                // Toggle alarm on/off
                state->alarm_enabled ^= 1;
                if (state->alarm_enabled) {
                    watch_set_indicator(WATCH_INDICATOR_SIGNAL);
                    movement_set_alarm_enabled(true);
                } else {
                    watch_clear_indicator(WATCH_INDICATOR_SIGNAL);
                    movement_set_alarm_enabled(false);
                }
                _smart_alarm_save(state);
            }
            break;

        case EVENT_ALARM_BUTTON_DOWN:
            switch (state->setting_mode) {
                case SMART_ALARM_SETTING_NONE:
                    // Nothing to do, alarm toggle handled in BUTTON_UP
                    break;
                case SMART_ALARM_SETTING_WINDOW_START:
                    // Increment window start by 15 minutes
                    state->window_start = (state->window_start + 1) % 96;
                    // Ensure window end is after window start
                    if (state->window_end <= state->window_start) {
                        state->window_end = (state->window_start + 1) % 96;
                    }
                    _smart_alarm_display_window(state);
                    break;
                case SMART_ALARM_SETTING_WINDOW_END:
                    // Increment window end by 15 minutes
                    state->window_end = (state->window_end + 1) % 96;
                    // Ensure window end is after window start
                    if (state->window_end <= state->window_start) {
                        state->window_end = (state->window_start + 1) % 96;
                    }
                    _smart_alarm_display_window(state);
                    break;
            }
            break;

        case EVENT_ALARM_LONG_PRESS:
            if (state->setting_mode == SMART_ALARM_SETTING_NONE) {
                // Enter setting mode for window start
                state->setting_mode = SMART_ALARM_SETTING_WINDOW_START;
                movement_request_tick_frequency(4);
                button_beep();
            }
            break;

        case EVENT_BACKGROUND_TASK: {
            watch_date_time_t now = movement_get_local_date_time();
            state->last_fired_day = watch_utility_days_since_new_year(
                now.unit.year + WATCH_RTC_REFERENCE_YEAR,
                now.unit.month,
                now.unit.day
            );
            state->alarming = true;
            state->alarm_ticks = 0;
            // Only switch faces if not already active (avoid calling resign() and self-aborting)
            if (movement_state.current_face_idx != state->watch_face_index) {
                movement_move_to_face(state->watch_face_index);
            } else {
                movement_request_tick_frequency(8);  // 8Hz for smooth LED breathing
            }
            movement_play_sequence((int8_t *)smart_alarm_tune, BUZZER_PRIORITY_ALARM);
            break;
        }

        case EVENT_TIMEOUT:
            if (!state->alarming) {
                movement_move_to_face(0);
            }
            break;

        case EVENT_LOW_ENERGY_UPDATE:
            if (state->alarming) {
                state->alarming = false;
                movement_force_led_off();
                watch_buzzer_abort_sequence();
            }
            break;

        default:
            movement_default_loop_handler(event);
            break;
    }

    return !state->alarming;
}

movement_watch_face_advisory_t smart_alarm_face_advise(void *context) {
    smart_alarm_state_t *state = (smart_alarm_state_t *)context;
    movement_watch_face_advisory_t retval = { 0 };

    if (state->alarm_enabled && !state->alarming) {
        watch_date_time_t now = movement_get_local_date_time();
        uint16_t today = watch_utility_days_since_new_year(
            now.unit.year + WATCH_RTC_REFERENCE_YEAR,
            now.unit.month,
            now.unit.day
        );
        uint8_t current_increment = _time_to_increment(now.unit.hour, now.unit.minute);
        // Trigger once per day at exact start minute of window_end
        retval.wants_background_task = (current_increment == state->window_end &&
                                        (now.unit.minute % 15) == 0 &&
                                        state->last_fired_day != today);
    }

    return retval;
}
