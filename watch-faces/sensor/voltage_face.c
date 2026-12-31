/*
 * MIT License
 *
 * Copyright (c) 2022 Joey Castillo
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
#include "voltage_face.h"
#include "watch.h"
#include "delay.h"

typedef struct {
    bool show_impedance;
    uint16_t last_ocv_mv;
    uint16_t last_ccv_mv;
    uint16_t last_rint_ohm;
} voltage_face_state_t;

extern volatile movement_state_t movement_state;

// Measure CR2016 open-circuit vs loaded closed-circuit voltage (~10 mA 2ms LED pulse)
static void _voltage_sample_loaded(voltage_face_state_t *state) {
    // Disarm any active backlight / TC0 smooth fade before measuring OCV
    movement_force_led_on(0, 0, 0);
    watch_set_led_off();
    delay_ms(2);
    uint16_t ocv = watch_get_vcc_voltage();

    movement_force_led_on(255, 0, 0);
    delay_ms(2);
    uint16_t ccv = watch_get_vcc_voltage();

    movement_force_led_on(0, 0, 0);
    watch_set_led_off();
    movement_state.light_on = false;

    uint16_t dv = (ocv > ccv) ? (uint16_t)(ocv - ccv) : 0;
    // Assume ~10 mA pulse load: R_int (Ohms) ~= dV (mV) / 10
    uint16_t r_int = dv / 10;
    if (r_int > 999) r_int = 999;

    state->last_ocv_mv = ocv;
    state->last_ccv_mv = ccv;
    state->last_rint_ohm = r_int;
}

static void _voltage_face_update_display(voltage_face_state_t *state) {
    if (state && state->show_impedance) {
        char buf[12];
        watch_display_text_with_fallback(WATCH_POSITION_TOP_LEFT, "IMP", "Ir");
        // Show loaded voltage in tenths (e.g. 29 = 2.9V) on top-right
        uint8_t ccv_d10 = (uint8_t)(state->last_ccv_mv / 100);
        if (ccv_d10 > 39) ccv_d10 = 39;
        snprintf(buf, sizeof(buf), "%2u", (unsigned)ccv_d10);
        watch_display_text(WATCH_POSITION_TOP_RIGHT, buf);
        // Classic-safe 6-char bottom: "  042r" (Ohms; r at pos 9 avoids pos 4/6 ties)
        uint16_t r_disp = (state->last_rint_ohm > 999) ? 999 : state->last_rint_ohm;
        snprintf(buf, sizeof(buf), "  %3ur", (unsigned)r_disp);
        watch_display_text(WATCH_POSITION_BOTTOM, buf);
        if (state->last_ccv_mv < 2450 || state->last_rint_ohm > 180) {
            watch_set_indicator(WATCH_INDICATOR_LAP);
        } else {
            watch_clear_indicator(WATCH_INDICATOR_LAP);
        }
        return;
    }

    float voltage = (float)watch_get_vcc_voltage() / 1000.0f;
    watch_display_text_with_fallback(WATCH_POSITION_TOP_LEFT, "BAT", "BA");
    watch_display_text(WATCH_POSITION_TOP_RIGHT, "  ");
    watch_display_float_with_best_effort(voltage, " V");
    watch_clear_indicator(WATCH_INDICATOR_LAP);
}

void voltage_face_setup(uint8_t watch_face_index, void ** context_ptr) {
    (void) watch_face_index;
    if (*context_ptr == NULL) {
        *context_ptr = malloc(sizeof(voltage_face_state_t));
        if (*context_ptr) {
            memset(*context_ptr, 0, sizeof(voltage_face_state_t));
        }
    }
}

void voltage_face_activate(void *context) {
    voltage_face_state_t *state = (voltage_face_state_t *)context;
    if (state) {
        state->show_impedance = false;
    }
}

bool voltage_face_loop(movement_event_t event, void *context) {
    voltage_face_state_t *state = (voltage_face_state_t *)context;
    watch_date_time_t date_time = movement_get_local_date_time();
    switch (event.event_type) {
        case EVENT_ACTIVATE:
            if (watch_sleep_animation_is_running()) watch_stop_sleep_animation();
            _voltage_face_update_display(state);
            break;
        case EVENT_TICK:
            if (!state || !state->show_impedance) {
                if (date_time.unit.second % 5 == 4) {
                    watch_set_indicator(WATCH_INDICATOR_SIGNAL);
                } else if (date_time.unit.second % 5 == 0) {
                    _voltage_face_update_display(state);
                    watch_clear_indicator(WATCH_INDICATOR_SIGNAL);
                }
            }
            break;
        case EVENT_ALARM_BUTTON_UP:
            if (state) {
                state->show_impedance = !state->show_impedance;
                if (state->show_impedance) {
                    _voltage_sample_loaded(state);
                }
                _voltage_face_update_display(state);
            }
            break;
        case EVENT_LOW_ENERGY_UPDATE:
            if (!watch_sleep_animation_is_running()) {
                watch_display_text_with_fallback(WATCH_POSITION_SECONDS, " V", "  ");
                watch_start_sleep_animation(1000);
            }
            if (date_time.unit.minute == 0) {
                watch_clear_indicator(WATCH_INDICATOR_SIGNAL);
                if (state) state->show_impedance = false;
                _voltage_face_update_display(state);
                watch_display_text_with_fallback(WATCH_POSITION_SECONDS, " V", "  ");
            }
            break;
        case EVENT_TIMEOUT:
            movement_move_to_face(0);
            break;
        default:
            movement_default_loop_handler(event);
            break;
    }

    return true;
}

void voltage_face_resign(void *context) {
    (void) context;
}
