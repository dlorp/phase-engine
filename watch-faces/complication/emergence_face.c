/*
 * MIT License
 *
 * Copyright (c) 2026 Diego Perez
 */

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "emergence_face.h"
#include "watch_utility.h"

#ifdef PHASE_ENGINE_ENABLED
#include "../../lib/metrics/metrics.h"
#include "../../lib/phase/zone_words.h"

extern void metrics_get(const metrics_engine_t *engine, metrics_snapshot_t *out);
extern volatile movement_state_t movement_state;

static void _emergence_face_update_display(emergence_face_state_t *state) {
    char buf[8];
    char top_r[4];
    metrics_snapshot_t metrics = {0};
    metrics_get(NULL, &metrics);

    switch (state->display_mode) {
        case 0:
            watch_display_text(WATCH_POSITION_TOP_LEFT, "Er");
            watch_display_text(WATCH_POSITION_TOP_RIGHT, " 1");
            snprintf(buf, sizeof(buf), "%-6.6s", state->selected_words[0]);
            watch_display_text(WATCH_POSITION_BOTTOM, buf);
            break;
        case 1:
            watch_display_text(WATCH_POSITION_TOP_LEFT, "Er");
            watch_display_text(WATCH_POSITION_TOP_RIGHT, " 2");
            snprintf(buf, sizeof(buf), "%-6.6s", state->selected_words[1]);
            watch_display_text(WATCH_POSITION_BOTTOM, buf);
            break;
        case 2: {
            word_level_t level = zone_words_get_level(metrics.em);
            watch_display_text(WATCH_POSITION_TOP_LEFT, "Er");
            snprintf(top_r, sizeof(top_r), " %u", (unsigned)((uint8_t)level & 0x03));
            watch_display_text(WATCH_POSITION_TOP_RIGHT, top_r);
            snprintf(buf, sizeof(buf), "En %3u", (unsigned)metrics.em);
            watch_display_text(WATCH_POSITION_BOTTOM, buf);
            break;
        }
        default:
            state->display_mode = 0;
            watch_display_text(WATCH_POSITION_TOP_LEFT, "Er");
            watch_display_text(WATCH_POSITION_TOP_RIGHT, " 1");
            snprintf(buf, sizeof(buf), "%-6.6s", state->selected_words[0]);
            watch_display_text(WATCH_POSITION_BOTTOM, buf);
            break;
    }
}

void emergence_face_setup(uint8_t watch_face_index, void **context_ptr) {
    (void) watch_face_index;
    if (*context_ptr == NULL) {
        *context_ptr = malloc(sizeof(emergence_face_state_t));
        memset(*context_ptr, 0, sizeof(emergence_face_state_t));
    }
}

void emergence_face_activate(void *context) {
    emergence_face_state_t *state = (emergence_face_state_t *)context;
    state->display_mode = 0;

    watch_date_time_t date_time = movement_get_local_date_time();
    uint16_t day_of_year = watch_utility_days_since_new_year(
        date_time.unit.year + WATCH_RTC_REFERENCE_YEAR,
        date_time.unit.month,
        date_time.unit.day
    );

    if (movement_state.phase.zone_last_check_day != day_of_year) {
        uint16_t prev_day = movement_state.phase.zone_last_check_day;
        movement_state.phase.zone_last_check_day = day_of_year;
        if (day_of_year == prev_day + 1 || prev_day == 0) {
            movement_state.phase.zone_check_streak++;
        } else {
            movement_state.phase.zone_check_streak = 1;
        }
    }

    metrics_snapshot_t metrics = {0};
    metrics_get(NULL, &metrics);
    word_level_t level = zone_words_get_level(metrics.em);
    uint32_t seed = (date_time.reg << 16) | (date_time.unit.hour << 8) | date_time.unit.minute;
    zone_words_select(ZONE_EM, level, seed, state->selected_words[0], state->selected_words[1]);
}

bool emergence_face_loop(movement_event_t event, void *context) {
    emergence_face_state_t *state = (emergence_face_state_t *)context;

    switch (event.event_type) {
        case EVENT_ACTIVATE:
            _emergence_face_update_display(state);
            break;
        case EVENT_TICK:
            break;
        case EVENT_ALARM_BUTTON_UP:
            state->display_mode = (state->display_mode + 1) % 3;
            _emergence_face_update_display(state);
            break;
        case EVENT_MODE_LONG_PRESS:
            movement_state.playlist_mode_active = false;
            movement_move_to_face(0);
            break;
        case EVENT_TIMEOUT:
        case EVENT_LOW_ENERGY_UPDATE:
            movement_state.playlist_mode_active = false;
            movement_move_to_face(0);
            break;
        default:
            return movement_default_loop_handler(event);
    }

    return true;
}

void emergence_face_resign(void *context) {
    (void) context;
}

#endif // PHASE_ENGINE_ENABLED
