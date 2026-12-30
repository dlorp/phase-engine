/*
 * MIT License
 *
 * Copyright (c) 2026 Diego Perez
 *
 * Homebase Table Interface
 * 
 * Provides access to location-specific seasonal data (daylight,
 * temperature, energy baseline) for phase computation.
 * 
 * The homebase table is generated at build time by
 * utils/generate_homebase.py and compiled into the firmware.
 */

#ifndef HOMEBASE_H_
#define HOMEBASE_H_

#include <stdint.h>
#include "phase_engine.h"

#ifdef PHASE_ENGINE_ENABLED

/**
 * Homebase metadata structure.
 * Used for debugging and configuration validation.
 */
typedef struct {
    int32_t latitude_e6;    // Latitude * 1000000 (e.g., 37770000 for 37.77°N)
    int32_t longitude_e6;   // Longitude * 1000000
    int16_t timezone_offset; // Timezone offset in minutes (e.g., -480 for PST)
    uint16_t year;          // Year used for generation (e.g., 2026)
    uint16_t entry_count;   // Number of entries (should be 365)
} homebase_metadata_t;

// Include the generated table with static inline accessor functions
#include "homebase_table.h"

/**
 * Resolve effective seasonal homebase entry for day_of_year (1..366).
 * Uses compiled homebase_table[doy-1] when live movement_get_location() matches
 * homebase_metadata within ~1.5 deg, or dynamically adjusts expected_daylight_min
 * via lib/sunriset when the wearer updated location over Unified Comms while traveling.
 * Also applies a fresh 7-day forecast_table entry for today when valid.
 */
void homebase_get_effective_entry(uint16_t day_of_year, homebase_entry_t *out);

#endif // PHASE_ENGINE_ENABLED

#endif // HOMEBASE_H_
