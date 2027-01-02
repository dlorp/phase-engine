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
 * HDLS Centralized Routine & Empirical Baseline Face (Tertiary Head)
 *
 * Pages (ALARM cycles):
 *   PH : 12-Rail 24h Phase Horizon Ribbon (upper F/B = planned, lower E/C = actual, G = cursor)
 *   AL : Anchor Lock (hits today + 5A/3A mode)
 *   ER/SO/AC/dE/SL : Countdown to next Horarium pillar
 *   uE : Wake-elapsed time (HH:MM)
 *   dR : Winsorized Page CUSUM drift (minutes, or "----" in Days 0-3 Cold Start;
 *        long-press ALARM -> rE-bL Adopt New Baseline)
 *   bL : 14-day empirical Wake/Curfew median & JL Social Jetlag
 *   St / rA / SR : Empirical NPCRA Stability (IS), Relative Amplitude (RA), Phillips SRI
 *
 * Long-press ALARM from PH: enters on-wrist SC schedule editor (5A/3A, ER..SL, FR, cues).
 */

#ifndef ROUTINE_FACE_H_
#define ROUTINE_FACE_H_

#include "movement.h"

typedef struct {
    uint8_t page;
    uint8_t sub_idx;
    bool    editing;
    uint8_t edit_field;
    uint8_t adopt_flash_ticks;
    bool    blink_phase;
#ifdef PHASE_ENGINE_ENABLED
    routine_schedule_t edit_sched;
#endif
} routine_face_state_t;

void routine_face_setup(uint8_t watch_face_index, void **context_ptr);
void routine_face_activate(void *context);
bool routine_face_loop(movement_event_t event, void *context);
void routine_face_resign(void *context);

#define routine_face ((const watch_face_t){ \
    routine_face_setup, \
    routine_face_activate, \
    routine_face_loop, \
    routine_face_resign, \
    NULL, \
})

#endif // ROUTINE_FACE_H_
