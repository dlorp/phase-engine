/*
 * MIT License
 *
 * Copyright (c) 2022 Joey Castillo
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

#ifndef MOVEMENT_CONFIG_H_
#define MOVEMENT_CONFIG_H_

/* ===== EXPERIMENTAL FEATURES ===== */

/* Phase Engine: Context-aware circadian rhythm tracking
 * 
 * Enables the Phase Watch system - real-time circadian alignment scoring
 * based on time of day, season, activity, temperature, and light exposure.
 * 
 * Flash impact: ~15.1 KB (homebase table + metrics/sensor/phase engine)
 * RAM impact: ~1.8 KB (phase, metrics, sensor, sleep telemetry state)
 * 
 * See lib/phase/README.md for documentation.
 * 
 * NOTE: Disabled by default for backward compatibility.
 *       Enable via Makefile: make BOARD=... DISPLAY=... PHASE_ENGINE_ENABLED=1
 *       Or uncomment below:
 */
// #define PHASE_ENGINE_ENABLED

/* ===== END EXPERIMENTAL FEATURES ===== */

#include "movement_faces.h"

const watch_face_t watch_faces[] = {
    // PRIMARY FACES
    wyoscan_face,               // 0: Always visible
    clock_face,                 // 1: Main clock (long-press ALARM -> playlist when PE enabled)
    timer_face,                 // 2: Countdown
    fast_stopwatch_face,        // 3: Quick timing
    advanced_alarm_face,        // 4: 16 alarms with day modes
    steps_face,                 // 5: Walking/active bouts & bounded steps (standalone)
    sleep_tracker_face,         // 6: Sleep review
    circadian_score_face,       // 7: Circadian alignment
    oracle_face,                // 8: Daily 2-word reading
    world_clock_face,           // 9: Timezone
    moon_phase_face,            // 10: Lunar phase
    sunrise_sunset_face,        // 11: Solar timing

    // SECONDARY FACES (Long-press MODE from face 0)
    comms_face,                 // 12: Phase telemetry export & optical/serial config RX
    lis2dw_monitor_face,        // 13: Accelerometer data
#ifdef HAS_IR_SENSOR
    light_sensor_face,          // 14: Light sensor data
#endif
    voltage_face,               // 15 (or 14): Battery voltage
    settings_face,              // 16 (or 15): Configuration
    bench_debug_face,           // 17 (or 16): On-wrist hardware & audio diagnostic bench

#ifdef PHASE_ENGINE_ENABLED
    // TERTIARY FACES (Long-press ALARM from face 0: centralized Routine + rolling Phase zones)
    routine_face,               // Centralized Phase Horizon Ribbon, Anchors, Drift, Baseline & SC editor
    emergence_face,             // Emergence (morning zone)
    momentum_face,              // Momentum (mid-morning zone)
    active_face,                // Active (peak day zone)
    descent_face,               // Descent (evening wind-down zone)
#endif
};

#define MOVEMENT_NUM_FACES (sizeof(watch_faces) / sizeof(watch_face_t))

/* Contiguous tier boundaries: [Primary | Secondary | Tertiary].
 * Set an index to 0 to disable that tier.
 */
#define MOVEMENT_SECONDARY_FACE_INDEX 12
#define MOVEMENT_CLOCK_FACE_INDEX 1

#ifdef PHASE_ENGINE_ENABLED
#define MOVEMENT_TERTIARY_FACE_INDEX (MOVEMENT_NUM_FACES - 5)
#define PHASE_ROUTINE_FACE_INDEX        (MOVEMENT_TERTIARY_FACE_INDEX + 0)
#define PHASE_ZONE_FACE_EMERGENCE_INDEX (MOVEMENT_TERTIARY_FACE_INDEX + 1)
#define PHASE_ZONE_FACE_MOMENTUM_INDEX  (MOVEMENT_TERTIARY_FACE_INDEX + 2)
#define PHASE_ZONE_FACE_ACTIVE_INDEX    (MOVEMENT_TERTIARY_FACE_INDEX + 3)
#define PHASE_ZONE_FACE_DESCENT_INDEX   (MOVEMENT_TERTIARY_FACE_INDEX + 4)
#else
#define MOVEMENT_TERTIARY_FACE_INDEX 0
#endif

/* Custom hourly chime & wake alarm tunes. Check movement_custom_signal_tunes.h & movement_alarm_tunes.h. */
#ifdef PHASE_ENGINE_ENABLED
#define SIGNAL_TUNE_SONNERIE_PATEK
#define ALARM_TUNE_LYDIAN_LADDER
#define SMART_ALARM_TUNE_SONNERIE_DAWN
#else
#define SIGNAL_TUNE_DEFAULT
#define ALARM_TUNE_CLASSIC
#define SMART_ALARM_TUNE_FAIRY_FOUNTAIN
#endif

/* Determines the intensity of the led colors
 * Set a hex value 0-15 with 0x0 being off and 0xF being max intensity
 * 
 * Standard boards (red/green/blue PCBs) have bicolor red/green LED only.
 * Default to green for simplicity and compatibility.
 */
#define MOVEMENT_DEFAULT_RED_COLOR 0x0
#define MOVEMENT_DEFAULT_GREEN_COLOR 0xF
#define MOVEMENT_DEFAULT_BLUE_COLOR 0x0

/* Set to true for 24h mode or false for 12h mode */
#define MOVEMENT_DEFAULT_24H_MODE false

/* Enable or disable the sound on mode button press */
#define MOVEMENT_DEFAULT_BUTTON_SOUND true

#define MOVEMENT_DEFAULT_BUTTON_VOLUME WATCH_BUZZER_VOLUME_SOFT
#define MOVEMENT_DEFAULT_SIGNAL_VOLUME WATCH_BUZZER_VOLUME_LOUD
#define MOVEMENT_DEFAULT_ALARM_VOLUME WATCH_BUZZER_VOLUME_LOUD

/* Set the timeout before switching back to the main watch face
 * Valid values are:
 * 0: 60 seconds
 * 1: 2 minutes
 * 2: 5 minutes
 * 3: 30 minutes
 */
#define MOVEMENT_DEFAULT_TIMEOUT_INTERVAL 0

/* Set the timeout before switching to low energy mode
 * Valid values are:
 * 0: Never
 * 1: 10 minutes
 * 2: 1 hour
 * 3: 2 hours
 * 4: 6 hours
 * 5: 12 hours
 * 6: 1 day
 * 7: 7 days
 */
#define MOVEMENT_DEFAULT_LOW_ENERGY_INTERVAL 2

/* Set the led duration
 * Valid values are:
 * 0: No LED
 * 1: 1 second
 * 2: 3 seconds
 * 3: 5 seconds
 */
#define MOVEMENT_DEFAULT_LED_DURATION 1

/* Optionally debounce button presses (disable by default).
 * A value of 4 is a good starting point if you have issues
 * with multiple button presses firing.
*/
#define MOVEMENT_DEBOUNCE_TICKS 0

#endif // MOVEMENT_CONFIG_H_
