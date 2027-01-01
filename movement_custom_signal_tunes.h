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
 * Hourly chime & Sonnerie tunes for Second Movement / Phase Engine.
 *
 * Timing reference: 64 Hz TC0 tick (1 tick = 15.625 ms, 64 ticks = 1.000 s).
 * Hardware acoustics (SAM L22 TCC0 + 14 mH boost inductor + F-91W piezo backplate):
 *   - Peak duty stays <= 25% (safe for the 14 mH flyback inductor; cancels 4f while
 *     putting 2f at -3 dB right into the F-91W piezo's 2.0-4.5 kHz sweet spot).
 *   - Enveloped Sonnerie chimes (SIGNAL_TUNE_USES_ENV_SOURCE) step TCC0 CCBUF
 *     glitch-free at 64 Hz (25% -> 1% cathedral gong decay, or 2% -> 25% -> 1%
 *     inverted Glass Armonica swell) for natural acoustic decay and ~3x lower battery draw.
 *   - Hour-aware Sonnerie chimes (SIGNAL_TUNE_HOUR_AWARE) strike 1 pure resonant gong
 *     on ordinary hours, a paired 2-gong ting-tang at 6 AM / 6 PM / 12 AM, and a full
 *     cathedral Sonnerie at 12 PM Noon.
 *   - Zero extra Flash is linked for unselected tunes.
 */

typedef struct {
    uint16_t period_us;
    uint8_t  ticks;
} signal_raw_step_t;

typedef enum {
    SIGNAL_ENV_FLAT = 0,       /* constant 25% duty */
    SIGNAL_ENV_BELL_DECAY = 1, /* exponential 25% -> 1% struck cathedral gong decay */
    SIGNAL_ENV_BOWL_SWELL = 2, /* inverted 2% -> 25% -> 1% bowed Glass Armonica swell */
    SIGNAL_ENV_TICK_3PCT = 3   /* delicate 3% mechanical escapement tick/tock */
} signal_env_mode_t;

typedef struct {
    uint16_t period_us;  /* 0 = REST */
    uint8_t  ticks;      /* 64 Hz ticks; 0 = terminator */
    uint8_t  env_mode;   /* signal_env_mode_t */
    int8_t   glide0;     /* optional tick-0 period_us offset for wire-tension glide */
} signal_env_note_t;

/* ============================================================================
 * HOUR-AWARE HOROLOGICAL SONNERIE CHIMES (TCC0 64 Hz BELL DECAY ENGINE)
 * ============================================================================ */

#ifdef SIGNAL_TUNE_SONNERIE_PATEK
/* Patek Cathedral Sonnerie (Hour-Aware G6 5-Limit JI, 1172..2342 Hz):
 *   Regular hour : 1 pure singing G6 cathedral gong (406 ms decay)
 *   6:00 AM Dawn : 2-gong rising D6 -> G6 tang-ting
 *   12:00 PM Noon: Full Ref. 6301P 4-strike cathedral Sonnerie (D6-G6-B6-D7)
 *   6:00 PM / 00 : 2-gong resolving B6 -> G6 ting-tang */
#define SIGNAL_TUNE_USES_ENV_SOURCE
#define SIGNAL_TUNE_HOUR_AWARE
static const signal_env_note_t _sonnerie_regular[] = {
    {640, 26, SIGNAL_ENV_BELL_DECAY, -4},
    {0, 0, 0, 0}
};
static const signal_env_note_t _sonnerie_dawn[] = {
    {853, 16, SIGNAL_ENV_BELL_DECAY, -5}, {0, 3, 0, 0},
    {640, 26, SIGNAL_ENV_BELL_DECAY, -4},
    {0, 0, 0, 0}
};
static const signal_env_note_t _sonnerie_noon[] = {
    {853, 14, SIGNAL_ENV_BELL_DECAY, -5}, {0, 2, 0, 0},
    {640, 14, SIGNAL_ENV_BELL_DECAY, -4}, {0, 2, 0, 0},
    {512, 14, SIGNAL_ENV_BELL_DECAY, -3}, {0, 3, 0, 0},
    {427, 26, SIGNAL_ENV_BELL_DECAY, -3},
    {0, 0, 0, 0}
};
static const signal_env_note_t _sonnerie_dusk[] = {
    {512, 15, SIGNAL_ENV_BELL_DECAY, -3}, {0, 3, 0, 0},
    {640, 28, SIGNAL_ENV_BELL_DECAY, -4},
    {0, 0, 0, 0}
};
static const signal_env_note_t *const signal_sonnerie_tiers[4] = {
    _sonnerie_regular, _sonnerie_dawn, _sonnerie_noon, _sonnerie_dusk
};
#endif // SIGNAL_TUNE_SONNERIE_PATEK

#ifdef SIGNAL_TUNE_SONNERIE_ORIN
/* Credor Orin Altar Bell (Hour-Aware F6 0.00c Exact-Integer JI, 1389..2778 Hz):
 *   Regular hour : 1 monumental F6 orin bell (469 ms yoin decay)
 *   6:00 AM Dawn : F6 [ma] C7 rising fifth
 *   12:00 PM Noon: F6 [ma] C7 [ma] F7 radiant zenith
 *   6:00 PM / 00 : C7 [ma] F6 (500 ms evening yoin) */
#define SIGNAL_TUNE_USES_ENV_SOURCE
#define SIGNAL_TUNE_HOUR_AWARE
static const signal_env_note_t _sonnerie_regular[] = {
    {720, 30, SIGNAL_ENV_BELL_DECAY, 0},
    {0, 0, 0, 0}
};
static const signal_env_note_t _sonnerie_dawn[] = {
    {720, 20, SIGNAL_ENV_BELL_DECAY, 0}, {0, 5, 0, 0},
    {480, 28, SIGNAL_ENV_BELL_DECAY, 0},
    {0, 0, 0, 0}
};
static const signal_env_note_t _sonnerie_noon[] = {
    {720, 16, SIGNAL_ENV_BELL_DECAY, 0}, {0, 4, 0, 0},
    {480, 16, SIGNAL_ENV_BELL_DECAY, 0}, {0, 4, 0, 0},
    {360, 28, SIGNAL_ENV_BELL_DECAY, 0},
    {0, 0, 0, 0}
};
static const signal_env_note_t _sonnerie_dusk[] = {
    {480, 20, SIGNAL_ENV_BELL_DECAY, 0}, {0, 6, 0, 0},
    {720, 32, SIGNAL_ENV_BELL_DECAY, 0},
    {0, 0, 0, 0}
};
static const signal_env_note_t *const signal_sonnerie_tiers[4] = {
    _sonnerie_regular, _sonnerie_dawn, _sonnerie_noon, _sonnerie_dusk
};
#endif // SIGNAL_TUNE_SONNERIE_ORIN

#ifdef SIGNAL_TUNE_SONNERIE_ARMONICA
/* Glass Armonica Crystal Bowl (Hour-Aware Inverted Slow Swell 2%->25%->1%, 0.00c JI):
 *   Zero attack click, zero L1 shock transient; pure breathing crystal resonance.
 *   Regular hour : 1 swelling F6 (1389 Hz) crystal bowl
 *   6:00 AM Dawn : Bb5 -> F6 morning inhale
 *   12:00 PM Noon: Bb5 -> D6 -> F6 midday crystal triad
 *   6:00 PM / 00 : F6 -> Bb5 evening exhale */
#define SIGNAL_TUNE_USES_ENV_SOURCE
#define SIGNAL_TUNE_HOUR_AWARE
static const signal_env_note_t _sonnerie_regular[] = {
    {720, 28, SIGNAL_ENV_BOWL_SWELL, 0},
    {0, 0, 0, 0}
};
static const signal_env_note_t _sonnerie_dawn[] = {
    {1080, 18, SIGNAL_ENV_BOWL_SWELL, 0},
    {720,  28, SIGNAL_ENV_BOWL_SWELL, 0},
    {0, 0, 0, 0}
};
static const signal_env_note_t _sonnerie_noon[] = {
    {1080, 18, SIGNAL_ENV_BOWL_SWELL, 0},
    {864,  18, SIGNAL_ENV_BOWL_SWELL, 0},
    {720,  28, SIGNAL_ENV_BOWL_SWELL, 0},
    {0, 0, 0, 0}
};
static const signal_env_note_t _sonnerie_dusk[] = {
    {720,  20, SIGNAL_ENV_BOWL_SWELL, 0},
    {1080, 32, SIGNAL_ENV_BOWL_SWELL, 0},
    {0, 0, 0, 0}
};
static const signal_env_note_t *const signal_sonnerie_tiers[4] = {
    _sonnerie_regular, _sonnerie_dawn, _sonnerie_noon, _sonnerie_dusk
};
#endif // SIGNAL_TUNE_SONNERIE_ARMONICA

#ifdef SIGNAL_TUNE_SONNERIE_REGULATOR
/* Alpine Observatory Regulator (Hour-Aware 3% Escapement Prelude + Pure 3:2 Fifths):
 *   Delicate 4 Hz (28,800 vph) tick...tock mechanical prelude unlocking Pythagorean-JI bells. */
#define SIGNAL_TUNE_USES_ENV_SOURCE
#define SIGNAL_TUNE_HOUR_AWARE
static const signal_env_note_t _sonnerie_regular[] = {
    {400, 1, SIGNAL_ENV_TICK_3PCT, 0}, {0, 7, 0, 0},
    {480, 1, SIGNAL_ENV_TICK_3PCT, 0}, {0, 7, 0, 0},
    {1152, 24, SIGNAL_ENV_BELL_DECAY, 0},
    {0, 0, 0, 0}
};
static const signal_env_note_t _sonnerie_dawn[] = {
    {400, 1, SIGNAL_ENV_TICK_3PCT, 0}, {0, 7, 0, 0},
    {480, 1, SIGNAL_ENV_TICK_3PCT, 0}, {0, 7, 0, 0},
    {1152, 13, SIGNAL_ENV_BELL_DECAY, 0}, {0, 2, 0, 0},
    {768,  24, SIGNAL_ENV_BELL_DECAY, 0},
    {0, 0, 0, 0}
};
static const signal_env_note_t _sonnerie_noon[] = {
    {400, 1, SIGNAL_ENV_TICK_3PCT, 0}, {0, 7, 0, 0},
    {480, 1, SIGNAL_ENV_TICK_3PCT, 0}, {0, 7, 0, 0},
    {1152, 13, SIGNAL_ENV_BELL_DECAY, 0}, {0, 2, 0, 0},
    {864,  13, SIGNAL_ENV_BELL_DECAY, 0}, {0, 2, 0, 0},
    {768,  24, SIGNAL_ENV_BELL_DECAY, 0},
    {0, 0, 0, 0}
};
static const signal_env_note_t _sonnerie_dusk[] = {
    {400, 1, SIGNAL_ENV_TICK_3PCT, 0}, {0, 7, 0, 0},
    {480, 1, SIGNAL_ENV_TICK_3PCT, 0}, {0, 7, 0, 0},
    {768,  14, SIGNAL_ENV_BELL_DECAY, 0}, {0, 3, 0, 0},
    {1152, 28, SIGNAL_ENV_BELL_DECAY, 0},
    {0, 0, 0, 0}
};
static const signal_env_note_t *const signal_sonnerie_tiers[4] = {
    _sonnerie_regular, _sonnerie_dawn, _sonnerie_noon, _sonnerie_dusk
};
#endif // SIGNAL_TUNE_SONNERIE_REGULATOR

/* ============================================================================
 * HOROLOGICAL & ORCHESTRAL SINGLE-VOICE CHIMES
 * ============================================================================ */

#ifdef SIGNAL_TUNE_PHASE_ORCHESTRAL
/* Phase-Zone 4-Mode Cathedral Bell Suite (uniform volume, decaying TCC0 gongs):
 *   Shifts with live Phase Engine zone (Emergence / Momentum / Active / Descent);
 *   falls back to D6-G6-B6 cathedral sunrise when Phase Engine is off. */
#define SIGNAL_TUNE_USES_ENV_SOURCE
static const signal_env_note_t signal_env_tune[] = {
    {853, 16, SIGNAL_ENV_BELL_DECAY, -5}, {0, 3, 0, 0},
    {640, 15, SIGNAL_ENV_BELL_DECAY, -4}, {0, 3, 0, 0},
    {512, 25, SIGNAL_ENV_BELL_DECAY, -3},
    {0, 0, 0, 0}
};
#endif // SIGNAL_TUNE_PHASE_ORCHESTRAL

#ifdef SIGNAL_TUNE_WESTMINSTER
/* Big Ben / Grand Sonnerie first-quarter chime (E7 - C7 - D7 - G6) with bell decay */
#define SIGNAL_TUNE_USES_ENV_SOURCE
static const signal_env_note_t signal_env_tune[] = {
    {379, 15, SIGNAL_ENV_BELL_DECAY, 0}, {0, 2, 0, 0},
    {478, 15, SIGNAL_ENV_BELL_DECAY, 0}, {0, 2, 0, 0},
    {426, 15, SIGNAL_ENV_BELL_DECAY, 0}, {0, 2, 0, 0},
    {638, 28, SIGNAL_ENV_BELL_DECAY, 0},
    {0, 0, 0, 0}
};
#endif // SIGNAL_TUNE_WESTMINSTER

#ifdef SIGNAL_TUNE_CATHEDRAL_GONG
/* Breguet Minute Repeater Ting-Tang twin-gong with wire tension pitch-relaxation (Eb6 4:5:6 JI) */
#define SIGNAL_TUNE_USES_ENV_SOURCE
static const signal_env_note_t signal_env_tune[] = {
    {640, 10, SIGNAL_ENV_BELL_DECAY, -4}, {0, 1, 0, 0},
    {800, 14, SIGNAL_ENV_BELL_DECAY, -5}, {0, 4, 0, 0},
    {533, 24, SIGNAL_ENV_BELL_DECAY, -3},
    {0, 0, 0, 0}
};
#endif // SIGNAL_TUNE_CATHEDRAL_GONG

#ifdef SIGNAL_TUNE_KYOTO_YO
/* Japanese Yo pentatonic temple chime in exact 5-limit JI with TCC0 bell decay */
#define SIGNAL_TUNE_USES_ENV_SOURCE
static const signal_env_note_t signal_env_tune[] = {
    {720, 11, SIGNAL_ENV_BELL_DECAY, 0}, {0, 2, 0, 0},
    {640, 11, SIGNAL_ENV_BELL_DECAY, 0}, {0, 2, 0, 0},
    {540, 11, SIGNAL_ENV_BELL_DECAY, 0}, {0, 2, 0, 0},
    {480, 24, SIGNAL_ENV_BELL_DECAY, 0},
    {0, 0, 0, 0}
};
#endif // SIGNAL_TUNE_KYOTO_YO

#ifdef SIGNAL_TUNE_SHIPS_BELL
/* Maritime watch bell double-strike (paired brass fundamental + fifth) with bell decay */
#define SIGNAL_TUNE_USES_ENV_SOURCE
static const signal_env_note_t signal_env_tune[] = {
    {478, 12, SIGNAL_ENV_BELL_DECAY, -3}, {0, 2, 0, 0},
    {319, 14, SIGNAL_ENV_BELL_DECAY, -2}, {0, 5, 0, 0},
    {478, 12, SIGNAL_ENV_BELL_DECAY, -3}, {0, 2, 0, 0},
    {319, 22, SIGNAL_ENV_BELL_DECAY, -2},
    {0, 0, 0, 0}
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
#if !defined(SIGNAL_TUNE_USES_RAW_SOURCE) && !defined(SIGNAL_TUNE_USES_ENV_SOURCE) && !defined(SIGNAL_TUNE_DEFINED)
#define SIGNAL_TUNE_DEFINED
int8_t signal_tune[] = {
    BUZZER_NOTE_C8, 5,
    BUZZER_NOTE_REST, 6,
    BUZZER_NOTE_C8, 5,
    0
};
#endif
