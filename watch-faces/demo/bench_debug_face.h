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

#ifndef BENCH_DEBUG_FACE_H_
#define BENCH_DEBUG_FACE_H_

/*
 * Bench Debug Face
 *
 * Streamlined on-wrist hardware and firmware diagnostic bench for rapid testing
 * of chimes, wake alarms, LED smooth-fade / spectral profiles, battery load sag,
 * Sympathique crystal trim, BKUP[3] runtime flags, and LCD segment continuity.
 *
 * Controls:
 *   - Short LIGHT : Cycle diagnostic pages (AU, Ld, bU, Sn, SY, FL, LC)
 *   - Short ALARM : Trigger action on active page (fire audio, pulse LED, sag test, LCD test)
 *   - Long ALARM  : Step sub-item on multi-item pages (audio preset, LED preset)
 */

#include "movement.h"

typedef struct {
    uint8_t page;
    uint8_t audio_idx;
    uint8_t led_idx;
    bool lcd_all_on;
    bool led_active;
    uint16_t vcc_idle_mv;
    uint16_t vcc_load_mv;
} bench_debug_state_t;

void bench_debug_face_setup(uint8_t watch_face_index, void **context_ptr);
void bench_debug_face_activate(void *context);
bool bench_debug_face_loop(movement_event_t event, void *context);
void bench_debug_face_resign(void *context);

#define bench_debug_face ((const watch_face_t){ \
    bench_debug_face_setup, \
    bench_debug_face_activate, \
    bench_debug_face_loop, \
    bench_debug_face_resign, \
    NULL, \
})

#endif // BENCH_DEBUG_FACE_H_
