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
#include "routine_face.h"
#include "watch_utility.h"
#include "watch_common_display.h"

#ifdef PHASE_ENGINE_ENABLED
#include "sleep_tracker_face.h"
extern volatile movement_state_t movement_state;

typedef enum {
    RF_PAGE_RIBBON = 0,       // "PH": 12-Rail 24h Phase Horizon Ribbon
    RF_PAGE_ANCHOR_LOCK = 1,  // "AL": Anchor Lock hits today
    RF_PAGE_NEXT_PILLAR = 2,  // "ER/SO/AC/dE/SL": Countdown to next Horarium pillar
    RF_PAGE_WAKE_ELAPSED = 3, // "uE": Time elapsed since wake
    RF_PAGE_DRIFT = 4,        // "dR": Winsorized CUSUM drift (hold ALARM = rE-bL)
    RF_PAGE_BASELINE_ER = 5,  // "bL" " 1": 14-day Wake median
    RF_PAGE_BASELINE_SL = 6,  // "bL" " 2": 14-day Curfew median
    RF_PAGE_JETLAG = 7,       // "JL": Social Jetlag (MSF - MSW)
    RF_PAGE_NPCRA_IS = 8,     // "St": Interdaily Stability IS (0-99)
    RF_PAGE_NPCRA_RA = 9,     // "rA": Relative Amplitude RA (0-99)
    RF_PAGE_SRI = 10,         // "SR": Phillips Sleep Regularity Index (0-100)
    RF_PAGE_COUNT = 11
} routine_page_t;

typedef enum {
    SC_FIELD_MODE = 0, // 5A vs 3A
    SC_FIELD_ER = 1,   // Wake
    SC_FIELD_SO = 2,   // Morning Light/Move (skipped in 3A)
    SC_FIELD_AC = 3,   // Midday Peak M10 (skipped in 3A)
    SC_FIELD_DE = 4,   // Evening Cut-Off
    SC_FIELD_SL = 5,   // Sleep Curfew
    SC_FIELD_FR = 6,   // Free-day shift & mask
    SC_FIELD_CU = 7,   // Horarium cues & optional Wadokei solar flag
    SC_FIELD_COUNT = 8
} routine_sc_field_t;

// Classic-LCD Pos 0/1 verified HDLS pillar tags
static const char *const _pillar_tags[ROUTINE_NUM_ANCHORS] = {
    "ER", "SO", "AC", "dE", "SL"
};

static uint8_t _local_weekday_mon0(watch_date_time_t dt) {
    // watch_utility_get_iso8601_weekday_number returns 1=Mon..7=Sun
    uint8_t wd = watch_utility_get_iso8601_weekday_number(
        dt.unit.year + WATCH_RTC_REFERENCE_YEAR, dt.unit.month, dt.unit.day);
    return (wd >= 1u && wd <= 7u) ? (uint8_t)(wd - 1u) : 0u;
}

static void _draw_12_rail_ribbon(const routine_ribbon_t *r, bool blink_on) {
    // Bit positions in watch_display_raw_segments: A=0, B=1, C=2, D=3, E=4, F=5, G=6.
    // All 24 vertical segments (F/E left rail, B/C right rail) and all 6 middle G bars
    // across positions 4..9 are 100% electrically independent on Classic F-91W LCD!
    // Never set A or D so tied 4A/4D and 6A/6D stay completely clear.
    for (uint8_t d = 0; d < 6u; d++) {
        uint8_t rail_l = (uint8_t)(d * 2u);
        uint8_t rail_r = (uint8_t)(d * 2u + 1u);
        uint8_t mask = 0u;

        bool lp = (r->planned_mask & (uint16_t)(1u << rail_l)) != 0u;
        bool la = (r->actual_mask & (uint16_t)(1u << rail_l)) != 0u;
        bool rp = (r->planned_mask & (uint16_t)(1u << rail_r)) != 0u;
        bool ra = (r->actual_mask & (uint16_t)(1u << rail_r)) != 0u;

        // Current rail blinks gently at 1 Hz to mark "you are here"
        if (rail_l == r->current_rail && !blink_on) { lp = false; la = false; }
        if (rail_r == r->current_rail && !blink_on) { rp = false; ra = false; }

        if (lp) mask |= (1u << 5); // F (upper left)
        if (la) mask |= (1u << 4); // E (lower left)
        if (rp) mask |= (1u << 1); // B (upper right)
        if (ra) mask |= (1u << 2); // C (lower right)

        // Middle horizontal G cursor on the 4-hour digit containing current_rail
        if (rail_l == r->current_rail || rail_r == r->current_rail) {
            mask |= (1u << 6); // G
        }

        watch_display_raw_segments((uint8_t)(4u + d), mask);
    }
}

static void _render_edit_screen(const routine_face_state_t *st) {
    char bot[12];
    watch_clear_colon();
    watch_clear_indicator(WATCH_INDICATOR_SIGNAL);
    watch_clear_indicator(WATCH_INDICATOR_LAP);

    const routine_schedule_t *sc = &st->edit_sched;
    if (sc->flags & ROUTINE_FLAG_CUES_ENABLED) {
        watch_set_indicator(WATCH_INDICATOR_BELL);
    } else {
        watch_clear_indicator(WATCH_INDICATOR_BELL);
    }

    switch (st->edit_field) {
        case SC_FIELD_MODE:
            watch_display_text(WATCH_POSITION_TOP_LEFT, "SC");
            watch_display_text(WATCH_POSITION_TOP_RIGHT, " 1");
            snprintf(bot, sizeof(bot), "%s    ", (sc->flags & ROUTINE_FLAG_AUTO_3) ? "3A" : "5A");
            watch_display_text(WATCH_POSITION_BOTTOM, bot);
            break;

        case SC_FIELD_ER:
        case SC_FIELD_SO:
        case SC_FIELD_AC:
        case SC_FIELD_DE:
        case SC_FIELD_SL: {
            uint8_t a = (uint8_t)(st->edit_field - SC_FIELD_ER);
            uint16_t mins = (uint16_t)sc->wk_qh[a] * 15u;
            watch_display_text(WATCH_POSITION_TOP_LEFT, _pillar_tags[a]);
            watch_display_text(WATCH_POSITION_TOP_RIGHT, "  ");
            watch_set_colon();
            snprintf(bot, sizeof(bot), "%2u%02u  ", (unsigned)(mins / 60u), (unsigned)(mins % 60u));
            watch_display_text(WATCH_POSITION_BOTTOM, bot);
            break;
        }

        case SC_FIELD_FR: {
            static const char *const pnames[3] = { "OF", "SS", "FS" };
            uint8_t p = (sc->free_day_preset <= 2u) ? sc->free_day_preset : 0u;
            uint16_t shift_m = (uint16_t)sc->we_shift_qh * 15u;
            watch_display_text(WATCH_POSITION_TOP_LEFT, "FR");
            watch_display_text(WATCH_POSITION_TOP_RIGHT, "  ");
            snprintf(bot, sizeof(bot), "%s %3u", pnames[p], (unsigned)shift_m);
            watch_display_text(WATCH_POSITION_BOTTOM, bot);
            break;
        }

        case SC_FIELD_CU: {
            bool cues = (sc->flags & ROUTINE_FLAG_CUES_ENABLED) != 0u;
            bool solar = (sc->flags & ROUTINE_FLAG_SOLAR_ELASTIC) != 0u;
            watch_display_text(WATCH_POSITION_TOP_LEFT, "CU");
            watch_display_text(WATCH_POSITION_TOP_RIGHT, "  ");
            snprintf(bot, sizeof(bot), "%s %s", cues ? "ON " : "OFF", solar ? "So" : "  ");
            watch_display_text(WATCH_POSITION_BOTTOM, bot);
            break;
        }

        default:
            break;
    }
}

static void _render_view_screen(routine_face_state_t *st) {
    char top_r[4];
    char bot[12];

    const routine_schedule_t *sched = movement_get_routine_schedule();
    const routine_live_t *live = movement_get_routine_live();
    watch_date_time_t now = movement_get_local_date_time();
    uint16_t now_min = (uint16_t)now.unit.hour * 60u + (uint16_t)now.unit.minute;
    bool is_free = routine_is_free_day(sched, _local_weekday_mon0(now));

    watch_clear_colon();

    // Indicators: SIGNAL = baseline lock status, BELL = cues/drift, LAP = Free-day active
    if (live->phase == ROUTINE_PHASE_LOCKED) {
        watch_set_indicator(WATCH_INDICATOR_SIGNAL);
    } else if (live->phase == ROUTINE_PHASE_CALIBRATING && st->blink_phase) {
        watch_set_indicator(WATCH_INDICATOR_SIGNAL);
    } else {
        watch_clear_indicator(WATCH_INDICATOR_SIGNAL);
    }

    if (is_free) watch_set_indicator(WATCH_INDICATOR_LAP);
    else watch_clear_indicator(WATCH_INDICATOR_LAP);

    bool drift_alarm = false;
    int16_t drift_min = routine_get_primary_drift_min(live, &drift_alarm);
    if (drift_alarm) {
        if (st->blink_phase) watch_set_indicator(WATCH_INDICATOR_BELL);
        else watch_clear_indicator(WATCH_INDICATOR_BELL);
    } else if (sched->flags & ROUTINE_FLAG_CUES_ENABLED) {
        watch_set_indicator(WATCH_INDICATOR_BELL);
    } else {
        watch_clear_indicator(WATCH_INDICATOR_BELL);
    }

    if (st->adopt_flash_ticks > 0u) {
        watch_display_text(WATCH_POSITION_TOP_LEFT, "bL");
        watch_display_text(WATCH_POSITION_TOP_RIGHT, "  ");
        watch_display_text(WATCH_POSITION_BOTTOM, "rE-bL ");
        return;
    }

    switch (st->page) {
        case RF_PAGE_RIBBON: {
            watch_display_text(WATCH_POSITION_TOP_LEFT, "PH");
            uint8_t tr_val = (live->valid_days > 39u) ? 39u : live->valid_days;
            if (tr_val == 0u) {
                snprintf(top_r, sizeof(top_r), "%2u", (unsigned)now.unit.hour);
            } else {
                snprintf(top_r, sizeof(top_r), "%2u", (unsigned)tr_val);
            }
            watch_display_text(WATCH_POSITION_TOP_RIGHT, top_r);

            routine_ribbon_t ribbon;
            routine_compute_ribbon(live, sched, now.unit.hour, is_free, &ribbon);
            _draw_12_rail_ribbon(&ribbon, st->blink_phase);
            return;
        }

        case RF_PAGE_ANCHOR_LOCK: {
            uint8_t total_a = (sched->flags & ROUTINE_FLAG_AUTO_3) ? 3u : 5u;
            uint8_t hits = live->anchor_hits_today;
            if (hits > total_a) hits = total_a;
            watch_display_text(WATCH_POSITION_TOP_LEFT, "AL");
            snprintf(top_r, sizeof(top_r), " %u", (unsigned)total_a);
            watch_display_text(WATCH_POSITION_TOP_RIGHT, top_r);
            snprintf(bot, sizeof(bot), " %u- %u ", (unsigned)hits, (unsigned)total_a);
            watch_display_text(WATCH_POSITION_BOTTOM, bot);
            break;
        }

        case RF_PAGE_NEXT_PILLAR: {
            uint16_t rem = 0u;
            uint8_t next_a = routine_next_anchor(sched, now_min, is_free, &rem);
            watch_display_text(WATCH_POSITION_TOP_LEFT, _pillar_tags[next_a]);
            watch_display_text(WATCH_POSITION_TOP_RIGHT,
                               (sched->flags & ROUTINE_FLAG_AUTO_3) ? " 3" : " 5");
            watch_set_colon();
            snprintf(bot, sizeof(bot), "%2u%02u  ", (unsigned)(rem / 60u), (unsigned)(rem % 60u));
            watch_display_text(WATCH_POSITION_BOTTOM, bot);
            break;
        }

        case RF_PAGE_WAKE_ELAPSED: {
            uint16_t wake_min = (uint16_t)routine_schedule_effective_qh(sched, ROUTINE_ANCHOR_ER, is_free) * 15u;
            if (live->obs_min[ROUTINE_ANCHOR_ER] != ROUTINE_OBS_UNSET) {
                wake_min = live->obs_min[ROUTINE_ANCHOR_ER];
            } else {
                sleep_tracker_state_t *sst = movement_get_sleep_tracker_state();
                if (sst != NULL && sst->sleep_offset_time != 0 && !sst->tracking_active) {
                    watch_date_time_t wdt = watch_utility_date_time_from_unix_time(
                        sst->sleep_offset_time, movement_get_current_timezone_offset());
                    wake_min = (uint16_t)wdt.unit.hour * 60u + (uint16_t)wdt.unit.minute;
                }
            }
            uint16_t elapsed = (now_min >= wake_min)
                ? (uint16_t)(now_min - wake_min)
                : (uint16_t)(1440u - wake_min + now_min);
            watch_display_text(WATCH_POSITION_TOP_LEFT, "uE");
            watch_display_text(WATCH_POSITION_TOP_RIGHT, "  ");
            watch_set_colon();
            snprintf(bot, sizeof(bot), "%2u%02u  ", (unsigned)(elapsed / 60u), (unsigned)(elapsed % 60u));
            watch_display_text(WATCH_POSITION_BOTTOM, bot);
            break;
        }

        case RF_PAGE_DRIFT: {
            watch_display_text(WATCH_POSITION_TOP_LEFT, "dR");
            uint8_t dshow = (live->valid_days > 39u) ? 39u : live->valid_days;
            snprintf(top_r, sizeof(top_r), "%2u", (unsigned)dshow);
            watch_display_text(WATCH_POSITION_TOP_RIGHT, top_r);
            if (live->phase == ROUTINE_PHASE_COLD_START) {
                watch_display_text(WATCH_POSITION_BOTTOM, " ---- ");
            } else {
                int16_t d = drift_min;
                if (d > 99) d = 99;
                if (d < -99) d = -99;
                if (d < 0) {
                    snprintf(bot, sizeof(bot), " -%02d  ", (int)(-d));
                } else {
                    snprintf(bot, sizeof(bot), "  %02d  ", (int)d);
                }
                watch_display_text(WATCH_POSITION_BOTTOM, bot);
            }
            break;
        }

        case RF_PAGE_BASELINE_ER: {
            uint16_t m = live->median_min[ROUTINE_ANCHOR_ER];
            watch_display_text(WATCH_POSITION_TOP_LEFT, "bL");
            watch_display_text(WATCH_POSITION_TOP_RIGHT, " 1");
            watch_set_colon();
            snprintf(bot, sizeof(bot), "%2u%02u  ", (unsigned)(m / 60u), (unsigned)(m % 60u));
            watch_display_text(WATCH_POSITION_BOTTOM, bot);
            break;
        }

        case RF_PAGE_BASELINE_SL: {
            uint16_t m = live->median_min[ROUTINE_ANCHOR_SL];
            watch_display_text(WATCH_POSITION_TOP_LEFT, "bL");
            watch_display_text(WATCH_POSITION_TOP_RIGHT, " 2");
            watch_set_colon();
            snprintf(bot, sizeof(bot), "%2u%02u  ", (unsigned)(m / 60u), (unsigned)(m % 60u));
            watch_display_text(WATCH_POSITION_BOTTOM, bot);
            break;
        }

        case RF_PAGE_JETLAG: {
            watch_display_text(WATCH_POSITION_TOP_LEFT, "JL");
            watch_display_text(WATCH_POSITION_TOP_RIGHT, "  ");
            if (live->phase == ROUTINE_PHASE_COLD_START || sched->free_day_preset == ROUTINE_FREEDAY_OFF) {
                watch_display_text(WATCH_POSITION_BOTTOM, " ---- ");
            } else {
                int16_t jl = live->social_jetlag_min;
                if (jl > 180) jl = 180;
                if (jl < -180) jl = -180;
                if (jl < 0) snprintf(bot, sizeof(bot), " -%3d ", (int)(-jl));
                else snprintf(bot, sizeof(bot), "  %3d ", (int)jl);
                watch_display_text(WATCH_POSITION_BOTTOM, bot);
            }
            break;
        }

        case RF_PAGE_NPCRA_IS:
            watch_display_text(WATCH_POSITION_TOP_LEFT, "St");
            watch_display_text(WATCH_POSITION_TOP_RIGHT, "14");
            if (live->phase != ROUTINE_PHASE_LOCKED) {
                watch_display_text(WATCH_POSITION_BOTTOM, " ---- ");
            } else {
                snprintf(bot, sizeof(bot), "  %3u ", (unsigned)live->npcra_is);
                watch_display_text(WATCH_POSITION_BOTTOM, bot);
            }
            break;

        case RF_PAGE_NPCRA_RA:
            watch_display_text(WATCH_POSITION_TOP_LEFT, "rA");
            watch_display_text(WATCH_POSITION_TOP_RIGHT, "14");
            if (live->phase != ROUTINE_PHASE_LOCKED) {
                watch_display_text(WATCH_POSITION_BOTTOM, " ---- ");
            } else {
                snprintf(bot, sizeof(bot), "  %3u ", (unsigned)live->npcra_ra);
                watch_display_text(WATCH_POSITION_BOTTOM, bot);
            }
            break;

        case RF_PAGE_SRI:
            watch_display_text(WATCH_POSITION_TOP_LEFT, "SR");
            watch_display_text(WATCH_POSITION_TOP_RIGHT, "14");
            if (live->phase != ROUTINE_PHASE_LOCKED) {
                watch_display_text(WATCH_POSITION_BOTTOM, " ---- ");
            } else {
                snprintf(bot, sizeof(bot), "  %3u ", (unsigned)live->sri_score);
                watch_display_text(WATCH_POSITION_BOTTOM, bot);
            }
            break;

        default:
            st->page = RF_PAGE_RIBBON;
            break;
    }
}

static void _advance_edit_field(routine_face_state_t *st) {
    uint8_t next = (uint8_t)(st->edit_field + 1u);
    if (st->edit_sched.flags & ROUTINE_FLAG_AUTO_3) {
        if (next == SC_FIELD_SO) next = SC_FIELD_DE;
    }
    if (next >= SC_FIELD_COUNT) {
        // Commit edited schedule and mirror ER/SL into Active Hours (BKUP[2])
        routine_schedule_seal(&st->edit_sched);
        movement_set_routine_schedule(&st->edit_sched);
        st->editing = false;
        st->page = RF_PAGE_RIBBON;
        if (movement_button_should_sound()) {
            movement_play_note(BUZZER_NOTE_C8, 50);
        }
    } else {
        st->edit_field = next;
    }
}

static void _step_edit_value(routine_face_state_t *st) {
    routine_schedule_t *sc = &st->edit_sched;
    switch (st->edit_field) {
        case SC_FIELD_MODE:
            sc->flags ^= ROUTINE_FLAG_AUTO_3;
            break;
        case SC_FIELD_ER:
        case SC_FIELD_SO:
        case SC_FIELD_AC:
        case SC_FIELD_DE:
        case SC_FIELD_SL: {
            uint8_t a = (uint8_t)(st->edit_field - SC_FIELD_ER);
            sc->wk_qh[a] = (uint8_t)((sc->wk_qh[a] + 1u) % 96u);
            break;
        }
        case SC_FIELD_FR:
            // Cycle: OFF -> SS +15..+120 -> FS +15..+120 -> OFF
            if (sc->free_day_preset == ROUTINE_FREEDAY_OFF) {
                sc->free_day_preset = ROUTINE_FREEDAY_SAT_SUN;
                sc->we_shift_qh = 4u; // +60m default
            } else if (sc->we_shift_qh < 8u) {
                sc->we_shift_qh++;
            } else if (sc->free_day_preset == ROUTINE_FREEDAY_SAT_SUN) {
                sc->free_day_preset = ROUTINE_FREEDAY_FRI_SAT;
                sc->we_shift_qh = 0u;
            } else {
                sc->free_day_preset = ROUTINE_FREEDAY_OFF;
                sc->we_shift_qh = 0u;
            }
            break;
        case SC_FIELD_CU: {
            // Cycle: Cues ON -> Cues ON + Solar -> Cues OFF
            uint8_t combo = (uint8_t)(((sc->flags & ROUTINE_FLAG_CUES_ENABLED) ? 1u : 0u) |
                                      ((sc->flags & ROUTINE_FLAG_SOLAR_ELASTIC) ? 2u : 0u));
            if (combo == 0u) combo = 1u;
            else if (combo == 1u) combo = 3u;
            else combo = 0u;
            sc->flags &= (uint8_t)~(ROUTINE_FLAG_CUES_ENABLED | ROUTINE_FLAG_SOLAR_ELASTIC);
            if (combo & 1u) sc->flags |= ROUTINE_FLAG_CUES_ENABLED;
            if (combo & 2u) sc->flags |= ROUTINE_FLAG_SOLAR_ELASTIC;
            break;
        }
        default:
            break;
    }
}

void routine_face_setup(uint8_t watch_face_index, void **context_ptr) {
    (void)watch_face_index;
    if (*context_ptr == NULL) {
        *context_ptr = malloc(sizeof(routine_face_state_t));
        memset(*context_ptr, 0, sizeof(routine_face_state_t));
    }
}

void routine_face_activate(void *context) {
    routine_face_state_t *st = (routine_face_state_t *)context;
    st->editing = false;
    st->adopt_flash_ticks = 0u;
    st->blink_phase = true;
}

bool routine_face_loop(movement_event_t event, void *context) {
    routine_face_state_t *st = (routine_face_state_t *)context;

    if (st->editing) {
        switch (event.event_type) {
            case EVENT_ACTIVATE:
            case EVENT_TICK:
                _render_edit_screen(st);
                break;
            case EVENT_ALARM_BUTTON_UP:
            case EVENT_ALARM_LONG_UP:
                _step_edit_value(st);
                _render_edit_screen(st);
                break;
            case EVENT_MODE_BUTTON_UP:
                _advance_edit_field(st);
                if (st->editing) _render_edit_screen(st);
                else _render_view_screen(st);
                break;
            case EVENT_MODE_LONG_PRESS:
                // Cancel edit without saving
                st->editing = false;
                _render_view_screen(st);
                break;
            case EVENT_LIGHT_BUTTON_DOWN:
                movement_illuminate_led();
                break;
            case EVENT_TIMEOUT:
                // Commit changes on timeout
                routine_schedule_seal(&st->edit_sched);
                movement_set_routine_schedule(&st->edit_sched);
                st->editing = false;
                movement_move_to_face(0);
                break;
            default:
                return movement_default_loop_handler(event);
        }
        return true;
    }

    switch (event.event_type) {
        case EVENT_ACTIVATE:
            _render_view_screen(st);
            break;

        case EVENT_TICK:
            st->blink_phase = !st->blink_phase;
            if (st->adopt_flash_ticks > 0u) {
                st->adopt_flash_ticks--;
            }
            _render_view_screen(st);
            break;

        case EVENT_LOW_ENERGY_UPDATE:
            st->blink_phase = true;
            _render_view_screen(st);
            break;

        case EVENT_ALARM_BUTTON_UP: {
            if (st->page == RF_PAGE_DRIFT) {
                bool alarm = false;
                routine_get_primary_drift_min(movement_get_routine_live(), &alarm);
                if (alarm) {
                    movement_routine_ack_drift();
                    _render_view_screen(st);
                    break;
                }
            }
            st->page = (uint8_t)((st->page + 1u) % RF_PAGE_COUNT);
            _render_view_screen(st);
            break;
        }

        case EVENT_ALARM_LONG_PRESS:
            if (st->page == RF_PAGE_DRIFT) {
                // Sovereign wearer choice: Adopt New Baseline (rE-bL)
                movement_routine_adopt_baseline();
                st->adopt_flash_ticks = 3u;
                if (movement_button_should_sound()) {
                    movement_play_note(BUZZER_NOTE_G7, 60);
                }
                _render_view_screen(st);
            } else {
                // Enter on-wrist SC Schedule Editor
                st->edit_sched = *movement_get_routine_schedule();
                st->editing = true;
                st->edit_field = SC_FIELD_MODE;
                _render_edit_screen(st);
            }
            break;

        case EVENT_MODE_LONG_PRESS:
            // Exit Tertiary Phase Deck cleanly back to Face 0
            movement_state.playlist_mode_active = false;
            movement_move_to_face(0);
            break;

        case EVENT_LIGHT_BUTTON_DOWN:
            movement_illuminate_led();
            break;

        case EVENT_TIMEOUT:
            movement_state.playlist_mode_active = false;
            movement_move_to_face(0);
            break;

        default:
            return movement_default_loop_handler(event);
    }

    return true;
}

void routine_face_resign(void *context) {
    (void)context;
    watch_clear_colon();
    watch_clear_indicator(WATCH_INDICATOR_SIGNAL);
    watch_clear_indicator(WATCH_INDICATOR_BELL);
    watch_clear_indicator(WATCH_INDICATOR_LAP);
}

#else

void routine_face_setup(uint8_t watch_face_index, void **context_ptr) {
    (void)watch_face_index;
    (void)context_ptr;
}

void routine_face_activate(void *context) {
    (void)context;
}

bool routine_face_loop(movement_event_t event, void *context) {
    (void)context;
    if (event.event_type == EVENT_ACTIVATE) {
        watch_display_text(WATCH_POSITION_TOP_LEFT, "PH");
        watch_display_text(WATCH_POSITION_TOP_RIGHT, "  ");
        watch_display_text(WATCH_POSITION_BOTTOM, " OFF  ");
        return true;
    }
    return movement_default_loop_handler(event);
}

void routine_face_resign(void *context) {
    (void)context;
}

#endif // PHASE_ENGINE_ENABLED
