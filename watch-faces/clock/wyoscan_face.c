/*
 * MIT License
 *
 * Copyright (c) 2023 <#author_name#>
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
#include <stdio.h>
#include "wyoscan_face.h"
#include "watch_slcd.h"
#include "watch_common_display.h"
#include "watch_utility.h"

#ifdef PHASE_ENGINE_ENABLED
#include "../../lib/phase/playlist.h"
extern volatile movement_state_t movement_state;
#endif

/*
 * Wyoscan Face (Unbroken Original Pen-Stroke Reveal -> 1 Hz Static Default)
 *
 * Inspired by Dexter Sinister / Halmos Wyoscan, tuned for CR2016 longevity:
 * - Default Burst-Scan mode sweeps the full, unbroken original segment_map
 *   left-to-right across all 6 digits (HH:MM:SS) from a blank face at 32 Hz
 *   (48 frames = 1.50 s) on face entry, wake, or minute rollover, then settles
 *   seamlessly onto static HH:MM:SS at 1 Hz (saving ~12-18 uA vs continuous).
 * - Honors global `movement_is_no_sweep_enabled()` (instant 0 ms snap at 1 Hz).
 * - Safe on both Classic F-91W LCD (authentic segment_map) and Custom LCD
 *   (progressive 6-digit reveal).
 * - Short ALARM toggles Top-Row header between Weekday+Day and Phase Zone+Score.
 * - Long ALARM (LONG_UP) toggles opt-in Continuous Art-Scan mode at 32 Hz
 *   (auto-reverting to Burst-Scan on Low-Energy entry).
 */
static const char *const segment_map[10] = {
    "AXFBDEXC",  // 0
    "BXXXCXXX",  // 1
    "ABGEXXXD",  // 2
    "ABGXXXCD",  // 3
    "FXGBXXXC",  // 4
    "AXFXGXCD",  // 5
    "AXFEDCXG",  // 6
    "AXXBXXCX",  // 7
    "AFGCDEXB",  // 8
    "AFGBXXCD"   // 9
};

// Classic F-91W COM/SEG map for positions 4..9 (HH MM SS), segments A..G
static const uint8_t clock_mapping[6][7][2] = {
    {{1,18}, {2,19}, {0,19}, {1,18}, {0,18}, {2,18}, {1,19}}, // pos 4 (H1)
    {{2,20}, {2,21}, {1,21}, {0,21}, {0,20}, {1,17}, {1,20}}, // pos 5 (H2)
    {{0,22}, {2,23}, {0,23}, {0,22}, {1,22}, {2,22}, {1,23}}, // pos 6 (M1)
    {{2,1},  {2,10}, {0,1},  {0,0},  {1,0},  {2,0},  {1,1}},  // pos 7 (M2)
    {{2,2},  {2,3},  {0,4},  {0,3},  {0,2},  {1,2},  {1,3}},  // pos 8 (S1)
    {{2,4},  {2,5},  {1,6},  {0,6},  {0,5},  {1,4},  {1,5}},  // pos 9 (S2)
};

static uint8_t _format_hour_value(uint8_t hr24) {
    if (movement_clock_mode_24h()) {
        return hr24;
    }
    uint8_t hr12 = hr24 % 12;
    return (hr12 == 0) ? 12 : hr12;
}

static uint8_t _format_hour(uint8_t hr24) {
    if (movement_clock_mode_24h()) {
        watch_clear_indicator(WATCH_INDICATOR_PM);
        watch_set_indicator(WATCH_INDICATOR_24H);
        return hr24;
    }
    watch_clear_indicator(WATCH_INDICATOR_24H);
    if (hr24 >= 12) watch_set_indicator(WATCH_INDICATOR_PM);
    else watch_clear_indicator(WATCH_INDICATOR_PM);
    return _format_hour_value(hr24);
}

static void _wyoscan_render_indicators(wyoscan_state_t *state, watch_date_time_t dt) {
    if (movement_alarm_enabled()) watch_set_indicator(WATCH_INDICATOR_SIGNAL);
    else watch_clear_indicator(WATCH_INDICATOR_SIGNAL);

    if (movement_chime_should_sound()) watch_set_indicator(WATCH_INDICATOR_BELL);
    else watch_clear_indicator(WATCH_INDICATOR_BELL);

    if (dt.unit.day != state->last_battery_check) {
        state->last_battery_check = dt.unit.day;
        state->battery_low = (watch_get_vcc_voltage() < 2400);
    }
    if (watch_get_lcd_type() == WATCH_LCD_TYPE_CUSTOM) {
        if (state->battery_low) watch_set_indicator(WATCH_INDICATOR_ARROWS);
        else watch_clear_indicator(WATCH_INDICATOR_ARROWS);
    } else {
        if (state->battery_low) watch_set_indicator(WATCH_INDICATOR_LAP);
        else watch_clear_indicator(WATCH_INDICATOR_LAP);
    }
}

static void _wyoscan_render_top(wyoscan_state_t *state, watch_date_time_t dt) {
    char top_r[4];
#ifdef PHASE_ENGINE_ENABLED
    if (state->show_phase_header && movement_get_reserved().bit.phase_engine_enabled) {
        static const char *const zone_tags[4] = {"Er", "Mo", "AC", "dE"};
        phase_zone_t z = playlist_get_zone((const playlist_state_t *)&movement_state.playlist);
        uint8_t score = movement_state.phase.last_phase_score;
        if (score > 99) score = 99;
        watch_display_text(WATCH_POSITION_TOP_LEFT, zone_tags[(uint8_t)z & 0x03u]);
        // Classic LCD Pos 2 cannot render 4..9 cleanly; show tens+ones <=39 or space+level
        if (watch_get_lcd_type() == WATCH_LCD_TYPE_CUSTOM || score <= 39) {
            snprintf(top_r, sizeof(top_r), "%2u", (unsigned)score);
        } else {
            snprintf(top_r, sizeof(top_r), " %u", (unsigned)(score / 10u));
        }
        watch_display_text(WATCH_POSITION_TOP_RIGHT, top_r);
        return;
    }
#else
    (void)state;
#endif
    watch_display_text_with_fallback(WATCH_POSITION_TOP_LEFT,
        watch_utility_get_long_weekday(dt), watch_utility_get_weekday(dt));
    snprintf(top_r, sizeof(top_r), "%2u", (unsigned)dt.unit.day);
    watch_display_text(WATCH_POSITION_TOP_RIGHT, top_r);
}

static void _wyoscan_render_static_full(wyoscan_state_t *state, watch_date_time_t dt, bool include_seconds) {
    char buf[8];
    uint8_t hr = _format_hour(dt.unit.hour);
    _wyoscan_render_indicators(state, dt);
    _wyoscan_render_top(state, dt);
    watch_set_colon();
    if (include_seconds) {
        snprintf(buf, sizeof(buf),
                 (movement_clock_mode_24h() == MOVEMENT_CLOCK_MODE_024H) ? "%02u%02u%02u" : "%2u%02u%02u",
                 (unsigned)hr, (unsigned)dt.unit.minute, (unsigned)dt.unit.second);
    } else {
        snprintf(buf, sizeof(buf),
                 (movement_clock_mode_24h() == MOVEMENT_CLOCK_MODE_024H) ? "%02u%02u  " : "%2u%02u  ",
                 (unsigned)hr, (unsigned)dt.unit.minute);
    }
    watch_display_text(WATCH_POSITION_BOTTOM, buf);
    state->previous_date_time = dt.reg;
}

static void _wyoscan_start_burst(wyoscan_state_t *state, watch_date_time_t dt) {
    if (movement_is_no_sweep_enabled()) {
        state->burst_active = false;
        movement_request_tick_frequency(1);
        _wyoscan_render_static_full(state, dt, true);
        return;
    }
    uint8_t hr = _format_hour_value(dt.unit.hour);
    state->time_digits[0] = hr / 10;
    state->time_digits[1] = hr % 10;
    state->time_digits[2] = dt.unit.minute / 10;
    state->time_digits[3] = dt.unit.minute % 10;
    state->time_digits[4] = dt.unit.second / 10;
    state->time_digits[5] = dt.unit.second % 10;
    state->frame = 0;
    state->burst_active = true;
    // Start strictly from a blank face, matching the original Dexter Sinister reveal
    watch_clear_display();
    movement_request_tick_frequency(
        (watch_get_lcd_type() == WATCH_LCD_TYPE_CLASSIC) ? 32 : 16
    );
}

static void _wyoscan_step_burst(wyoscan_state_t *state) {
    watch_date_time_t dt = movement_get_local_date_time();
    if (watch_get_lcd_type() == WATCH_LCD_TYPE_CLASSIC) {
        if (state->frame < 48) {
            // Reveal colon naturally as the scan crosses from hours (pos 0..1) into minutes (pos 2..3)
            if (state->frame == 16) {
                watch_set_colon();
            }
            // Refresh seconds right before drawing S1/S2 (t = 1.0 s) so settle into 1 Hz has zero jump
            if (state->frame == 32) {
                state->time_digits[4] = dt.unit.second / 10;
                state->time_digits[5] = dt.unit.second % 10;
            }
            uint8_t pos = state->frame / 8;
            uint8_t sub = state->frame % 8;
            bool skip_leading_zero = (pos == 0 && state->time_digits[0] == 0 &&
                                      movement_clock_mode_24h() != MOVEMENT_CLOCK_MODE_024H);
            if (!skip_leading_zero) {
                char seg = segment_map[state->time_digits[pos]][sub];
                if (seg >= 'A' && seg <= 'G') {
                    watch_set_pixel(clock_mapping[pos][seg - 'A'][0], clock_mapping[pos][seg - 'A'][1]);
                }
            }
            state->frame++;
            return;
        }
        // All 6 digits are now fully drawn unbroken; reveal top header & indicators and settle at 1 Hz
        state->burst_active = false;
        movement_request_tick_frequency(1);
        uint8_t hr_now = _format_hour(dt.unit.hour);
        _wyoscan_render_indicators(state, dt);
        _wyoscan_render_top(state, dt);
        watch_set_colon();
        // Only rewrite bottom digits if time rolled past what was drawn during the 1.5 s sweep
        if (hr_now / 10 != state->time_digits[0] || hr_now % 10 != state->time_digits[1] ||
            dt.unit.minute / 10 != state->time_digits[2] || dt.unit.minute % 10 != state->time_digits[3] ||
            dt.unit.second / 10 != state->time_digits[4] || dt.unit.second % 10 != state->time_digits[5]) {
            _wyoscan_render_static_full(state, dt, true);
        } else {
            state->previous_date_time = dt.reg;
        }
        return;
    } else {
        // Custom LCD safe progressive 6-digit reveal from blank face (6 frames @ 16 Hz = 375 ms)
        if (state->frame < 6) {
            char buf[7] = "      ";
            uint8_t hr = _format_hour_value(dt.unit.hour);
            char full[7];
            snprintf(full, sizeof(full),
                     (movement_clock_mode_24h() == MOVEMENT_CLOCK_MODE_024H) ? "%02u%02u%02u" : "%2u%02u%02u",
                     (unsigned)hr, (unsigned)dt.unit.minute, (unsigned)dt.unit.second);
            if (state->frame >= 2) {
                watch_set_colon();
            }
            for (uint8_t i = 0; i <= state->frame && i < 6; i++) {
                buf[i] = full[i];
            }
            watch_display_text(WATCH_POSITION_BOTTOM, buf);
            state->frame++;
            return;
        }
    }
    // Settle onto full crisp 1 Hz display and drop tick rate back to 1 Hz
    state->burst_active = false;
    movement_request_tick_frequency(1);
    _wyoscan_render_static_full(state, dt, true);
}

static void _wyoscan_step_continuous(wyoscan_state_t *state) {
    if (watch_get_lcd_type() != WATCH_LCD_TYPE_CLASSIC) {
        // Fallback safely on Custom LCD
        state->continuous_art_mode = false;
        _wyoscan_render_static_full(state, movement_get_local_date_time(), true);
        movement_request_tick_frequency(1);
        return;
    }
    if (state->frame == 0) {
        watch_date_time_t dt = movement_get_local_date_time();
        uint8_t hr = _format_hour(dt.unit.hour);
        _wyoscan_render_indicators(state, dt);
        _wyoscan_render_top(state, dt);
        state->start = 0;
        state->end = 0;
        state->time_digits[0] = hr / 10;
        state->time_digits[1] = hr % 10;
        state->time_digits[2] = dt.unit.minute / 10;
        state->time_digits[3] = dt.unit.minute % 10;
        state->time_digits[4] = dt.unit.second / 10;
        state->time_digits[5] = dt.unit.second % 10;
    }
    if ((uint8_t)((state->end + 1) % MAX_ILLUMINATED_SEGMENTS) == state->start) {
        if (state->illuminated_segments[state->start][0] != 99) {
            watch_clear_pixel(state->illuminated_segments[state->start][0], state->illuminated_segments[state->start][1]);
        }
        state->start = (uint8_t)((state->start + 1) % MAX_ILLUMINATED_SEGMENTS);
    }
    if (state->frame < (64 - MAX_ILLUMINATED_SEGMENTS)) {
        if (state->frame % 32 == 0) {
            if (state->colon) watch_set_colon();
            else watch_clear_colon();
            state->colon = !state->colon;
        }
        uint8_t pos = (uint8_t)((state->frame / 8) % 6);
        uint8_t seg_idx = (uint8_t)(state->frame % 8);
        bool skip_leading_zero = (pos == 0 && state->time_digits[0] == 0 &&
                                  movement_clock_mode_24h() != MOVEMENT_CLOCK_MODE_024H);
        char ch = skip_leading_zero ? 'X' : segment_map[state->time_digits[pos]][seg_idx];
        if (ch == 'X') {
            state->illuminated_segments[state->end][0] = 99;
            state->illuminated_segments[state->end][1] = 99;
        } else {
            uint8_t x = clock_mapping[pos][ch - 'A'][0];
            uint8_t y = clock_mapping[pos][ch - 'A'][1];
            watch_set_pixel(x, y);
            state->illuminated_segments[state->end][0] = x;
            state->illuminated_segments[state->end][1] = y;
        }
        state->end = (uint8_t)((state->end + 1) % MAX_ILLUMINATED_SEGMENTS);
        state->frame++;
    } else if (state->frame < 64) {
        state->end = (uint8_t)((state->end + 1) % MAX_ILLUMINATED_SEGMENTS);
        state->frame++;
    } else {
        state->frame = 0;
    }
}

void wyoscan_face_setup(uint8_t watch_face_index, void ** context_ptr) {
    (void) watch_face_index;
    if (*context_ptr == NULL) {
        *context_ptr = malloc(sizeof(wyoscan_state_t));
        if (*context_ptr) {
            memset(*context_ptr, 0, sizeof(wyoscan_state_t));
        }
    }
}

void wyoscan_face_activate(void *context) {
    wyoscan_state_t *state = (wyoscan_state_t *)context;
    if (watch_sleep_animation_is_running()) watch_stop_sleep_animation();
    state->previous_date_time = 0xFFFFFFFFu;
    state->frame = 0;
    state->start = 0;
    state->end = 0;
    state->burst_active = false;
    watch_date_time_t dt = movement_get_local_date_time();
    if (state->continuous_art_mode && !movement_is_no_sweep_enabled() && watch_get_lcd_type() == WATCH_LCD_TYPE_CLASSIC) {
        watch_clear_display();
        movement_request_tick_frequency(32);
    } else {
        _wyoscan_start_burst(state, dt);
    }
}

bool wyoscan_face_loop(movement_event_t event, void *context) {
    wyoscan_state_t *state = (wyoscan_state_t *)context;
    watch_date_time_t dt;

    switch (event.event_type) {
        case EVENT_ACTIVATE:
            if (!state->burst_active && !state->continuous_art_mode) {
                _wyoscan_render_static_full(state, movement_get_local_date_time(), true);
            }
            break;
        case EVENT_TICK:
            if (state->continuous_art_mode && !movement_is_no_sweep_enabled()) {
                _wyoscan_step_continuous(state);
                break;
            }
            if (state->burst_active) {
                _wyoscan_step_burst(state);
                break;
            }
            dt = movement_get_local_date_time();
            if ((dt.reg >> 6) != (state->previous_date_time >> 6)) {
                // Minute changed: run crisp Burst-Scan reveal (or snap if no_sweep)
                _wyoscan_start_burst(state, dt);
            } else {
                // Ultra-low-power 1 Hz delta update for seconds only
                watch_display_character_lp_seconds('0' + dt.unit.second / 10, 8);
                watch_display_character_lp_seconds('0' + dt.unit.second % 10, 9);
                state->previous_date_time = dt.reg;
            }
            break;
        case EVENT_ALARM_BUTTON_UP:
            state->show_phase_header = !state->show_phase_header;
            if (!state->burst_active) {
                _wyoscan_render_top(state, movement_get_local_date_time());
            }
            break;
        case EVENT_ALARM_LONG_UP:
            if (!movement_is_no_sweep_enabled() && watch_get_lcd_type() == WATCH_LCD_TYPE_CLASSIC) {
                state->continuous_art_mode = !state->continuous_art_mode;
                state->frame = 0;
                state->burst_active = false;
                if (state->continuous_art_mode) {
                    watch_clear_display();
                    movement_request_tick_frequency(32);
                } else {
                    movement_request_tick_frequency(1);
                    _wyoscan_render_static_full(state, movement_get_local_date_time(), true);
                }
            }
            break;
        case EVENT_ALARM_LONG_PRESS:
            // Wait for release (LONG_UP) so holding to REALLY_LONG_PRESS reaches Tertiary/Playlist cleanly
            break;
        case EVENT_LOW_ENERGY_UPDATE:
            // Auto-revert continuous art scan on LE sleep so it can never strand battery life
            state->continuous_art_mode = false;
            state->burst_active = false;
            if (!watch_sleep_animation_is_running()) {
                watch_start_sleep_animation(500);
            }
            _wyoscan_render_static_full(state, movement_get_local_date_time(), false);
            break;
        case EVENT_BACKGROUND_TASK:
            break;
        default:
            return movement_default_loop_handler(event);
    }

    return true;
}

void wyoscan_face_resign(void *context) {
    wyoscan_state_t *state = (wyoscan_state_t *)context;
    state->burst_active = false;
    state->frame = 0;
    if (watch_sleep_animation_is_running()) watch_stop_sleep_animation();
    movement_request_tick_frequency(1);
}

