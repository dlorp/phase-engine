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

#pragma once

/*
 * Compiled wake alarm and smart-alarm chimes for Second Movement / Phase Engine.
 *
 * Zero flash overhead for unselected tunes: only the active ALARM_TUNE_* and
 * SMART_ALARM_TUNE_* macros defined in movement_config.h are linked.
 *
 * Enveloped chimes use the 64 Hz TCC0 bell-decay / bowl-swell engine (<= 25%
 * inductor-safe peak duty) with a compact cycle repeater so rich multi-cycle
 * wake chimes cost < 80 bytes of flash.
 */

typedef struct {
    const signal_env_note_t *notes;
    uint8_t repeats;
} alarm_env_loop_t;

/* ============================================================================
 * PRIMARY WAKE ALARM CHIME (ALARM_TUNE_*)
 * Plays in movement_play_alarm(), alarm_face, advanced_alarm_face, and
 * future perfect_alarm_face. Defaults to built-in 10-round Casio C8 (CLASSIC).
 * ============================================================================ */

#if defined(ALARM_TUNE_LYDIAN_LADDER)
/* 3-stage sensory wake ladder: warm Lydian bell triad -> piezo backstop */
#define ALARM_TUNE_USES_ENV_SOURCE 1
#define ALARM_TUNE_CUSTOM_ACTIVE 1
static const signal_env_note_t _alarm_env_notes[] = {
    /* Stage 1: gentle 5-limit JI F6 -> C7 dawn pair */
    {720, 18, SIGNAL_ENV_BOWL_SWELL, 0}, {0, 4, 0, 0},
    {480, 20, SIGNAL_ENV_BELL_DECAY, 0}, {0, 10, 0, 0},
    /* Stage 2: ascending F6-A6-B6-C7 Lydian bell ladder */
    {720, 12, SIGNAL_ENV_BELL_DECAY, 0}, {0, 2, 0, 0},
    {576, 12, SIGNAL_ENV_BELL_DECAY, 0}, {0, 2, 0, 0},
    {512, 12, SIGNAL_ENV_BELL_DECAY, 0}, {0, 2, 0, 0},
    {480, 20, SIGNAL_ENV_BELL_DECAY, 0}, {0, 8, 0, 0},
    /* Stage 3: clear 4167 Hz F-91W piezo backstop triple-strike */
    {240, 4, SIGNAL_ENV_FLAT, 0}, {0, 3, 0, 0},
    {240, 4, SIGNAL_ENV_FLAT, 0}, {0, 3, 0, 0},
    {240, 6, SIGNAL_ENV_FLAT, 0}, {0, 24, 0, 0},
    {0, 0, 0, 0}
};
static const alarm_env_loop_t alarm_env_loop = { _alarm_env_notes, 4 };

#elif defined(ALARM_TUNE_SONNERIE_DAWN)
/* Patek Cathedral Dawn wake: D6-G6 pair followed by D6-G6-B6-D7 cathedral Sonnerie */
#define ALARM_TUNE_USES_ENV_SOURCE 1
#define ALARM_TUNE_CUSTOM_ACTIVE 1
static const signal_env_note_t _alarm_env_notes[] = {
    {853, 14, SIGNAL_ENV_BELL_DECAY, -5}, {0, 2, 0, 0},
    {640, 18, SIGNAL_ENV_BELL_DECAY, -4}, {0, 8, 0, 0},
    {853, 12, SIGNAL_ENV_BELL_DECAY, -5}, {0, 2, 0, 0},
    {640, 12, SIGNAL_ENV_BELL_DECAY, -4}, {0, 2, 0, 0},
    {512, 12, SIGNAL_ENV_BELL_DECAY, -3}, {0, 2, 0, 0},
    {427, 24, SIGNAL_ENV_BELL_DECAY, -3}, {0, 22, 0, 0},
    {0, 0, 0, 0}
};
static const alarm_env_loop_t alarm_env_loop = { _alarm_env_notes, 5 };

#elif defined(ALARM_TUNE_ORIN_DAWN)
/* Credor Orin Altar Bell wake: resonant F6 -> C7 -> F7 singing bronze decay */
#define ALARM_TUNE_USES_ENV_SOURCE 1
#define ALARM_TUNE_CUSTOM_ACTIVE 1
static const signal_env_note_t _alarm_env_notes[] = {
    {720, 18, SIGNAL_ENV_BELL_DECAY, 0}, {0, 4, 0, 0},
    {480, 18, SIGNAL_ENV_BELL_DECAY, 0}, {0, 4, 0, 0},
    {360, 28, SIGNAL_ENV_BELL_DECAY, 0}, {0, 24, 0, 0},
    {0, 0, 0, 0}
};
static const alarm_env_loop_t alarm_env_loop = { _alarm_env_notes, 6 };

#elif defined(ALARM_TUNE_ARMONICA_SWELL)
/* Glass Armonica bowed swell wake: 2% -> 25% -> 1% slow harmonic bloom */
#define ALARM_TUNE_USES_ENV_SOURCE 1
#define ALARM_TUNE_CUSTOM_ACTIVE 1
static const signal_env_note_t _alarm_env_notes[] = {
    {853, 24, SIGNAL_ENV_BOWL_SWELL, 0}, {0, 4, 0, 0},
    {569, 24, SIGNAL_ENV_BOWL_SWELL, 0}, {0, 4, 0, 0},
    {427, 30, SIGNAL_ENV_BOWL_SWELL, 0}, {0, 20, 0, 0},
    {0, 0, 0, 0}
};
static const alarm_env_loop_t alarm_env_loop = { _alarm_env_notes, 5 };

#elif defined(ALARM_TUNE_WESTMINSTER_WAKE)
/* Full 8-note Westminster Quarters wake phrase */
#define ALARM_TUNE_USES_ENV_SOURCE 1
#define ALARM_TUNE_CUSTOM_ACTIVE 1
static const signal_env_note_t _alarm_env_notes[] = {
    {758, 14, SIGNAL_ENV_BELL_DECAY, -3}, {0, 2, 0, 0},
    {956, 14, SIGNAL_ENV_BELL_DECAY, -4}, {0, 2, 0, 0},
    {851, 14, SIGNAL_ENV_BELL_DECAY, -4}, {0, 2, 0, 0},
    {1276, 22, SIGNAL_ENV_BELL_DECAY, -5}, {0, 8, 0, 0},
    {1276, 14, SIGNAL_ENV_BELL_DECAY, -5}, {0, 2, 0, 0},
    {851, 14, SIGNAL_ENV_BELL_DECAY, -4}, {0, 2, 0, 0},
    {758, 14, SIGNAL_ENV_BELL_DECAY, -3}, {0, 2, 0, 0},
    {956, 24, SIGNAL_ENV_BELL_DECAY, -4}, {0, 20, 0, 0},
    {0, 0, 0, 0}
};
static const alarm_env_loop_t alarm_env_loop = { _alarm_env_notes, 4 };

#elif defined(ALARM_TUNE_FAIRY_FOUNTAIN)
#define ALARM_TUNE_USES_SEQ 1
#define ALARM_TUNE_CUSTOM_ACTIVE 1
static int8_t alarm_custom_seq[] = {
    BUZZER_NOTE_B4, 8, BUZZER_NOTE_REST, 2, BUZZER_NOTE_E5, 8, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_A5, 8, BUZZER_NOTE_REST, 2, BUZZER_NOTE_B5, 8, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_B4, 5, BUZZER_NOTE_REST, 1, BUZZER_NOTE_E5, 5, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_A5, 5, BUZZER_NOTE_REST, 1, BUZZER_NOTE_B5, 5, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B5, 3, BUZZER_NOTE_REST, 1, BUZZER_NOTE_E6, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_A6, 3, BUZZER_NOTE_REST, 1, BUZZER_NOTE_B6, 4, BUZZER_NOTE_REST, 14,
    -24, 4,
    0
};

#elif defined(ALARM_TUNE_REVEILLE)
#define ALARM_TUNE_USES_SEQ 1
#define ALARM_TUNE_CUSTOM_ACTIVE 1
static int8_t alarm_custom_seq[] = {
    BUZZER_NOTE_G5, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_C6, 8, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E6, 5, BUZZER_NOTE_C6, 5, BUZZER_NOTE_G5, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E6, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_C6, 6, BUZZER_NOTE_E6, 5, BUZZER_NOTE_C6, 5, BUZZER_NOTE_G5, 6,
    BUZZER_NOTE_C6, 14, BUZZER_NOTE_REST, 18,
    -16, 4,
    0
};

#elif defined(ALARM_TUNE_CASIO_MELODY)
#define ALARM_TUNE_USES_SEQ 1
#define ALARM_TUNE_CUSTOM_ACTIVE 1
static int8_t alarm_custom_seq[] = {
    BUZZER_NOTE_E6, 5, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_G6, 5, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_A6, 6, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_G6, 5, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E6, 5, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_C6, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_D6, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E6, 12, BUZZER_NOTE_REST, 18,
    -16, 5,
    0
};

#elif defined(ALARM_TUNE_ZELDA_SECRET)
#define ALARM_TUNE_USES_SEQ 1
#define ALARM_TUNE_CUSTOM_ACTIVE 1
static int8_t alarm_custom_seq[] = {
    BUZZER_NOTE_G5, 6, BUZZER_NOTE_F5SHARP_G5FLAT, 6,
    BUZZER_NOTE_D5SHARP_E5FLAT, 6, BUZZER_NOTE_A4, 6,
    BUZZER_NOTE_G4SHARP_A4FLAT, 6, BUZZER_NOTE_E5, 6,
    BUZZER_NOTE_G5SHARP_A5FLAT, 6, BUZZER_NOTE_C6, 18,
    BUZZER_NOTE_REST, 22,
    -9, 5,
    0
};

#elif defined(ALARM_TUNE_EVANGELION)
#define ALARM_TUNE_USES_SEQ 1
#define ALARM_TUNE_CUSTOM_ACTIVE 1
static int8_t alarm_custom_seq[] = {
    BUZZER_NOTE_C6, 14, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_D6SHARP_E6FLAT, 14, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_F6, 10, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_D6SHARP_E6FLAT, 10, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_F6, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_F6, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_F6, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_A6SHARP_B6FLAT, 7, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_G6SHARP_A6FLAT, 7, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_G6, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_F6, 7, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_G6, 16, BUZZER_NOTE_REST, 20,
    -24, 3,
    0
};

#elif defined(ALARM_TUNE_NOKIA)
#define ALARM_TUNE_USES_SEQ 1
#define ALARM_TUNE_CUSTOM_ACTIVE 1
static int8_t alarm_custom_seq[] = {
    BUZZER_NOTE_E6, 6, BUZZER_NOTE_D6, 6,
    BUZZER_NOTE_F5SHARP_G5FLAT, 12, BUZZER_NOTE_G5SHARP_A5FLAT, 12,
    BUZZER_NOTE_C6SHARP_D6FLAT, 6, BUZZER_NOTE_B5, 6,
    BUZZER_NOTE_D5, 12, BUZZER_NOTE_E5, 12,
    BUZZER_NOTE_B5, 6, BUZZER_NOTE_A5, 6,
    BUZZER_NOTE_C5SHARP_D5FLAT, 12, BUZZER_NOTE_E5, 12,
    BUZZER_NOTE_A5, 22, BUZZER_NOTE_REST, 20,
    -14, 4,
    0
};

#else
/* Default ALARM_TUNE_CLASSIC: uses movement.c built-in 10-round Casio C8 alarm_tune[] */
#endif


/* ============================================================================
 * SMART / PROGRESSIVE ALARM CHIME (SMART_ALARM_TUNE_*)
 * Plays in movement_play_smart_alarm() for smart_alarm_face and future
 * perfect_alarm_face. Defaults to 3-phase accelerating Fairy Fountain harp.
 * ============================================================================ */

#if defined(SMART_ALARM_TUNE_LYDIAN_LADDER)
#define SMART_ALARM_TUNE_USES_ENV_SOURCE 1
static const signal_env_note_t _smart_alarm_env_notes[] = {
    {720, 20, SIGNAL_ENV_BOWL_SWELL, 0}, {0, 4, 0, 0},
    {480, 22, SIGNAL_ENV_BELL_DECAY, 0}, {0, 10, 0, 0},
    {720, 12, SIGNAL_ENV_BELL_DECAY, 0}, {0, 2, 0, 0},
    {576, 12, SIGNAL_ENV_BELL_DECAY, 0}, {0, 2, 0, 0},
    {512, 12, SIGNAL_ENV_BELL_DECAY, 0}, {0, 2, 0, 0},
    {480, 20, SIGNAL_ENV_BELL_DECAY, 0}, {0, 8, 0, 0},
    {240, 4, SIGNAL_ENV_FLAT, 0}, {0, 3, 0, 0},
    {240, 4, SIGNAL_ENV_FLAT, 0}, {0, 3, 0, 0},
    {240, 6, SIGNAL_ENV_FLAT, 0}, {0, 24, 0, 0},
    {0, 0, 0, 0}
};
static const alarm_env_loop_t smart_alarm_env_loop = { _smart_alarm_env_notes, 5 };

#elif defined(SMART_ALARM_TUNE_SONNERIE_DAWN)
#define SMART_ALARM_TUNE_USES_ENV_SOURCE 1
static const signal_env_note_t _smart_alarm_env_notes[] = {
    {853, 16, SIGNAL_ENV_BELL_DECAY, -5}, {0, 3, 0, 0},
    {640, 22, SIGNAL_ENV_BELL_DECAY, -4}, {0, 10, 0, 0},
    {853, 12, SIGNAL_ENV_BELL_DECAY, -5}, {0, 2, 0, 0},
    {640, 12, SIGNAL_ENV_BELL_DECAY, -4}, {0, 2, 0, 0},
    {512, 12, SIGNAL_ENV_BELL_DECAY, -3}, {0, 2, 0, 0},
    {427, 26, SIGNAL_ENV_BELL_DECAY, -3}, {0, 24, 0, 0},
    {0, 0, 0, 0}
};
static const alarm_env_loop_t smart_alarm_env_loop = { _smart_alarm_env_notes, 6 };

#elif defined(SMART_ALARM_TUNE_ORIN_DAWN)
#define SMART_ALARM_TUNE_USES_ENV_SOURCE 1
static const signal_env_note_t _smart_alarm_env_notes[] = {
    {720, 20, SIGNAL_ENV_BELL_DECAY, 0}, {0, 5, 0, 0},
    {480, 20, SIGNAL_ENV_BELL_DECAY, 0}, {0, 5, 0, 0},
    {360, 30, SIGNAL_ENV_BELL_DECAY, 0}, {0, 24, 0, 0},
    {0, 0, 0, 0}
};
static const alarm_env_loop_t smart_alarm_env_loop = { _smart_alarm_env_notes, 6 };

#elif defined(SMART_ALARM_TUNE_ARMONICA_SWELL)
#define SMART_ALARM_TUNE_USES_ENV_SOURCE 1
static const signal_env_note_t _smart_alarm_env_notes[] = {
    {853, 26, SIGNAL_ENV_BOWL_SWELL, 0}, {0, 4, 0, 0},
    {569, 26, SIGNAL_ENV_BOWL_SWELL, 0}, {0, 4, 0, 0},
    {427, 32, SIGNAL_ENV_BOWL_SWELL, 0}, {0, 22, 0, 0},
    {0, 0, 0, 0}
};
static const alarm_env_loop_t smart_alarm_env_loop = { _smart_alarm_env_notes, 5 };

#elif defined(SMART_ALARM_TUNE_WESTMINSTER_WAKE)
#define SMART_ALARM_TUNE_USES_ENV_SOURCE 1
static const signal_env_note_t _smart_alarm_env_notes[] = {
    {758, 14, SIGNAL_ENV_BELL_DECAY, -3}, {0, 2, 0, 0},
    {956, 14, SIGNAL_ENV_BELL_DECAY, -4}, {0, 2, 0, 0},
    {851, 14, SIGNAL_ENV_BELL_DECAY, -4}, {0, 2, 0, 0},
    {1276, 22, SIGNAL_ENV_BELL_DECAY, -5}, {0, 8, 0, 0},
    {1276, 14, SIGNAL_ENV_BELL_DECAY, -5}, {0, 2, 0, 0},
    {851, 14, SIGNAL_ENV_BELL_DECAY, -4}, {0, 2, 0, 0},
    {758, 14, SIGNAL_ENV_BELL_DECAY, -3}, {0, 2, 0, 0},
    {956, 24, SIGNAL_ENV_BELL_DECAY, -4}, {0, 20, 0, 0},
    {0, 0, 0, 0}
};
static const alarm_env_loop_t smart_alarm_env_loop = { _smart_alarm_env_notes, 4 };

#elif defined(SMART_ALARM_TUNE_CLASSIC)
#define SMART_ALARM_TUNE_USES_CLASSIC 1

#elif defined(SMART_ALARM_TUNE_REVEILLE)
#define SMART_ALARM_TUNE_USES_SEQ 1
static int8_t smart_alarm_custom_seq[] = {
    BUZZER_NOTE_G5, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_C6, 8, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E6, 5, BUZZER_NOTE_C6, 5, BUZZER_NOTE_G5, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E6, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_C6, 6, BUZZER_NOTE_E6, 5, BUZZER_NOTE_C6, 5, BUZZER_NOTE_G5, 6,
    BUZZER_NOTE_C6, 14, BUZZER_NOTE_REST, 18,
    -16, 4,
    0
};

#elif defined(SMART_ALARM_TUNE_CASIO_MELODY)
#define SMART_ALARM_TUNE_USES_SEQ 1
static int8_t smart_alarm_custom_seq[] = {
    BUZZER_NOTE_E6, 5, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_G6, 5, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_A6, 6, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_G6, 5, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E6, 5, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_C6, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_D6, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E6, 12, BUZZER_NOTE_REST, 18,
    -16, 5,
    0
};

#elif defined(SMART_ALARM_TUNE_ZELDA_SECRET)
#define SMART_ALARM_TUNE_USES_SEQ 1
static int8_t smart_alarm_custom_seq[] = {
    BUZZER_NOTE_G5, 6, BUZZER_NOTE_F5SHARP_G5FLAT, 6,
    BUZZER_NOTE_D5SHARP_E5FLAT, 6, BUZZER_NOTE_A4, 6,
    BUZZER_NOTE_G4SHARP_A4FLAT, 6, BUZZER_NOTE_E5, 6,
    BUZZER_NOTE_G5SHARP_A5FLAT, 6, BUZZER_NOTE_C6, 18,
    BUZZER_NOTE_REST, 22,
    -9, 5,
    0
};

#elif defined(SMART_ALARM_TUNE_EVANGELION)
#define SMART_ALARM_TUNE_USES_SEQ 1
static int8_t smart_alarm_custom_seq[] = {
    BUZZER_NOTE_C6, 14, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_D6SHARP_E6FLAT, 14, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_F6, 10, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_D6SHARP_E6FLAT, 10, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_F6, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_F6, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_F6, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_A6SHARP_B6FLAT, 7, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_G6SHARP_A6FLAT, 7, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_G6, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_F6, 7, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_G6, 16, BUZZER_NOTE_REST, 20,
    -24, 3,
    0
};

#elif defined(SMART_ALARM_TUNE_NOKIA)
#define SMART_ALARM_TUNE_USES_SEQ 1
static int8_t smart_alarm_custom_seq[] = {
    BUZZER_NOTE_E6, 6, BUZZER_NOTE_D6, 6,
    BUZZER_NOTE_F5SHARP_G5FLAT, 12, BUZZER_NOTE_G5SHARP_A5FLAT, 12,
    BUZZER_NOTE_C6SHARP_D6FLAT, 6, BUZZER_NOTE_B5, 6,
    BUZZER_NOTE_D5, 12, BUZZER_NOTE_E5, 12,
    BUZZER_NOTE_B5, 6, BUZZER_NOTE_A5, 6,
    BUZZER_NOTE_C5SHARP_D5FLAT, 12, BUZZER_NOTE_E5, 12,
    BUZZER_NOTE_A5, 22, BUZZER_NOTE_REST, 20,
    -14, 4,
    0
};

#else
/* Default SMART_ALARM_TUNE_FAIRY_FOUNTAIN: 3-phase progressive accelerating harp */
#define SMART_ALARM_TUNE_USES_SEQ 1
static int8_t smart_alarm_custom_seq[] = {
    /* Phase 1: Dreamy harp (B4-E5-A5-B5) */
    BUZZER_NOTE_B4, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_E5, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_A5, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_B5, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_B4, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_E5, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_A5, 10, BUZZER_NOTE_REST, 2,
    BUZZER_NOTE_B5, 10, BUZZER_NOTE_REST, 2,
    /* Phase 2: Building tempo */
    BUZZER_NOTE_B4, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E5, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_A5, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B5, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B4, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E5, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_A5, 6, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B5, 6, BUZZER_NOTE_REST, 1,
    /* Phase 3: Urgent octave jump (B5-E6-A6-B6) */
    BUZZER_NOTE_B5, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E6, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_A6, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B6, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B5, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_E6, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_A6, 3, BUZZER_NOTE_REST, 1,
    BUZZER_NOTE_B6, 3, BUZZER_NOTE_REST, 10,
    -48, 3,
    0
};
#endif
