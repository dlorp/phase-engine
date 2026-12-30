/*
 * MIT License
 *
 * Copyright (c) 2026 Diego Perez
 *
 * Zone Display Face - Implementation
 */

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "zone_display_face.h"

#ifdef PHASE_ENGINE_ENABLED
#include "../../lib/metrics/metrics.h"
#include "../../lib/phase/playlist.h"

// Access movement state to call playlist functions
extern volatile movement_state_t movement_state;

// 2-char classic-LCD safe metric tags
static const char* const metric_abbrevs[5] = {
    "Sd",      // Sleep Debt
    "En",      // Emotional
    "UA",      // Wake Momentum
    "EG",      // Energy
    "Co"       // Comfort
};

static void _zone_display_face_update_display(zone_display_face_state_t *state) {
    (void)state;
    char buf[8];
    char top_r[4];

    uint8_t metric_idx = playlist_get_current_face((const playlist_state_t *)&movement_state.playlist);
    phase_zone_t zone = playlist_get_zone((const playlist_state_t *)&movement_state.playlist);

    metrics_snapshot_t metrics = {0};
    metrics_get((const metrics_engine_t *)&movement_state.metrics, &metrics);

    int16_t value = 0;
    switch (metric_idx) {
        case 0: value = metrics.sd; break;
        case 1: value = metrics.em; break;
        case 2: value = metrics.wk; break;
        case 3: value = metrics.energy; break;
        case 4: value = metrics.comfort; break;
        default: metric_idx = 0; value = metrics.sd; break;
    }

    watch_display_text(WATCH_POSITION_TOP_LEFT, metric_abbrevs[metric_idx]);
    snprintf(top_r, sizeof(top_r), " %u", (unsigned)(((uint8_t)zone & 0x03) + 1));
    watch_display_text(WATCH_POSITION_TOP_RIGHT, top_r);
    snprintf(buf, sizeof(buf), " %4d ", (int)value);
    watch_display_text(WATCH_POSITION_BOTTOM, buf);
}

void zone_display_face_setup(uint8_t watch_face_index, void **context_ptr) {
    (void) watch_face_index;
    if (*context_ptr == NULL) {
        *context_ptr = malloc(sizeof(zone_display_face_state_t));
        memset(*context_ptr, 0, sizeof(zone_display_face_state_t));
    }
}

void zone_display_face_activate(void *context) {
    zone_display_face_state_t *state = (zone_display_face_state_t *)context;
    (void)state;  // No initialization needed
}

bool zone_display_face_loop(movement_event_t event, void *context) {
    zone_display_face_state_t *state = (zone_display_face_state_t *)context;
    
    switch (event.event_type) {
        case EVENT_ACTIVATE:
        case EVENT_TICK:
            _zone_display_face_update_display(state);
            break;
            
        case EVENT_ALARM_BUTTON_UP:
            playlist_advance((playlist_state_t *)&movement_state.playlist);
            _zone_display_face_update_display(state);
            break;
        
        case EVENT_MODE_LONG_PRESS:
            // Long-press MODE → exit playlist mode, return to clock
            movement_state.playlist_mode_active = false;
            movement_move_to_face(1);  // Clock face (index 1)
            break;
            
        case EVENT_TIMEOUT:
            // Timeout → return to clock (but stay in playlist mode)
            movement_move_to_face(1);
            break;
            
        default:
            return movement_default_loop_handler(event);
    }
    
    return true;
}

void zone_display_face_resign(void *context) {
    (void) context;
    // Nothing to clean up
}

#endif // PHASE_ENGINE_ENABLED
