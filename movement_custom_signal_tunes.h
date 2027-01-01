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
 * Piezo acoustics note:
 *   The F-91W case-back piezo disk resonates strongly between 2.0 kHz and 4.5 kHz
 *   (roughly C7..D8) and drops >25 dB below C5. All horological and retro chimes
 *   below are voiced in the piezo-audible register so they stay crisp on hardware.
 *
 * Raw-source chimes (SIGNAL_TUNE_USES_RAW_SOURCE) bypass equal-temperament note
 * quantization for exact 5-limit Just Intonation (P0 = 480 us => 2083.33 Hz) or
 * exact broadcast frequencies (Apollo Quindar 2525 / 2475 Hz) on the 1 MHz TCC0.
 * Zero extra Flash is linked for unselected tunes.
 */

typedef struct {
    uint16_t period_us;
    uint8_t  ticks;
} signal_raw_step_t;

/* ============================================================================
 * HOROLOGICAL & ORCHESTRAL CHIMES
 * ============================================================================ */

#ifdef SIGNAL_TUNE_PHASE_ORCHESTRAL
/* 4-zone 5-limit Just Intonation Phase Orchestral chime:
 *   When PHASE_ENGINE_ENABLED is active at runtime, movement_play_signal() shifts
 *   automatically across Emergence / Momentum / Active / Descent (2% Whisper).
 *   When Phase Engine is disabled, falls back to the Dawn Lydian bloom below. */
#define SIGNAL_TUNE_USES_RAW_SOURCE
static const signal_raw_step_t signal_raw_tune[] = {
    {480, 4}, {WATCH_BUZZER_PERIOD_REST, 1},
    {384, 4}, {WATCH_BUZZER_PERIOD_REST, 1},
    {341, 3}, {320, 7},
    {0, 0}
};
#endif // SIGNAL_TUNE_PHASE_ORCHESTRAL

#ifdef SIGNAL_TUNE_WESTMINSTER
/* Big Ben / Grand Sonnerie first-quarter chime (E7 - C7 - D7 - G6) */
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_E7, 10,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_C7, 10,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_D7, 10,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_G6, 18,
    0
};
#endif // SIGNAL_TUNE_WESTMINSTER

#ifdef SIGNAL_TUNE_CATHEDRAL_GONG
/* Breguet / Patek Cathedral Repeater twin-gong shimmer (5-limit 3/2 <-> 2/1 -> 1/1) */
#define SIGNAL_TUNE_USES_RAW_SOURCE
static const signal_raw_step_t signal_raw_tune[] = {
    {320, 1}, {240, 1}, {320, 1}, {240, 1}, {320, 2}, {480, 5},
    {WATCH_BUZZER_PERIOD_REST, 3},
    {320, 1}, {240, 1}, {320, 1}, {240, 1}, {480, 8},
    {0, 0}
};
#endif // SIGNAL_TUNE_CATHEDRAL_GONG

#ifdef SIGNAL_TUNE_KYOTO_YO
/* Japanese Yo pentatonic temple chime in exact 5-limit JI (1/1 -> 9/8 -> 4/3 -> 3/2 -> 2/1) */
#define SIGNAL_TUNE_USES_RAW_SOURCE
static const signal_raw_step_t signal_raw_tune[] = {
    {480, 4}, {WATCH_BUZZER_PERIOD_REST, 1},
    {427, 4}, {WATCH_BUZZER_PERIOD_REST, 1},
    {360, 4}, {WATCH_BUZZER_PERIOD_REST, 1},
    {320, 5}, {WATCH_BUZZER_PERIOD_REST, 1},
    {240, 8},
    {0, 0}
};
#endif // SIGNAL_TUNE_KYOTO_YO

#ifdef SIGNAL_TUNE_SHIPS_BELL
/* Maritime watch bell double-strike (paired fundamental + fifth) */
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_C8, 3,
    BUZZER_NOTE_G7, 5,
    BUZZER_NOTE_REST, 4,
    BUZZER_NOTE_C8, 3,
    BUZZER_NOTE_G7, 9,
    0
};
#endif // SIGNAL_TUNE_SHIPS_BELL

#ifdef SIGNAL_TUNE_APOLLO_QUINDAR
/* NASA Apollo Capcom Quindar intro/outro pair (exact 2525.3 Hz / 2475.2 Hz) */
#define SIGNAL_TUNE_USES_RAW_SOURCE
static const signal_raw_step_t signal_raw_tune[] = {
    {396, 12},
    {WATCH_BUZZER_PERIOD_REST, 6},
    {404, 12},
    {0, 0}
};
#endif // SIGNAL_TUNE_APOLLO_QUINDAR

#ifdef SIGNAL_TUNE_WHISPER_DROP
/* Hushed 2% duty-cycle stealth harmonic drop (5/4 -> 1/1) for office / air-gap use */
#define SIGNAL_TUNE_USES_RAW_SOURCE
#define SIGNAL_TUNE_FORCE_VOLUME WATCH_BUZZER_VOLUME_WHISPER
static const signal_raw_step_t signal_raw_tune[] = {
    {384, 3},
    {WATCH_BUZZER_PERIOD_REST, 2},
    {480, 5},
    {0, 0}
};
#endif // SIGNAL_TUNE_WHISPER_DROP

/* ============================================================================
 * CLASSIC & RETRO CHIMES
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

#ifdef SIGNAL_TUNE_ZELDA_SECRET
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_G6, 8,
    BUZZER_NOTE_F6SHARP_G6FLAT, 8,
    BUZZER_NOTE_D6SHARP_E6FLAT, 8,
    BUZZER_NOTE_A5, 8,
    BUZZER_NOTE_G5SHARP_A5FLAT, 8,
    BUZZER_NOTE_E6, 8,
    BUZZER_NOTE_G6SHARP_A6FLAT, 8,
    BUZZER_NOTE_C7, 20,
    0
};
#endif // SIGNAL_TUNE_ZELDA_SECRET

#ifdef SIGNAL_TUNE_MARIO_THEME
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_E6, 7,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_E6, 7,
    BUZZER_NOTE_REST, 10,
    BUZZER_NOTE_E6, 7,
    BUZZER_NOTE_REST, 11,
    BUZZER_NOTE_C6, 7,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E6, 7,
    BUZZER_NOTE_REST, 10,
    BUZZER_NOTE_G6, 8,
    BUZZER_NOTE_REST, 30,
    BUZZER_NOTE_G5, 8,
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

#ifdef SIGNAL_TUNE_KIM_POSSIBLE
/* Authentic Kimmunicator 4-chirp motif voiced for F-91W piezo */
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_G7, 6,
    BUZZER_NOTE_G5, 2,
    BUZZER_NOTE_REST, 5,
    BUZZER_NOTE_G7, 6,
    BUZZER_NOTE_G5, 2,
    BUZZER_NOTE_REST, 5,
    BUZZER_NOTE_A7SHARP_B7FLAT, 6,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_G7, 6,
    BUZZER_NOTE_G5, 2,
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
    BUZZER_NOTE_D8, 6,
    0
};
#endif // SIGNAL_TUNE_POWER_RANGERS

#ifdef SIGNAL_TUNE_LAYLA
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_A6, 5,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_C7, 5,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_D7, 5,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_F7, 5,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_D7, 5,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_C7, 5,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_D7, 20,
    0
};
#endif // SIGNAL_TUNE_LAYLA

#ifdef SIGNAL_TUNE_HARRY_POTTER_SHORT
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_B5, 12,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E6, 12,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_G6, 6,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_F6SHARP_G6FLAT, 6,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E6, 16,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B6, 8,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_A6, 24,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_F6SHARP_G6FLAT, 24,
    0
};
#endif // SIGNAL_TUNE_HARRY_POTTER_SHORT

#ifdef SIGNAL_TUNE_HARRY_POTTER_LONG
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_B5, 12,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E6, 12,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_G6, 6,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_F6SHARP_G6FLAT, 6,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E6, 16,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B6, 8,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_A6, 24,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_F6SHARP_G6FLAT, 24,
    BUZZER_NOTE_REST, 1,

    BUZZER_NOTE_E6, 12,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_G6, 6,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_F6SHARP_G6FLAT, 6,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_D6SHARP_E6FLAT, 16,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_F6, 8,
    BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B5, 24,

    0
};
#endif // SIGNAL_TUNE_HARRY_POTTER_LONG

#ifdef SIGNAL_TUNE_JURASSIC_PARK
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_B6, 7,
    BUZZER_NOTE_REST, 5,
    BUZZER_NOTE_A6SHARP_B6FLAT, 7,
    BUZZER_NOTE_REST, 5,
    BUZZER_NOTE_B6, 13,
    BUZZER_NOTE_REST, 10,
    BUZZER_NOTE_F6SHARP_G6FLAT, 13,
    BUZZER_NOTE_REST, 10,
    BUZZER_NOTE_E6, 13,
    BUZZER_NOTE_REST, 12,
    BUZZER_NOTE_B6, 7,
    BUZZER_NOTE_REST, 5,
    BUZZER_NOTE_A6SHARP_B6FLAT, 7,
    BUZZER_NOTE_REST, 5,
    BUZZER_NOTE_B6, 13,
    BUZZER_NOTE_REST, 10,
    BUZZER_NOTE_F6SHARP_G6FLAT, 13,
    BUZZER_NOTE_REST, 10,
    BUZZER_NOTE_E6, 16,
    0
};
#endif // SIGNAL_TUNE_JURASSIC_PARK

#ifdef SIGNAL_TUNE_EVANGELION
/* A Cruel Angel's Thesis opening phrase lifted into piezo sweet spot */
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_C6, 10,
    BUZZER_NOTE_REST, 4,
    BUZZER_NOTE_D6SHARP_E6FLAT, 10,
    BUZZER_NOTE_REST, 4,
    BUZZER_NOTE_F6, 10,
    BUZZER_NOTE_REST, 4,
    BUZZER_NOTE_D6SHARP_E6FLAT, 10,
    BUZZER_NOTE_REST, 4,
    BUZZER_NOTE_F6, 6,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_F6, 6,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_F6, 6,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_A6SHARP_B6FLAT, 6,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_G6SHARP_A6FLAT, 6,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_G6, 4,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_F6, 6,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_G6, 14,
    0
};
#endif // SIGNAL_TUNE_EVANGELION

#ifdef SIGNAL_TUNE_NOKIA
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_E6, 8,
    BUZZER_NOTE_D6, 8,
    BUZZER_NOTE_F5SHARP_G5FLAT, 16,
    BUZZER_NOTE_G5SHARP_A5FLAT, 16,
    BUZZER_NOTE_REST, 4,
    BUZZER_NOTE_C6SHARP_D6FLAT, 8,
    BUZZER_NOTE_B5, 8,
    BUZZER_NOTE_D5, 16,
    BUZZER_NOTE_E5, 16,
    BUZZER_NOTE_REST, 4,
    0
};
#endif // SIGNAL_TUNE_NOKIA

#ifdef SIGNAL_TUNE_TETRIS
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_E6, 12,
    BUZZER_NOTE_B5, 6,
    BUZZER_NOTE_C6, 6,
    BUZZER_NOTE_D6, 12,
    BUZZER_NOTE_C6, 6,
    BUZZER_NOTE_B5, 6,
    BUZZER_NOTE_A5, 12,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_A5, 6,
    BUZZER_NOTE_C6, 6,
    BUZZER_NOTE_E6, 12,
    BUZZER_NOTE_D6, 6,
    BUZZER_NOTE_C6, 6,
    BUZZER_NOTE_B5, 12,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_C6, 6,
    BUZZER_NOTE_D6, 12,
    BUZZER_NOTE_E6, 12,
    BUZZER_NOTE_C6, 12,
    BUZZER_NOTE_A5, 12,
    BUZZER_NOTE_A5, 16,
    0
};
#endif // SIGNAL_TUNE_TETRIS

#ifdef SIGNAL_TUNE_IMPERIAL
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_G5, 12,
    BUZZER_NOTE_G5, 12,
    BUZZER_NOTE_G5, 12,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_D5SHARP_E5FLAT, 10,
    BUZZER_NOTE_A5SHARP_B5FLAT, 4,
    BUZZER_NOTE_G5, 12,
    BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_D5SHARP_E5FLAT, 10,
    BUZZER_NOTE_A5SHARP_B5FLAT, 4,
    BUZZER_NOTE_G5, 20,
    0
};
#endif // SIGNAL_TUNE_IMPERIAL

#ifdef SIGNAL_TUNE_POKEMON
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_C6, 6,
    BUZZER_NOTE_E6, 6,
    BUZZER_NOTE_G6, 6,
    BUZZER_NOTE_C7, 6,
    BUZZER_NOTE_E7, 6,
    BUZZER_NOTE_REST, 4,
    BUZZER_NOTE_G6, 6,
    BUZZER_NOTE_E6, 6,
    BUZZER_NOTE_C6, 10,
    0
};
#endif // SIGNAL_TUNE_POKEMON

#ifdef SIGNAL_TUNE_VICTORY
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_C6, 6,
    BUZZER_NOTE_C6, 6,
    BUZZER_NOTE_C6, 6,
    BUZZER_NOTE_C6, 12,
    BUZZER_NOTE_REST, 4,
    BUZZER_NOTE_G5SHARP_A5FLAT, 6,
    BUZZER_NOTE_A5SHARP_B5FLAT, 6,
    BUZZER_NOTE_C6, 20,
    0
};
#endif // SIGNAL_TUNE_VICTORY

#ifdef SIGNAL_TUNE_TRITONE
/* Crisp 3-note tri-tone chime (E7 -> B7 -> A7) */
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_E7, 6,
    BUZZER_NOTE_B7, 6,
    BUZZER_NOTE_A7, 14,
    0
};
#endif // SIGNAL_TUNE_TRITONE

#ifdef SIGNAL_TUNE_SOSUMI
/* Classic Mac Sosumi xylophone lifted 1 octave for F-91W piezo */
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_C7, 4,
    BUZZER_NOTE_G6, 4,
    BUZZER_NOTE_E6, 4,
    BUZZER_NOTE_C6, 8,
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
    BUZZER_NOTE_REST, 8,
    BUZZER_NOTE_E6, 6,
    BUZZER_NOTE_G6, 6,
    BUZZER_NOTE_E6, 6,
    BUZZER_NOTE_G6, 6,
    0
};
#endif // SIGNAL_TUNE_OLDPHONE

#ifdef SIGNAL_TUNE_MGS_ALERT
/* Iconic 2-note exclamation alert stab (G6 -> D7) */
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_G6, 4,
    BUZZER_NOTE_D7, 12,
    0
};
#endif // SIGNAL_TUNE_MGS_ALERT

#ifdef SIGNAL_TUNE_SONIC
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_E6, 3,
    BUZZER_NOTE_G6, 3,
    BUZZER_NOTE_C7, 6,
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
    BUZZER_NOTE_C5, 4,
    0
};
#endif // SIGNAL_TUNE_PACMAN

#ifdef SIGNAL_TUNE_WINERROR
/* Classic error chord lifted 2 octaves from inaudible C4/G3 to C6/G5 */
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_C6, 8,
    BUZZER_NOTE_G5, 8,
    BUZZER_NOTE_C6, 12,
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
