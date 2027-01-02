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

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "steps_face.h"

typedef enum {
    SF_PAGE_BOUT_MIN = 0, // "bt": Walking/Active Bout Minutes today
    SF_PAGE_STEPS = 1,    // "St": Bounded Step Estimate today
    SF_PAGE_CADENCE = 2,  // "CA": Live cadence (steps/min)
    SF_PAGE_LOG = 3,      // "LO": 7-day history (days 1..7 ago)
    SF_PAGE_COUNT = 4
} steps_page_t;

static void _steps_face_render(const steps_face_state_t *st) {
    char top_r[4];
    char bot[12];

    const motion_gait_state_t *gait = movement_get_motion_gait();
    const motion_gait_hist_t *hist = movement_get_motion_gait_hist();

    watch_clear_colon();
    if (gait && gait->in_walking_bout) {
        watch_set_indicator(WATCH_INDICATOR_SIGNAL);
    } else {
        watch_clear_indicator(WATCH_INDICATOR_SIGNAL);
    }

    if (st->page == SF_PAGE_LOG) {
        watch_set_indicator(WATCH_INDICATOR_LAP);
    } else {
        watch_clear_indicator(WATCH_INDICATOR_LAP);
    }

#if !__EMSCRIPTEN__
    if (!movement_has_lis2dw()) {
        watch_clear_indicator(WATCH_INDICATOR_LAP);
        watch_display_text(WATCH_POSITION_TOP_LEFT, "St");
        watch_display_text(WATCH_POSITION_TOP_RIGHT, "  ");
        watch_display_text(WATCH_POSITION_BOTTOM, " no S ");
        return;
    }
#endif

    switch (st->page) {
        case SF_PAGE_BOUT_MIN: {
            uint16_t bmin = motion_gait_get_bout_minutes(gait);
            watch_display_text(WATCH_POSITION_TOP_LEFT, "bt");
            watch_display_text(WATCH_POSITION_TOP_RIGHT, "  ");
            snprintf(bot, sizeof(bot), " %4u ", (unsigned)(bmin > 9999u ? 9999u : bmin));
            watch_display_text(WATCH_POSITION_BOTTOM, bot);
            break;
        }

        case SF_PAGE_STEPS: {
            uint32_t steps = motion_gait_get_steps(gait);
            if (steps > 999999UL) steps = 999999UL;
            watch_display_text(WATCH_POSITION_TOP_LEFT, "St");
            watch_display_text(WATCH_POSITION_TOP_RIGHT, "  ");
            snprintf(bot, sizeof(bot), "%6lu", (unsigned long)steps);
            watch_display_text(WATCH_POSITION_BOTTOM, bot);
            break;
        }

        case SF_PAGE_CADENCE: {
            uint8_t cad = motion_gait_get_cadence(gait);
            watch_display_text(WATCH_POSITION_TOP_LEFT, "CA");
            watch_display_text(WATCH_POSITION_TOP_RIGHT, "  ");
            if (cad == 0u) {
                watch_display_text(WATCH_POSITION_BOTTOM, "  --  ");
            } else {
                snprintf(bot, sizeof(bot), "  %3u ", (unsigned)cad);
                watch_display_text(WATCH_POSITION_BOTTOM, bot);
            }
            break;
        }

        case SF_PAGE_LOG: {
            uint8_t d = (st->hist_day >= 1u && st->hist_day <= 7u) ? st->hist_day : 1u;
            watch_display_text(WATCH_POSITION_TOP_LEFT, st->hist_steps ? "St" : "bt");
            snprintf(top_r, sizeof(top_r), " %u", (unsigned)d);
            watch_display_text(WATCH_POSITION_TOP_RIGHT, top_r);

            if (!hist || d > hist->valid_days) {
                watch_display_text(WATCH_POSITION_BOTTOM, " ---- ");
            } else {
                uint8_t slot = (uint8_t)((hist->write_idx + MOTION_GAIT_HIST_DAYS - d) % MOTION_GAIT_HIST_DAYS);
                if (st->hist_steps) {
                    snprintf(bot, sizeof(bot), "%6u", (unsigned)hist->daily_steps[slot]);
                } else {
                    snprintf(bot, sizeof(bot), " %4u ", (unsigned)hist->daily_bout_min[slot]);
                }
                watch_display_text(WATCH_POSITION_BOTTOM, bot);
            }
            break;
        }

        default:
            break;
    }
}

void steps_face_setup(uint8_t watch_face_index, void **context_ptr) {
    (void)watch_face_index;
    if (*context_ptr == NULL) {
        *context_ptr = malloc(sizeof(steps_face_state_t));
        memset(*context_ptr, 0, sizeof(steps_face_state_t));
    }
}

void steps_face_activate(void *context) {
    steps_face_state_t *st = (steps_face_state_t *)context;
    st->hist_day = 1u;
}

bool steps_face_loop(movement_event_t event, void *context) {
    steps_face_state_t *st = (steps_face_state_t *)context;

    switch (event.event_type) {
        case EVENT_ACTIVATE:
        case EVENT_TICK:
        case EVENT_LOW_ENERGY_UPDATE:
            _steps_face_render(st);
            break;

        case EVENT_ALARM_BUTTON_UP:
            if (st->page == SF_PAGE_LOG) {
                if (!st->hist_steps) {
                    st->hist_steps = true;
                } else {
                    st->hist_steps = false;
                    st->page = SF_PAGE_BOUT_MIN;
                }
            } else {
                st->page = (uint8_t)((st->page + 1u) % SF_PAGE_COUNT);
            }
            _steps_face_render(st);
            break;

        case EVENT_ALARM_LONG_PRESS:
            if (st->page == SF_PAGE_LOG) {
                st->hist_day = (uint8_t)((st->hist_day % MOTION_GAIT_HIST_DAYS) + 1u);
            } else {
                st->page = SF_PAGE_LOG;
                st->hist_day = 1u;
                st->hist_steps = false;
            }
            _steps_face_render(st);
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

void steps_face_resign(void *context) {
    (void)context;
    watch_clear_indicator(WATCH_INDICATOR_SIGNAL);
    watch_clear_indicator(WATCH_INDICATOR_LAP);
}
