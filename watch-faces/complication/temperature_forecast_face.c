/*
 * MIT License
 *
 * Copyright (c) 2026 Diego Perez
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
#include "temperature_forecast_face.h"
#include "watch.h"
#include "watch_utility.h"

#ifdef PHASE_ENGINE_ENABLED
#include "../../lib/phase/forecast_table.h"
#include "../../lib/phase/homebase.h"

static const char DAY_ABBR[7][3] = {"Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"};

// Get weekday index (0=Sunday, 6=Saturday) using Zeller's congruence
static uint8_t get_weekday_idx(watch_date_time_t date_time) {
    date_time.unit.year += 20;
    if (date_time.unit.month <= 2) {
        date_time.unit.month += 12;
        date_time.unit.year--;
    }
    return (date_time.unit.day + 13 * (date_time.unit.month + 1) / 5 + date_time.unit.year + date_time.unit.year / 4 + 525 - 2) % 7;
}
#endif

static void display_forecast(temperature_forecast_state_t *state);

void temperature_forecast_face_setup(uint8_t watch_face_index, void ** context_ptr) {
    (void) watch_face_index;
    if (*context_ptr == NULL) {
        *context_ptr = malloc(sizeof(temperature_forecast_state_t));
        memset(*context_ptr, 0, sizeof(temperature_forecast_state_t));
    }
}

void temperature_forecast_face_activate(void *context) {
    temperature_forecast_state_t *state = (temperature_forecast_state_t *)context;
    display_forecast(state);
}

bool temperature_forecast_face_loop(movement_event_t event, void *context) {
    temperature_forecast_state_t *state = (temperature_forecast_state_t *)context;

    switch (event.event_type) {
        case EVENT_ALARM_BUTTON_UP:
            // Cycle through days: 0 -> 1 -> ... -> 6 -> 0
            state->current_day = (state->current_day + 1) % 7;
            display_forecast(state);
            break;
        case EVENT_ALARM_LONG_PRESS:
            // Toggle between temperature and daylight hours
            state->show_daylight = !state->show_daylight;
            display_forecast(state);
            break;
        case EVENT_ACTIVATE:
        case EVENT_LOW_ENERGY_UPDATE:
            display_forecast(state);
            break;
        case EVENT_TIMEOUT:
            // Don't timeout
            break;
        default:
            return movement_default_loop_handler(event);
    }

    return true;
}

void temperature_forecast_face_resign(void *context) {
    (void) context;
    watch_clear_colon();
}

static void display_forecast(temperature_forecast_state_t *state) {
#ifdef PHASE_ENGINE_ENABLED
    char top_r[4];
    char bot[10];
    const homebase_entry_t *entry = NULL;
    bool has_data = false;

    watch_date_time_t now = movement_get_local_date_time();

    // Try to get forecast data
    entry = forecast_get_entry(state->current_day);

    if (entry != NULL && forecast_table_valid) {
        has_data = true;
        watch_set_indicator(WATCH_INDICATOR_SIGNAL); // Forecast active
    } else {
        uint16_t day_of_year = watch_utility_days_since_new_year(
            now.unit.year + WATCH_RTC_REFERENCE_YEAR,
            now.unit.month,
            now.unit.day
        );
        if (day_of_year < 1) day_of_year = 1;
        day_of_year = (uint16_t)(((day_of_year + state->current_day - 1) % 365) + 1);

        entry = homebase_get_entry(day_of_year);
        if (entry != NULL) {
            has_data = true;
        }
        watch_clear_indicator(WATCH_INDICATOR_SIGNAL);
    }

    if (!has_data) {
        watch_clear_colon();
        watch_display_text(WATCH_POSITION_TOP_LEFT, "FC");
        watch_display_text(WATCH_POSITION_TOP_RIGHT, "  ");
        watch_display_text(WATCH_POSITION_BOTTOM, "no dAt");
        watch_clear_indicator(WATCH_INDICATOR_SIGNAL);
        watch_clear_indicator(WATCH_INDICATOR_LAP);
        return;
    }

    uint8_t current_weekday = get_weekday_idx(now);
    uint8_t forecast_day_of_week = (current_weekday + state->current_day) % 7;

    watch_display_text(WATCH_POSITION_TOP_LEFT, DAY_ABBR[forecast_day_of_week]);
    snprintf(top_r, sizeof(top_r), " %u", (unsigned)(state->current_day % 7));
    watch_display_text(WATCH_POSITION_TOP_RIGHT, top_r);

    if (state->show_daylight) {
        // Integer HH:MM daylight duration (avoids soft-float printf pull-in)
        uint16_t daylight_min = entry->expected_daylight_min;
        if (daylight_min > 1440) {
            daylight_min = 1440;
        }
        uint8_t hours = (uint8_t)(daylight_min / 60);
        uint8_t mins = (uint8_t)(daylight_min % 60);
        watch_set_colon();
        snprintf(bot, sizeof(bot), "%2u%02u d", (unsigned)hours, (unsigned)mins);
        watch_display_text(WATCH_POSITION_BOTTOM, bot);
        watch_set_indicator(WATCH_INDICATOR_LAP);
    } else {
        watch_clear_colon();
        int16_t temp_c10 = entry->avg_temp_c10;
        if (movement_use_imperial_units()) {
            int32_t temp_f = ((int32_t)temp_c10 * 9 + (temp_c10 >= 0 ? 25 : -25)) / 50 + 32;
            if (temp_f < -99) temp_f = -99;
            if (temp_f > 199) temp_f = 199;
            snprintf(bot, sizeof(bot), " %3d#F", (int)temp_f);
        } else {
            int16_t temp_c = (int16_t)((temp_c10 + (temp_c10 >= 0 ? 5 : -5)) / 10);
            if (temp_c < -99) temp_c = -99;
            if (temp_c > 99) temp_c = 99;
            if (temp_c >= 0) {
                snprintf(bot, sizeof(bot), " %2d#C ", (int)temp_c);
            } else {
                snprintf(bot, sizeof(bot), "-%2d#C ", (int)(-temp_c));
            }
        }
        watch_display_text(WATCH_POSITION_BOTTOM, bot);
        watch_clear_indicator(WATCH_INDICATOR_LAP);
    }
#else
    (void) state;
    watch_clear_colon();
    watch_display_text(WATCH_POSITION_TOP_LEFT, "FC");
    watch_display_text(WATCH_POSITION_TOP_RIGHT, "  ");
    watch_display_text(WATCH_POSITION_BOTTOM, "no dAt");
    watch_clear_indicator(WATCH_INDICATOR_SIGNAL);
    watch_clear_indicator(WATCH_INDICATOR_LAP);
#endif
}
