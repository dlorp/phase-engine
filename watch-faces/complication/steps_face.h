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

/*
 * Standalone Steps & Active Walking Bouts Face
 *
 * Works with OR without PHASE_ENGINE_ENABLED so non-Phase users in the Web Builder
 * can track walking bout minutes, bounded step counts, live cadence, and 7-day history.
 *
 * Classic-LCD Pos 0/1 safe pages (ALARM cycles):
 *   bt : Walking / Active Bout Minutes today (primary rock-solid metric)
 *   St : Bounded Step Estimate today (persistence-gated, rejects typing/gestures)
 *   CA : Live Cadence (steps/min during active walking bout, "--" when still)
 *   LO : 7-Day History (long-press ALARM cycles days 1..7 ago; short-press toggles bt/St)
 */

#ifndef STEPS_FACE_H_
#define STEPS_FACE_H_

#include "movement.h"

typedef struct {
    uint8_t page;        // 0=bt, 1=St, 2=CA, 3=LO
    uint8_t hist_day;    // 1..7 days ago on LO page
    bool    hist_steps;  // false=show bout min, true=show steps on LO page
} steps_face_state_t;

void steps_face_setup(uint8_t watch_face_index, void **context_ptr);
void steps_face_activate(void *context);
bool steps_face_loop(movement_event_t event, void *context);
void steps_face_resign(void *context);

#define steps_face ((const watch_face_t){ \
    steps_face_setup, \
    steps_face_activate, \
    steps_face_loop, \
    steps_face_resign, \
    NULL, \
})

#endif // STEPS_FACE_H_
