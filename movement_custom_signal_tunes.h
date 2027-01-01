/*
 * MIT License
 *
 * Copyright (c) 2023 Jeremy O'Brien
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

#pragma once

/*
 * Hourly chime & signal tunes for Second Movement / Phase Engine.
 *
 * Timing reference: 64 Hz TC0 tick (1 tick = 15.625 ms, 64 ticks = 1.000 s).
 * Piezo acoustics note:
 *   The F-91W case-back piezo disk resonates strongly between 2.0 kHz and 4.5 kHz
 *   (roughly C7..D8) and drops >25 dB below C5. All horological and retro chimes
 *   below are voiced in the piezo-audible register at musical tempos.
 *
 * Raw-source chimes (SIGNAL_TUNE_USES_RAW_SOURCE) bypass equal-temperament note
 * quantization for exact 5-limit Just Intonation (P0 = 480 us => 2083.33 Hz) or
 * exact broadcast frequencies (Apollo Quindar 2525 / 2475 Hz, Greenwich 2000 Hz)
 * on the 1 MHz TCC0. Zero extra Flash is linked for unselected tunes.
 */

typedef struct {
    uint16_t period_us;
    uint8_t  ticks;
} signal_raw_step_t;

/* ============================================================================
 * HOROLOGICAL & ORCHESTRAL CHIMES (9)
 * ============================================================================ */

#ifdef SIGNAL_TUNE_PHASE_ORCHESTRAL
/* Cohesive 4-mode Phase Trill (5-limit Just Intonation, uniform volume):
 *   When PHASE_ENGINE_ENABLED is active at runtime, movement_play_signal() splits
 *   one signature 2-tick trill across Emergence / Momentum / Active / Descent.
 *   When Phase Engine is disabled, plays the Emergence opening trill below. */
#define SIGNAL_TUNE_USES_RAW_SOURCE
static const signal_raw_step_t signal_raw_tune[] = {
    {480, 2}, {384, 2}, {480, 2}, {384, 3},
    {WATCH_BUZZER_PERIOD_REST, 1},
    {320, 7},
    {0, 0}
};
#endif // SIGNAL_TUNE_PHASE_ORCHESTRAL

#ifdef SIGNAL_TUNE_WESTMINSTER
/* Big Ben / Grand Sonnerie first-quarter chime (E7 - C7 - D7 - G6) */
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_E7, 14,
    BUZZER_NOTE_REST, 3,
    BUZZER_NOTE_C7, 14,
    BUZZER_NOTE_REST, 3,
    BUZZER_NOTE_D7, 14,
    BUZZER_NOTE_REST, 3,
    BUZZER_NOTE_G6, 24,
    0
};
#endif // SIGNAL_TUNE_WESTMINSTER

#ifdef SIGNAL_TUNE_CATHEDRAL_GONG
/* Breguet / Patek Cathedral Repeater twin-gong shimmer (5-limit 3/2 <-> 2/1 -> 1/1) */
#define SIGNAL_TUNE_USES_RAW_SOURCE
static const signal_raw_step_t signal_raw_tune[] = {
    {320, 2}, {240, 2}, {320, 2}, {240, 2}, {480, 7},
    {WATCH_BUZZER_PERIOD_REST, 4},
    {320, 2}, {240, 2}, {320, 2}, {240, 2}, {480, 10},
    {0, 0}
};
#endif // SIGNAL_TUNE_CATHEDRAL_GONG

#ifdef SIGNAL_TUNE_KYOTO_YO
/* Japanese Yo pentatonic temple chime in exact 5-limit JI (1/1 -> 9/8 -> 4/3 -> 3/2 -> 2/1) */
#define SIGNAL_TUNE_USES_RAW_SOURCE
static const signal_raw_step_t signal_raw_tune[] = {
    {480, 6}, {WATCH_BUZZER_PERIOD_REST, 2},
    {427, 6}, {WATCH_BUZZER_PERIOD_REST, 2},
    {360, 6}, {WATCH_BUZZER_PERIOD_REST, 2},
    {320, 7}, {WATCH_BUZZER_PERIOD_REST, 2},
    {240, 12},
    {0, 0}
};
#endif // SIGNAL_TUNE_KYOTO_YO

#ifdef SIGNAL_TUNE_SHIPS_BELL
/* Maritime watch bell double-strike (paired fundamental + fifth) */
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_C8, 3,
    BUZZER_NOTE_G7, 6,
    BUZZER_NOTE_REST, 6,
    BUZZER_NOTE_C8, 3,
    BUZZER_NOTE_G7, 11,
    0
};
#endif // SIGNAL_TUNE_SHIPS_BELL

#ifdef SIGNAL_TUNE_GREENWICH_PIPS
/* Royal Observatory / BBC Greenwich Time Signal: 5 crisp pips + elongated hour pip (2000 Hz) */
#define SIGNAL_TUNE_USES_RAW_SOURCE
static const signal_raw_step_t signal_raw_tune[] = {
    {500, 5}, {WATCH_BUZZER_PERIOD_REST, 11},
    {500, 5}, {WATCH_BUZZER_PERIOD_REST, 11},
    {500, 5}, {WATCH_BUZZER_PERIOD_REST, 11},
    {500, 5}, {WATCH_BUZZER_PERIOD_REST, 11},
    {500, 5}, {WATCH_BUZZER_PERIOD_REST, 11},
    {500, 22},
    {0, 0}
};
#endif // SIGNAL_TUNE_GREENWICH_PIPS

#ifdef SIGNAL_TUNE_APOLLO_QUINDAR
/* NASA Apollo Capcom Quindar intro/outro pair (exact 2525.3 Hz / 2475.2 Hz) */
#define SIGNAL_TUNE_USES_RAW_SOURCE
static const signal_raw_step_t signal_raw_tune[] = {
    {396, 14},
    {WATCH_BUZZER_PERIOD_REST, 8},
    {404, 14},
    {0, 0}
};
#endif // SIGNAL_TUNE_APOLLO_QUINDAR

#ifdef SIGNAL_TUNE_CASIO_MELODY
/* 1980 Casio M-12 vintage melody-watch crystalline arpeggio homage */
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_C7, 6,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E7, 6,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_G7, 6,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_C8, 12,
    0
};
#endif // SIGNAL_TUNE_CASIO_MELODY

#ifdef SIGNAL_TUNE_WHISPER_DROP
/* Hushed 2% duty-cycle stealth harmonic drop (5/4 -> 1/1) for office / air-gap use */
#define SIGNAL_TUNE_USES_RAW_SOURCE
#define SIGNAL_TUNE_FORCE_VOLUME WATCH_BUZZER_VOLUME_WHISPER
static const signal_raw_step_t signal_raw_tune[] = {
    {384, 4},
    {WATCH_BUZZER_PERIOD_REST, 3},
    {480, 7},
    {0, 0}
};
#endif // SIGNAL_TUNE_WHISPER_DROP

/* ============================================================================
 * CLASSIC & RETRO CHIMES (26)
 * ============================================================================ */

#ifdef SIGNAL_TUNE_DEFAULT
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_C8, 5,
    BUZZER_NOTE_REST, 6,
    BUZZER_NOTE_C8, 5,
    0
};
#endif // SIGNAL_TUNE_DEFAULT

#ifdef SIGNAL_TUNE_GAMEBOY_BOOT
/* Nintendo Game Boy classic startup chime (C7 -> C8 "Ba-Ding!") */
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_C7, 5,
    BUZZER_NOTE_C8, 22,
    0
};
#endif // SIGNAL_TUNE_GAMEBOY_BOOT

#ifdef SIGNAL_TUNE_INDIANA_JONES
/* Raiders March heroic opening riff (Ollee favorite, ~128 BPM) */
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_E6, 12,
    BUZZER_NOTE_REST, 3,
    BUZZER_NOTE_F6, 6,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_G6, 10,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_C7, 26,
    BUZZER_NOTE_REST, 6,
    BUZZER_NOTE_D6, 12,
    BUZZER_NOTE_REST, 3,
    BUZZER_NOTE_E6, 6,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_F6, 28,
    0
};
#endif // SIGNAL_TUNE_INDIANA_JONES

#ifdef SIGNAL_TUNE_SUPERMAN
/* Superman brass fanfare motif (Ollee favorite, ~126 BPM) */
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_G6, 8,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_G6, 8,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_C7, 18,
    BUZZER_NOTE_REST, 4,
    BUZZER_NOTE_G6, 8,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_G6, 8,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_D7, 14,
    BUZZER_NOTE_REST, 3,
    BUZZER_NOTE_C7, 24,
    0
};
#endif // SIGNAL_TUNE_SUPERMAN

#ifdef SIGNAL_TUNE_ZELDA_SECRET
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_G6, 9,
    BUZZER_NOTE_F6SHARP_G6FLAT, 9,
    BUZZER_NOTE_D6SHARP_E6FLAT, 9,
    BUZZER_NOTE_A5, 9,
    BUZZER_NOTE_G5SHARP_A5FLAT, 9,
    BUZZER_NOTE_E6, 9,
    BUZZER_NOTE_G6SHARP_A6FLAT, 9,
    BUZZER_NOTE_C7, 22,
    0
};
#endif // SIGNAL_TUNE_ZELDA_SECRET

#ifdef SIGNAL_TUNE_MARIO_THEME
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_E7, 8,
    BUZZER_NOTE_REST, 3,
    BUZZER_NOTE_E7, 8,
    BUZZER_NOTE_REST, 11,
    BUZZER_NOTE_E7, 8,
    BUZZER_NOTE_REST, 11,
    BUZZER_NOTE_C7, 8,
    BUZZER_NOTE_REST, 3,
    BUZZER_NOTE_E7, 10,
    BUZZER_NOTE_REST, 10,
    BUZZER_NOTE_G7, 12,
    BUZZER_NOTE_REST, 22,
    BUZZER_NOTE_G6, 14,
    0
};
#endif // SIGNAL_TUNE_MARIO_THEME

#ifdef SIGNAL_TUNE_MGS_CODEC
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_B5, 1,
    BUZZER_NOTE_E6, 1,
    BUZZER_NOTE_B5, 1,
    BUZZER_NOTE_E6, 1,
    BUZZER_NOTE_B5, 1,
    BUZZER_NOTE_E6, 1,
    BUZZER_NOTE_B5, 1,
    BUZZER_NOTE_E6, 1,
    BUZZER_NOTE_B5, 1,
    BUZZER_NOTE_E6, 1,
    BUZZER_NOTE_REST, 6,
    BUZZER_NOTE_B5, 1,
    BUZZER_NOTE_E6, 1,
    BUZZER_NOTE_B5, 1,
    BUZZER_NOTE_E6, 1,
    BUZZER_NOTE_B5, 1,
    BUZZER_NOTE_E6, 1,
    BUZZER_NOTE_B5, 1,
    BUZZER_NOTE_E6, 1,
    BUZZER_NOTE_B5, 1,
    BUZZER_NOTE_E6, 1,
    0
};
#endif // SIGNAL_TUNE_MGS_CODEC

#ifdef SIGNAL_TUNE_MGS_ALERT
/* Iconic 2-note exclamation alert stab (G6 -> D7) */
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_G6, 4,
    BUZZER_NOTE_D7, 14,
    0
};
#endif // SIGNAL_TUNE_MGS_ALERT

#ifdef SIGNAL_TUNE_KIM_POSSIBLE
/* Authentic Kimmunicator 4-chirp motif voiced for F-91W piezo */
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_G7, 6,
    BUZZER_NOTE_G5, 2,
    BUZZER_NOTE_REST, 6,
    BUZZER_NOTE_G7, 6,
    BUZZER_NOTE_G5, 2,
    BUZZER_NOTE_REST, 6,
    BUZZER_NOTE_A7SHARP_B7FLAT, 6,
    BUZZER_NOTE_REST, 3,
    BUZZER_NOTE_G7, 6,
    BUZZER_NOTE_G5, 3,
    0
};
#endif // SIGNAL_TUNE_KIM_POSSIBLE

#ifdef SIGNAL_TUNE_POWER_RANGERS
/* Wrist communicator riff in crisp piezo register (D8-C8-D8-F8-D8) */
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_D8, 6,
    BUZZER_NOTE_REST, 8,
    BUZZER_NOTE_D8, 6,
    BUZZER_NOTE_REST, 8,
    BUZZER_NOTE_C8, 6,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_D8, 6,
    BUZZER_NOTE_REST, 8,
    BUZZER_NOTE_F8, 6,
    BUZZER_NOTE_REST, 8,
    BUZZER_NOTE_D8, 8,
    0
};
#endif // SIGNAL_TUNE_POWER_RANGERS

#ifdef SIGNAL_TUNE_LAYLA
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_A6, 7,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_C7, 7,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_D7, 7,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_F7, 7,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_D7, 7,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_C7, 7,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_D7, 24,
    0
};
#endif // SIGNAL_TUNE_LAYLA

#ifdef SIGNAL_TUNE_HARRY_POTTER_SHORT
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_B5, 14,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_E6, 16,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_G6, 8,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_F6SHARP_G6FLAT, 12,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_E6, 22,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_B6, 12,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_A6, 28,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_F6SHARP_G6FLAT, 28,
    0
};
#endif // SIGNAL_TUNE_HARRY_POTTER_SHORT

#ifdef SIGNAL_TUNE_HARRY_POTTER_LONG
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_B5, 14,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_E6, 16,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_G6, 8,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_F6SHARP_G6FLAT, 12,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_E6, 22,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_B6, 12,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_A6, 28,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_F6SHARP_G6FLAT, 28,
    BUZZER_NOTE_REST, 2,

    BUZZER_NOTE_E6, 16,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_G6, 8,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_F6SHARP_G6FLAT, 12,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_D6SHARP_E6FLAT, 22,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_F6, 12,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_B5, 28,
    0
};
#endif // SIGNAL_TUNE_HARRY_POTTER_LONG

#ifdef SIGNAL_TUNE_JURASSIC_PARK
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_B6, 10,
    BUZZER_NOTE_REST, 4,
    BUZZER_NOTE_A6SHARP_B6FLAT, 10,
    BUZZER_NOTE_REST, 4,
    BUZZER_NOTE_B6, 22,
    BUZZER_NOTE_REST, 6,
    BUZZER_NOTE_F6SHARP_G6FLAT, 20,
    BUZZER_NOTE_REST, 6,
    BUZZER_NOTE_E6, 22,
    BUZZER_NOTE_REST, 10,
    BUZZER_NOTE_B6, 10,
    BUZZER_NOTE_REST, 4,
    BUZZER_NOTE_A6SHARP_B6FLAT, 10,
    BUZZER_NOTE_REST, 4,
    BUZZER_NOTE_B6, 22,
    BUZZER_NOTE_REST, 6,
    BUZZER_NOTE_F6SHARP_G6FLAT, 20,
    BUZZER_NOTE_REST, 6,
    BUZZER_NOTE_E6, 26,
    0
};
#endif // SIGNAL_TUNE_JURASSIC_PARK

#ifdef SIGNAL_TUNE_EVANGELION
/* A Cruel Angel's Thesis opening phrase at authentic ~128 BPM in piezo sweet spot */
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_C6, 22,
    BUZZER_NOTE_REST, 4,
    BUZZER_NOTE_D6SHARP_E6FLAT, 22,
    BUZZER_NOTE_REST, 4,
    BUZZER_NOTE_F6, 18,
    BUZZER_NOTE_REST, 3,
    BUZZER_NOTE_D6SHARP_E6FLAT, 18,
    BUZZER_NOTE_REST, 3,
    BUZZER_NOTE_F6, 12,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_F6, 12,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_F6, 12,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_A6SHARP_B6FLAT, 12,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_G6SHARP_A6FLAT, 12,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_G6, 7,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_F6, 12,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_G6, 28,
    0
};
#endif // SIGNAL_TUNE_EVANGELION

#ifdef SIGNAL_TUNE_NOKIA
/* Classic Gran Vals handset chime lifted into bright piezo register */
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_E7, 10,
    BUZZER_NOTE_D7, 10,
    BUZZER_NOTE_F6SHARP_G6FLAT, 20,
    BUZZER_NOTE_G6SHARP_A6FLAT, 20,
    BUZZER_NOTE_C7SHARP_D7FLAT, 10,
    BUZZER_NOTE_B6, 10,
    BUZZER_NOTE_D6, 20,
    BUZZER_NOTE_E6, 20,
    BUZZER_NOTE_B6, 10,
    BUZZER_NOTE_A6, 10,
    BUZZER_NOTE_C6SHARP_D6FLAT, 20,
    BUZZER_NOTE_E6, 20,
    BUZZER_NOTE_A6, 30,
    0
};
#endif // SIGNAL_TUNE_NOKIA

#ifdef SIGNAL_TUNE_TETRIS
/* Korobeiniki at authentic Game Boy ~144 BPM in piezo-clear register */
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_E6, 20,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_B5, 9,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_C6, 9,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_D6, 20,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_C6, 9,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_B5, 9,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_A5, 20,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_A5, 9,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_C6, 9,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_E6, 20,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_D6, 9,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_C6, 9,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_B5, 22,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_C6, 9,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_D6, 20,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_E6, 20,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_C6, 20,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_A5, 20,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_A5, 26,
    0
};
#endif // SIGNAL_TUNE_TETRIS

#ifdef SIGNAL_TUNE_IMPERIAL
/* Imperial March opening cadence at ~104 BPM with crisp staccato articulation */
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_G6, 18,
    BUZZER_NOTE_REST, 4,
    BUZZER_NOTE_G6, 18,
    BUZZER_NOTE_REST, 4,
    BUZZER_NOTE_G6, 18,
    BUZZER_NOTE_REST, 4,
    BUZZER_NOTE_D6SHARP_E6FLAT, 14,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_A6SHARP_B6FLAT, 6,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_G6, 18,
    BUZZER_NOTE_REST, 4,
    BUZZER_NOTE_D6SHARP_E6FLAT, 14,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_A6SHARP_B6FLAT, 6,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_G6, 30,
    0
};
#endif // SIGNAL_TUNE_IMPERIAL

#ifdef SIGNAL_TUNE_POKEMON
/* Authentic Pokemon Center 5-note healing jingle (B6-B6-B6-Ab6-E7) */
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_B6, 10,
    BUZZER_NOTE_REST, 4,
    BUZZER_NOTE_B6, 10,
    BUZZER_NOTE_REST, 4,
    BUZZER_NOTE_B6, 10,
    BUZZER_NOTE_REST, 4,
    BUZZER_NOTE_G6SHARP_A6FLAT, 10,
    BUZZER_NOTE_REST, 4,
    BUZZER_NOTE_E7, 26,
    0
};
#endif // SIGNAL_TUNE_POKEMON

#ifdef SIGNAL_TUNE_VICTORY
/* Classic RPG victory fanfare with articulated opening triplet (~136 BPM) */
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_C7, 7,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_C7, 7,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_C7, 7,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_C7, 18,
    BUZZER_NOTE_REST, 4,
    BUZZER_NOTE_G6SHARP_A6FLAT, 18,
    BUZZER_NOTE_REST, 3,
    BUZZER_NOTE_A6SHARP_B6FLAT, 18,
    BUZZER_NOTE_REST, 3,
    BUZZER_NOTE_C7, 12,
    BUZZER_NOTE_REST, 3,
    BUZZER_NOTE_A6SHARP_B6FLAT, 7,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_C7, 28,
    0
};
#endif // SIGNAL_TUNE_VICTORY

#ifdef SIGNAL_TUNE_SONIC
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_E6, 4,
    BUZZER_NOTE_G6, 4,
    BUZZER_NOTE_C7, 10,
    0
};
#endif // SIGNAL_TUNE_SONIC

#ifdef SIGNAL_TUNE_PACMAN
/* Chromatic descending sweep in piezo-audible range (C7 -> C5) */
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_C7, 2,
    BUZZER_NOTE_B6, 2,
    BUZZER_NOTE_A6SHARP_B6FLAT, 2,
    BUZZER_NOTE_A6, 2,
    BUZZER_NOTE_G6SHARP_A6FLAT, 2,
    BUZZER_NOTE_G6, 2,
    BUZZER_NOTE_F6SHARP_G6FLAT, 2,
    BUZZER_NOTE_F6, 2,
    BUZZER_NOTE_E6, 2,
    BUZZER_NOTE_D6SHARP_E6FLAT, 2,
    BUZZER_NOTE_D6, 2,
    BUZZER_NOTE_C6SHARP_D6FLAT, 2,
    BUZZER_NOTE_C6, 2,
    BUZZER_NOTE_B5, 2,
    BUZZER_NOTE_A5SHARP_B5FLAT, 2,
    BUZZER_NOTE_A5, 2,
    BUZZER_NOTE_G5SHARP_A5FLAT, 2,
    BUZZER_NOTE_G5, 2,
    BUZZER_NOTE_F5SHARP_G5FLAT, 2,
    BUZZER_NOTE_F5, 2,
    BUZZER_NOTE_E5, 2,
    BUZZER_NOTE_D5SHARP_E5FLAT, 2,
    BUZZER_NOTE_D5, 2,
    BUZZER_NOTE_C5SHARP_D5FLAT, 2,
    BUZZER_NOTE_C5, 6,
    0
};
#endif // SIGNAL_TUNE_PACMAN

#ifdef SIGNAL_TUNE_TRITONE
/* Crisp 3-note tri-tone chime (E7 -> B7 -> A7) */
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_E7, 7,
    BUZZER_NOTE_B7, 7,
    BUZZER_NOTE_A7, 16,
    0
};
#endif // SIGNAL_TUNE_TRITONE

#ifdef SIGNAL_TUNE_SOSUMI
/* Authentic 1991 Mac System 7 Sosumi: staccato Eb diminished xylophone roll */
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_D6SHARP_E6FLAT, 2,
    BUZZER_NOTE_F6SHARP_G6FLAT, 2,
    BUZZER_NOTE_A6, 2,
    BUZZER_NOTE_C7, 2,
    BUZZER_NOTE_D7SHARP_E7FLAT, 8,
    0
};
#endif // SIGNAL_TUNE_SOSUMI

#ifdef SIGNAL_TUNE_OLDPHONE
/* Dual-bell mechanical ring lifted 1 octave for F-91W piezo */
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_E6, 6,
    BUZZER_NOTE_G6, 6,
    BUZZER_NOTE_E6, 6,
    BUZZER_NOTE_G6, 6,
    BUZZER_NOTE_REST, 10,
    BUZZER_NOTE_E6, 6,
    BUZZER_NOTE_G6, 6,
    BUZZER_NOTE_E6, 6,
    BUZZER_NOTE_G6, 8,
    0
};
#endif // SIGNAL_TUNE_OLDPHONE

#ifdef SIGNAL_TUNE_WINERROR
/* Classic error chord lifted 2 octaves from inaudible C4/G3 to C6/G5 */
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_C6, 10,
    BUZZER_NOTE_G5, 10,
    BUZZER_NOTE_C6, 14,
    0
};
#endif // SIGNAL_TUNE_WINERROR

/* Safe fallback if movement_config.h did not select any SIGNAL_TUNE_* macro */
#if !defined(SIGNAL_TUNE_USES_RAW_SOURCE) && !defined(SIGNAL_TUNE_DEFINED)
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_C8, 5,
    BUZZER_NOTE_REST, 6,
    BUZZER_NOTE_C8, 5,
    0
};
#endif
