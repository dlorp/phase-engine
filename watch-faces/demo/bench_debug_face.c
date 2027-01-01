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
#include <stdio.h>
#include <string.h>
#include "bench_debug_face.h"
#include "watch.h"
#include "filesystem.h"
#ifdef PHASE_ENGINE_ENABLED
#include "psg_tones.h"
#endif

typedef enum {
    BENCH_PAGE_AUDIO = 0,
    BENCH_PAGE_LED,
    BENCH_PAGE_BATTERY,
    BENCH_PAGE_TEMP,
    BENCH_PAGE_SYMP,
    BENCH_PAGE_FLAGS,
    BENCH_PAGE_LCD,
    BENCH_PAGE_COUNT
} bench_page_t;

#ifdef PHASE_ENGINE_ENABLED
#define BENCH_AUDIO_COUNT 11
#else
#define BENCH_AUDIO_COUNT 7
#endif

#define BENCH_LED_COUNT 5

static const char *const _audio_labels[11] = {
    "Hr  10", // Regular hour Sonnerie / hourly chime
    "dA  06", // 6 AM Dawn Sonnerie
    "no  12", // 12 PM Noon Sonnerie
    "dU  18", // 6 PM Dusk Sonnerie
    "uH   2", // Quiet-hours 2% Whisper chime
    "AL  uK", // Compiled Wake Alarm chime
    "SA  uK", // Compiled Smart Alarm chime
    "P0  Er", // Phase Zone 0 Emergence
    "P1  Mo", // Phase Zone 1 Momentum
    "P2  AC", // Phase Zone 2 Active
    "P3  dE"  // Phase Zone 3 Descent
};

static const char *const _led_labels[BENCH_LED_COUNT] = {
    "FAdE  ", // User configured LED with smooth fade
    "rEd630", // 630nm night-vision red ember
    "Anb27K", // 2700K warm amber
    "dAy55K", // 5500K crisp daylight
    "  OFF "  // Force LED off (Pos 6 'O' is Classic-LCD A==D tie-safe)
};

static void _bench_fire_audio(uint8_t idx) {
    switch (idx) {
        case 0: movement_play_signal_at_volume(10, movement_signal_volume()); break;
        case 1: movement_play_signal_at_volume(6, movement_signal_volume()); break;
        case 2: movement_play_signal_at_volume(12, movement_signal_volume()); break;
        case 3: movement_play_signal_at_volume(18, movement_signal_volume()); break;
        case 4: movement_play_signal_at_volume(10, WATCH_BUZZER_VOLUME_WHISPER); break;
        case 5: movement_play_alarm(); break;
        case 6: movement_play_smart_alarm(); break;
#ifdef PHASE_ENGINE_ENABLED
        case 7: psg_phase_ji_play(0, movement_signal_volume(), NULL); break;
        case 8: psg_phase_ji_play(1, movement_signal_volume(), NULL); break;
        case 9: psg_phase_ji_play(2, movement_signal_volume(), NULL); break;
        case 10: psg_phase_ji_play(3, movement_signal_volume(), NULL); break;
#endif
        default: break;
    }
}

static void _bench_fire_led(bench_debug_state_t *state) {
    switch (state->led_idx) {
        case 0:
            movement_illuminate_led();
            state->led_active = false;
            break;
        case 1:
            movement_force_led_on(96, 0, 0);
            state->led_active = true;
            break;
        case 2:
            movement_force_led_on(255, 112, 0);
            state->led_active = true;
            break;
        case 3:
            movement_force_led_on(255, 255, 200);
            state->led_active = true;
            break;
        default:
            movement_force_led_off();
            state->led_active = false;
            break;
    }
}

static void _bench_run_sag_test(bench_debug_state_t *state) {
    state->vcc_idle_mv = watch_get_vcc_voltage();
    // Brief load check: flash red LED + single soft tick and measure loaded VCC
    movement_force_led_on(255, 0, 0);
    watch_buzzer_play_note_with_volume(BUZZER_NOTE_C7, 40, WATCH_BUZZER_VOLUME_LOUD);
    state->vcc_load_mv = watch_get_vcc_voltage();
    movement_force_led_off();
}

static void _bench_render(bench_debug_state_t *state) {
    char top_r[8];
    char bot[16];

    if (state->page == BENCH_PAGE_LCD && state->lcd_all_on) {
        uint8_t num_com = (watch_get_lcd_type() == WATCH_LCD_TYPE_CUSTOM) ? 4u : 3u;
        uint8_t num_seg = (uint8_t)(27u - num_com);
        for (uint8_t com = 0; com < num_com; com++) {
            for (uint8_t seg = 0; seg < num_seg; seg++) {
                watch_set_pixel(com, seg);
            }
        }
        return;
    }

    watch_clear_display();
    watch_clear_colon();

    switch (state->page) {
        case BENCH_PAGE_AUDIO:
            watch_display_text_with_fallback(WATCH_POSITION_TOP_LEFT, "AUD", "AU");
            snprintf(top_r, sizeof(top_r), "%2u", (unsigned)(state->audio_idx + 1u));
            watch_display_text(WATCH_POSITION_TOP_RIGHT, top_r);
            watch_display_text(WATCH_POSITION_BOTTOM, _audio_labels[state->audio_idx]);
            break;

        case BENCH_PAGE_LED:
            watch_display_text_with_fallback(WATCH_POSITION_TOP_LEFT, "LED", "Ld");
            snprintf(top_r, sizeof(top_r), "%2u", (unsigned)(state->led_idx + 1u));
            watch_display_text(WATCH_POSITION_TOP_RIGHT, top_r);
            watch_display_text(WATCH_POSITION_BOTTOM, _led_labels[state->led_idx]);
            break;

        case BENCH_PAGE_BATTERY: {
            uint16_t v = state->vcc_idle_mv ? state->vcc_idle_mv : watch_get_vcc_voltage();
            uint16_t sag = (state->vcc_load_mv && v > state->vcc_load_mv) ? (uint16_t)(v - state->vcc_load_mv) : 0u;
            watch_display_text_with_fallback(WATCH_POSITION_TOP_LEFT, "BAT", "bU");
            snprintf(top_r, sizeof(top_r), "%2u", (unsigned)((sag > 99u) ? 99u : sag));
            watch_display_text(WATCH_POSITION_TOP_RIGHT, top_r);
            snprintf(bot, sizeof(bot), "%4u  ", (unsigned)v);
            watch_display_text(WATCH_POSITION_BOTTOM, bot);
            break;
        }

        case BENCH_PAGE_TEMP: {
            float tc = movement_get_temperature();
            watch_display_text_with_fallback(WATCH_POSITION_TOP_LEFT, "SNS", "Sn");
            watch_display_text(WATCH_POSITION_TOP_RIGHT, " C");
            if (tc > -100.0f && tc < 120.0f) {
                int16_t t10 = (int16_t)(tc * 10.0f + (tc >= 0.0f ? 0.5f : -0.5f));
                int16_t whole = t10 / 10;
                int16_t frac = abs(t10 % 10);
                snprintf(bot, sizeof(bot), "%3d%1d C", (int)whole, (int)frac);
            } else {
                snprintf(bot, sizeof(bot), "no Sns");
            }
            watch_display_text(WATCH_POSITION_BOTTOM, bot);
            break;
        }

        case BENCH_PAGE_SYMP: {
            movement_symp_state_t symp;
            movement_get_symp_state(&symp);
            int32_t cppm = movement_symp_q8_to_cppm(symp.base_q8);
            int16_t fc = movement_symp_get_hw_corr();
            watch_display_text_with_fallback(WATCH_POSITION_TOP_LEFT, "SYM", "SY");
            snprintf(top_r, sizeof(top_r), "%2u", (unsigned)(symp.sync_count > 39u ? 39u : symp.sync_count));
            watch_display_text(WATCH_POSITION_TOP_RIGHT, top_r);
            int16_t fc_c = (fc > 99) ? 99 : (fc < -99 ? -99 : fc);
            int32_t cppm_d = cppm / 10;
            if (cppm_d > 99) cppm_d = 99;
            if (cppm_d < -99) cppm_d = -99;
            snprintf(bot, sizeof(bot), "%c%2d%c%2d",
                     fc_c < 0 ? '-' : ' ', (int)abs(fc_c),
                     cppm_d < 0 ? '-' : ' ', (int)abs((int)cppm_d));
            watch_display_text(WATCH_POSITION_BOTTOM, bot);
            break;
        }

        case BENCH_PAGE_FLAGS: {
            movement_reserved_t res = movement_get_reserved();
            uint8_t mask = (uint8_t)(res.reg & 0x7Fu);
            int32_t free_b = filesystem_get_free_space();
            uint16_t free_kb = (free_b > 0) ? (uint16_t)(free_b / 1024) : 0u;
            watch_display_text_with_fallback(WATCH_POSITION_TOP_LEFT, "FLG", "FL");
            snprintf(top_r, sizeof(top_r), "%2u", (unsigned)(free_kb > 39u ? 39u : free_kb));
            watch_display_text(WATCH_POSITION_TOP_RIGHT, top_r);
            snprintf(bot, sizeof(bot), "%02X %u%u%u",
                     (unsigned)mask,
                     res.bit.chime_enabled ? 1u : 0u,
                     res.bit.quiet_hours_whisper ? 1u : 0u,
                     res.bit.no_sweep ? 1u : 0u);
            watch_display_text(WATCH_POSITION_BOTTOM, bot);
            break;
        }

        case BENCH_PAGE_LCD:
        default:
            watch_display_text_with_fallback(WATCH_POSITION_TOP_LEFT, "LCD", "LC");
            watch_display_text(WATCH_POSITION_TOP_RIGHT, "  ");
            watch_display_text(WATCH_POSITION_BOTTOM, "tESt  ");
            break;
    }
}

void bench_debug_face_setup(uint8_t watch_face_index, void **context_ptr) {
    (void)watch_face_index;
    if (*context_ptr == NULL) {
        *context_ptr = malloc(sizeof(bench_debug_state_t));
        if (*context_ptr) {
            memset(*context_ptr, 0, sizeof(bench_debug_state_t));
        }
    }
}

void bench_debug_face_activate(void *context) {
    bench_debug_state_t *state = (bench_debug_state_t *)context;
    state->lcd_all_on = false;
    state->led_active = false;
    state->vcc_idle_mv = watch_get_vcc_voltage();
    movement_request_tick_frequency(1);
}

bool bench_debug_face_loop(movement_event_t event, void *context) {
    bench_debug_state_t *state = (bench_debug_state_t *)context;

    switch (event.event_type) {
        case EVENT_ACTIVATE:
        case EVENT_TICK:
            if (state->page == BENCH_PAGE_BATTERY) {
                state->vcc_idle_mv = watch_get_vcc_voltage();
            }
            _bench_render(state);
            break;

        case EVENT_LIGHT_BUTTON_DOWN:
            if (state->led_active) {
                movement_force_led_off();
                state->led_active = false;
            }
            state->lcd_all_on = false;
            state->page = (uint8_t)((state->page + 1u) % BENCH_PAGE_COUNT);
            _bench_render(state);
            break;

        case EVENT_ALARM_BUTTON_UP:
            switch (state->page) {
                case BENCH_PAGE_AUDIO:
                    _bench_fire_audio(state->audio_idx);
                    break;
                case BENCH_PAGE_LED:
                    _bench_fire_led(state);
                    break;
                case BENCH_PAGE_BATTERY:
                    _bench_run_sag_test(state);
                    break;
                case BENCH_PAGE_LCD:
                    state->lcd_all_on = !state->lcd_all_on;
                    break;
                default:
                    break;
            }
            _bench_render(state);
            break;

        case EVENT_ALARM_LONG_UP:
            if (state->page == BENCH_PAGE_AUDIO) {
                state->audio_idx = (uint8_t)((state->audio_idx + 1u) % BENCH_AUDIO_COUNT);
            } else if (state->page == BENCH_PAGE_LED) {
                state->led_idx = (uint8_t)((state->led_idx + 1u) % BENCH_LED_COUNT);
            }
            _bench_render(state);
            break;

        case EVENT_ALARM_LONG_PRESS:
            break;

        case EVENT_TIMEOUT:
            movement_move_to_face(0);
            break;

        default:
            return movement_default_loop_handler(event);
    }

    return true;
}

void bench_debug_face_resign(void *context) {
    bench_debug_state_t *state = (bench_debug_state_t *)context;
    state->lcd_all_on = false;
    if (state->led_active) {
        movement_force_led_off();
        state->led_active = false;
    }
    watch_buzzer_abort_sequence();
    movement_request_tick_frequency(1);
}
