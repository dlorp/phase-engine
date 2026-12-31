/*
 * MIT License
 *
 * Copyright (c) 2024 Joey Castillo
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
#include "light_sensor_face.h"
#include "tc.h"
#include "eic.h"
#include "usb.h"
#include "adc.h"

#ifdef HAS_IR_SENSOR

typedef struct {
    bool show_raw;
} light_sensor_state_t;

// Eco-Drive style 0-6 logarithmic photopic Light-Level Indicator (LLI)
// Uses ALS-PT19 raw 16-bit ADC counts (photopic proxy, not melanopic EDI).
static uint8_t _light_level_grade(uint16_t raw) {
    uint16_t lux = raw / 6;
    if (lux < 5)    return 0;  // L0: dark (<5 lux)
    if (lux < 50)   return 1;  // L1: dim indoor
    if (lux < 250)  return 2;  // L2: office indoor
    if (lux < 1000) return 3;  // L3: bright window
    if (lux < 3500) return 4;  // L4: overcast outdoor
    if (lux < 8000) return 5;  // L5: bright outdoor
    return 6;                  // L6: direct sun
}

void light_sensor_face_setup(uint8_t watch_face_index, void ** context_ptr) {
    (void) watch_face_index;
    if (*context_ptr == NULL) {
        *context_ptr = malloc(sizeof(light_sensor_state_t));
        if (*context_ptr) {
            memset(*context_ptr, 0, sizeof(light_sensor_state_t));
        }
    }
}

static uint16_t _light_sensor_sample_once(void) {
    HAL_GPIO_IR_ENABLE_out();
    HAL_GPIO_IR_ENABLE_clr();
    HAL_GPIO_IRSENSE_pmuxen(HAL_GPIO_PMUX_ADC);
    adc_init();
    adc_enable();
    uint16_t val = adc_get_analog_value(HAL_GPIO_IRSENSE_pin());
    adc_disable();
    HAL_GPIO_IRSENSE_pmuxdis();
    HAL_GPIO_IRSENSE_off();
    HAL_GPIO_IR_ENABLE_off();
    return val;
}

void light_sensor_face_activate(void *context) {
    (void) context;
    // Duty-cycle ADC + ALS-PT19 bias inside EVENT_TICK @ 2 Hz (~75x lower draw than continuous bias)
    movement_request_tick_frequency(2);
}

bool light_sensor_face_loop(movement_event_t event, void *context) {
    light_sensor_state_t *state = (light_sensor_state_t *)context;

    switch (event.event_type) {
        case EVENT_NONE:
        case EVENT_ACTIVATE:
        case EVENT_TICK:
        {
            char buf[8];
            char top_r[3];
            uint16_t light_level = _light_sensor_sample_once();
            if (state && state->show_raw) {
                snprintf(buf, sizeof(buf), "%-6u", (unsigned)light_level);
                watch_display_text_with_fallback(WATCH_POSITION_TOP_LEFT, "RAW", "rA");
                watch_display_text(WATCH_POSITION_TOP_RIGHT, "  ");
                watch_display_text(WATCH_POSITION_BOTTOM, buf);
            } else {
                uint8_t grade = _light_level_grade(light_level);
                static const char *bars[7] = {
                    "      ",
                    "-     ",
                    "--    ",
                    "---   ",
                    "----  ",
                    "----- ",
                    "------"
                };
                snprintf(top_r, sizeof(top_r), " %u", (unsigned)grade);
                watch_display_text_with_fallback(WATCH_POSITION_TOP_LEFT, "LLI", "LL");
                watch_display_text(WATCH_POSITION_TOP_RIGHT, top_r);
                watch_display_text(WATCH_POSITION_BOTTOM, bars[grade]);
            }
        }
            break;
        case EVENT_ALARM_BUTTON_UP:
            if (state) {
                state->show_raw = !state->show_raw;
            }
            break;
        case EVENT_LIGHT_BUTTON_DOWN:
        case EVENT_LIGHT_BUTTON_UP:
            // suppress LED, as it would interfere with light sensing
            break;
        case EVENT_TIMEOUT:
            movement_move_to_face(0);
            break;
        default:
            return movement_default_loop_handler(event);
    }

    return true;
}

void light_sensor_face_resign(void *context) {
    (void) context;
    if (adc_is_enabled()) {
        adc_disable();
    }
    HAL_GPIO_IRSENSE_pmuxdis();
    HAL_GPIO_IRSENSE_off();
    HAL_GPIO_IR_ENABLE_off();
    movement_request_tick_frequency(1);
}

#endif // HAS_IR_SENSOR
