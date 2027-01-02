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

#ifdef PHASE_ENGINE_ENABLED

#include "metric_sd.h"
#include "circadian_score.h"
#include <stddef.h>

// Sleep target: 8 hours = 480 minutes
#define SD_TARGET_MINUTES 480

uint8_t metric_sd_compute(const circadian_data_t *sleep_data, uint8_t deficits[3]) {
    // Null check for deficits array - return neutral if missing
    if (deficits == NULL) {
        return 50;
    }
    
    if (!sleep_data) {
        // No sleep data - return neutral score
        deficits[0] = deficits[1] = deficits[2] = 0;
        return 50;
    }
    
    // Calculate deficit for last 3 nights (most recent first)
    int16_t deficit[3];
    for (int i = 0; i < 3; i++) {
        // Access nights in reverse order (most recent = nights[0] after wraparound)
        // The circadian_data_t uses a circular buffer, so we need to account for that
        int night_idx = (sleep_data->write_index - 1 - i + 7) % 7;
        
        if (!sleep_data->nights[night_idx].valid) {
            // Invalid night - treat as no deficit
            deficit[i] = 0;
        } else {
            int16_t duration = sleep_data->nights[night_idx].duration_min;
            // Calculate deficit: positive when under-slept, zero when target met or exceeded
            // If duration >= target (well-rested), deficit = 0 (no penalty)
            // If duration < target (sleep-deprived), deficit = how many minutes short
            deficit[i] = (SD_TARGET_MINUTES - duration);
            if (deficit[i] < 0) deficit[i] = 0;  // No credit for oversleeping, just zero deficit
        }
        
        // Store packed deficit (divide by 4 with rounding to fit 0-100 range: 400 min deficit = 100)
        int16_t scaled = (deficit[i] + 2) / 4;
        deficits[i] = (scaled > 100) ? 100 : (uint8_t)scaled;
    }
    
    // Weighted sum over packed 0-100 deficits: night 0 (50%), night 1 (30%), night 2 (20%)
    int32_t weighted = ((int32_t)deficits[0] * 50 + (int32_t)deficits[1] * 30 + (int32_t)deficits[2] * 20) / 100;
    
    // Clamp to 0-100
    if (weighted > 100) weighted = 100;
    if (weighted < 0) weighted = 0;
    
    return (uint8_t)weighted;
}

#endif // PHASE_ENGINE_ENABLED
