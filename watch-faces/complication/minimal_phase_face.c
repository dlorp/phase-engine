/*
 * MIT License
 *
 * Copyright (c) 2026 Diego Perez
 */

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "minimal_phase_face.h"
#include "watch_utility.h"

#ifdef PHASE_ENGINE_ENABLED
#include "../../lib/phase/phase_engine.h"
#include "sleep_tracker_face.h"
extern volatile movement_state_t movement_state;
#endif

static void _minimal_phase_face_update_display(minimal_phase_state_t *state) {
    char bot[12];

    watch_clear_colon();

#ifdef PHASE_ENGINE_ENABLED
    watch_date_time_t now = movement_get_local_date_time();
    uint8_t hour = now.unit.hour;
    uint16_t now_min = (uint16_t)hour * 60u + now.unit.minute;

    // Read live Phase Engine state from movement_state (fallback to local if not yet ticked)
    const phase_state_t *live_phase = (const phase_state_t *)&movement_state.phase;
    uint16_t phase_score = live_phase->initialized ? live_phase->last_phase_score : 50;

    movement_active_hours_t active_hours = movement_get_active_hours();
    uint16_t active_start_min = (uint16_t)(active_hours.bit.start_quarter_hours) * 15u;
    uint16_t active_end_min = (uint16_t)(active_hours.bit.end_quarter_hours) * 15u;
    uint8_t active_start = (uint8_t)(active_start_min / 60u);
    uint8_t active_end = (uint8_t)(active_end_min / 60u);

    switch (state->mode) {
        case PHASE_MODE_SCORE:
            watch_display_text(WATCH_POSITION_TOP_LEFT, "PH");
            watch_display_text(WATCH_POSITION_TOP_RIGHT, " 1");
            snprintf(bot, sizeof(bot), "  %3u ", (unsigned)(phase_score > 100 ? 100 : phase_score));
            break;

        case PHASE_MODE_TREND: {
            int16_t trend = live_phase->initialized ? phase_get_trend(live_phase, 6) : 0;
            if (trend > 99) trend = 99;
            if (trend < -99) trend = -99;
            char sign = (trend >= 0) ? '+' : '-';
            watch_display_text(WATCH_POSITION_TOP_LEFT, "tr");
            watch_display_text(WATCH_POSITION_TOP_RIGHT, " 2");
            snprintf(bot, sizeof(bot), " %c%02d  ", sign, abs((int)trend));
            break;
        }

        case PHASE_MODE_RECOMMENDATION: {
            uint8_t rec = phase_get_recommendation(phase_score, hour,
                                                   active_hours.bit.enabled,
                                                   active_start, active_end);
            static const char *const rec_str[4] = {"rSt", "Std", "ACt", "PEA"};
            watch_display_text(WATCH_POSITION_TOP_LEFT, "rC");
            watch_display_text(WATCH_POSITION_TOP_RIGHT, " 3");
            snprintf(bot, sizeof(bot), " %s  ", rec_str[rec & 0x03]);
            break;
        }

        case PHASE_MODE_WAKE_ELAPSED: {
            // Wake-Elapsed Time (HH:MM since last detected wake or active_start)
            uint16_t wake_min = active_start_min;
            sleep_tracker_state_t *st = movement_get_sleep_tracker_state();
            if (st != NULL && st->sleep_offset_time != 0 && !st->tracking_active) {
                watch_date_time_t wake_dt = watch_utility_date_time_from_unix_time(
                    st->sleep_offset_time, movement_get_current_timezone_offset());
                wake_min = (uint16_t)wake_dt.unit.hour * 60u + wake_dt.unit.minute;
            }
            uint16_t elapsed = (now_min >= wake_min)
                ? (uint16_t)(now_min - wake_min)
                : (uint16_t)(1440u - wake_min + now_min);
            watch_set_colon();
            watch_display_text(WATCH_POSITION_TOP_LEFT, "uE");
            watch_display_text(WATCH_POSITION_TOP_RIGHT, " 4");
            snprintf(bot, sizeof(bot), "%2u%02u  ", (unsigned)(elapsed / 60u), (unsigned)(elapsed % 60u));
            break;
        }

        case PHASE_MODE_PHASE_REMAIN: {
            // Time remaining until next circadian anchor (active_end during day, active_start at night)
            bool in_active = (active_start_min < active_end_min)
                ? (now_min >= active_start_min && now_min < active_end_min)
                : (now_min >= active_start_min || now_min < active_end_min);
            uint16_t target_min = in_active ? active_end_min : active_start_min;
            uint16_t remain = (target_min >= now_min)
                ? (uint16_t)(target_min - now_min)
                : (uint16_t)(1440u - now_min + target_min);
            watch_set_colon();
            watch_display_text(WATCH_POSITION_TOP_LEFT, in_active ? "dE" : "uA");
            watch_display_text(WATCH_POSITION_TOP_RIGHT, " 5");
            snprintf(bot, sizeof(bot), "%2u%02u  ", (unsigned)(remain / 60u), (unsigned)(remain % 60u));
            break;
        }

        default:
            watch_display_text(WATCH_POSITION_TOP_LEFT, "PH");
            watch_display_text(WATCH_POSITION_TOP_RIGHT, "  ");
            snprintf(bot, sizeof(bot), "  --  ");
            break;
    }
#else
    (void) state;
    watch_display_text(WATCH_POSITION_TOP_LEFT, "PH");
    watch_display_text(WATCH_POSITION_TOP_RIGHT, "  ");
    snprintf(bot, sizeof(bot), "  --  ");
#endif

    watch_display_text(WATCH_POSITION_BOTTOM, bot);
}

void minimal_phase_face_setup(uint8_t watch_face_index, void **context_ptr) {
    (void) watch_face_index;

    if (*context_ptr == NULL) {
        *context_ptr = malloc(sizeof(minimal_phase_state_t));
        minimal_phase_state_t *state = (minimal_phase_state_t *)*context_ptr;
        memset(state, 0, sizeof(minimal_phase_state_t));

#ifdef PHASE_ENGINE_ENABLED
        phase_engine_init(&state->phase);
#endif
        state->mode = PHASE_MODE_SCORE;
        state->last_minute = 0xFF;
    }
}

void minimal_phase_face_activate(void *context) {
    minimal_phase_state_t *state = (minimal_phase_state_t *)context;
    state->last_minute = 0xFF;
}

bool minimal_phase_face_loop(movement_event_t event, void *context) {
    minimal_phase_state_t *state = (minimal_phase_state_t *)context;

    switch (event.event_type) {
        case EVENT_ACTIVATE:
        case EVENT_LOW_ENERGY_UPDATE:
            _minimal_phase_face_update_display(state);
            break;

        case EVENT_TICK: {
            watch_date_time_t now = movement_get_local_date_time();
            if (now.unit.minute != state->last_minute) {
                state->last_minute = now.unit.minute;
                _minimal_phase_face_update_display(state);
            }
            break;
        }

        case EVENT_ALARM_BUTTON_UP:
            state->mode = (state->mode + 1) % PHASE_MODE_LAST;
            _minimal_phase_face_update_display(state);
            break;

        case EVENT_LIGHT_BUTTON_DOWN:
            movement_illuminate_led();
            break;

        case EVENT_TIMEOUT:
            movement_move_to_face(0);
            break;

        default:
            return movement_default_loop_handler(event);
    }

    return true;
}

void minimal_phase_face_resign(void *context) {
    (void) context;
    watch_clear_colon();
}
