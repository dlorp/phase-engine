/*
 * MIT License
 *
 * Copyright (c) 2026 Diego Perez
 */

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "circadian_score_face.h"
#include "circadian_score.h"
#include "movement.h"

#ifdef PHASE_ENGINE_ENABLED
extern volatile movement_state_t movement_state;
#endif

static circadian_data_t global_circadian_data = {0};

static const char *_csface_top_left(uint8_t mode) {
    switch (mode) {
        case CSFACE_MODE_CS: return "Cr";
        case CSFACE_MODE_TI: return "tI";
        case CSFACE_MODE_DU: return "du";
        case CSFACE_MODE_EF: return "EF";
        case CSFACE_MODE_AH: return "AH";
        case CSFACE_MODE_LI: return "LI";
#ifdef PHASE_ENGINE_ENABLED
        case CSFACE_MODE_RI: return "rI";
#endif
        default: return "Cr";
    }
}

static void _circadian_score_face_update_display(circadian_score_face_state_t *state) {
    char top_r[4];
    char bot[8];

    watch_clear_colon();
    watch_display_text(WATCH_POSITION_TOP_LEFT, _csface_top_left(state->mode));

    if (state->historical_night == 0) {
        // Show aggregate 7-day scores (LAP off = 7d summary, top-right " 7")
        watch_clear_indicator(WATCH_INDICATOR_LAP);
        watch_display_text(WATCH_POSITION_TOP_RIGHT, " 7");

        circadian_score_components_t components;
        circadian_score_calculate_components(&global_circadian_data, &components);

        uint8_t val = 0;
        switch (state->mode) {
            case CSFACE_MODE_CS: val = components.overall_score; break;
            case CSFACE_MODE_TI: val = components.timing_score; break;
            case CSFACE_MODE_DU: val = components.duration_score; break;
            case CSFACE_MODE_EF: val = components.efficiency_score; break;
            case CSFACE_MODE_AH: val = components.compliance_score; break;
            case CSFACE_MODE_LI: val = components.light_score; break;
#ifdef PHASE_ENGINE_ENABLED
            case CSFACE_MODE_RI: val = movement_state.sleep_telemetry.restlessness.today; break;
#endif
            default: break;
        }
        snprintf(bot, sizeof(bot), "  %3u ", (unsigned)val);
    } else {
        // Individual night 1-7 (LAP on indicates historical lookback)
        watch_set_indicator(WATCH_INDICATOR_LAP);
        snprintf(top_r, sizeof(top_r), " %u", (unsigned)(state->historical_night & 0x07));
        watch_display_text(WATCH_POSITION_TOP_RIGHT, top_r);

        uint8_t night_idx = (global_circadian_data.write_index + 7 - state->historical_night) % 7;
        const circadian_sleep_night_t *night = &global_circadian_data.nights[night_idx];

        if (!night->valid) {
            snprintf(bot, sizeof(bot), "  --  ");
        } else {
            switch (state->mode) {
                case CSFACE_MODE_CS: {
                    uint8_t score = circadian_score_calculate_sleep_score(night);
                    snprintf(bot, sizeof(bot), "  %3u ", (unsigned)score);
                    break;
                }
                case CSFACE_MODE_DU: {
                    uint8_t hours = (uint8_t)(night->duration_min / 60);
                    uint8_t mins = (uint8_t)(night->duration_min % 60);
                    watch_set_colon();
                    snprintf(bot, sizeof(bot), "%2u%02u  ", (unsigned)hours, (unsigned)mins);
                    break;
                }
                case CSFACE_MODE_EF:
                    snprintf(bot, sizeof(bot), "  %3u ", (unsigned)night->efficiency);
                    break;
                case CSFACE_MODE_AH:
                case CSFACE_MODE_TI:
                    snprintf(bot, sizeof(bot), "  --  ");
                    break;
                case CSFACE_MODE_LI:
                    snprintf(bot, sizeof(bot), "  %3u ", (unsigned)night->light_quality);
                    break;
#ifdef PHASE_ENGINE_ENABLED
                case CSFACE_MODE_RI: {
                    uint8_t hist_idx = state->historical_night - 1;
                    if (hist_idx < 7) {
                        uint8_t ri = movement_state.sleep_telemetry.restlessness.history[hist_idx];
                        snprintf(bot, sizeof(bot), "  %3u ", (unsigned)ri);
                    } else {
                        snprintf(bot, sizeof(bot), "  --  ");
                    }
                    break;
                }
#endif
                default:
                    snprintf(bot, sizeof(bot), "  --  ");
                    break;
            }
        }
    }

    watch_display_text(WATCH_POSITION_BOTTOM, bot);
}

void circadian_score_face_setup(uint8_t watch_face_index, void **context_ptr) {
    (void) watch_face_index;
    if (*context_ptr == NULL) {
        *context_ptr = malloc(sizeof(circadian_score_face_state_t));
        memset(*context_ptr, 0, sizeof(circadian_score_face_state_t));
    }
}

void circadian_score_face_activate(void *context) {
    circadian_score_face_state_t *state = (circadian_score_face_state_t *)context;
    state->mode = CSFACE_MODE_CS;
    state->historical_night = 0;
    // Always reload latest saved nights from flash on face entry
    circadian_data_load_from_flash(&global_circadian_data);
}

bool circadian_score_face_loop(movement_event_t event, void *context) {
    circadian_score_face_state_t *state = (circadian_score_face_state_t *)context;

    switch (event.event_type) {
        case EVENT_ACTIVATE:
            _circadian_score_face_update_display(state);
            break;
        case EVENT_TICK:
            // Static readout until user presses a button (saves CPU & LCD bus writes)
            break;
        case EVENT_ALARM_BUTTON_UP:
            // Cycle through score components
            state->mode = (state->mode + 1) % CSFACE_MODE_COUNT;
            _circadian_score_face_update_display(state);
            break;
        case EVENT_ALARM_LONG_PRESS:
            // Cycle historical lookback (0 = 7d aggregate, 1-7 = individual nights)
            state->historical_night = (state->historical_night + 1) % 8;
            _circadian_score_face_update_display(state);
            break;
        case EVENT_TIMEOUT:
            movement_move_to_face(0);
            break;
        default:
            return movement_default_loop_handler(event);
    }

    return true;
}

void circadian_score_face_resign(void *context) {
    (void) context;
    watch_clear_indicator(WATCH_INDICATOR_LAP);
    watch_clear_colon();
}
