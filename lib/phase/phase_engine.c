/*
 * MIT License
 *
 * Copyright (c) 2026 dlorp
 *
 * Phase Engine implementation
 * 
 * Real circadian rhythm computation using integer math.
 * Tracks alignment with natural cycles based on time, season,
 * and environmental inputs.
 */

#include "phase_engine.h"
#ifdef PHASE_ENGINE_ENABLED

#include "homebase.h"
#include "forecast_table.h"
#include "watch.h"
#include "movement.h"
#include "sunriset.h"
#include <string.h>
#include <stdlib.h>
#include "circadian_lut.h"

// Chronotype offset: shifts circadian peak from default 2 PM (hour 14)
// Set by web builder from active hours midpoint. Range: -4 to +4.
// Negative = earlier chronotype (lark), positive = later (owl).
#ifndef PHASE_CHRONOTYPE_OFFSET
#define PHASE_CHRONOTYPE_OFFSET 0
#endif

void homebase_get_effective_entry(uint16_t day_of_year, homebase_entry_t *out) {
    if (out == NULL) {
        return;
    }

    movement_location_t loc = movement_get_location();
    uint32_t now_ts = movement_get_utc_timestamp();
    uint8_t fc_day_offset = 0xFFu;
    if (forecast_table_valid && forecast_last_update > 0 && now_ts >= forecast_last_update) {
        uint32_t diff_days = (now_ts - forecast_last_update) / 86400UL;
        if (diff_days < 7UL) {
            fc_day_offset = (uint8_t)diff_days;
        }
    }

    // Cache resolved entry so consecutive calls (metrics + phase_compute) avoid running sunriset twice
    static struct {
        bool valid;
        uint16_t doy;
        uint32_t loc_reg;
        uint32_t fc_ts;
        uint8_t fc_day;
        homebase_entry_t entry;
    } cache = {0};

    if (cache.valid &&
        cache.doy == day_of_year &&
        cache.loc_reg == loc.reg &&
        cache.fc_ts == forecast_last_update &&
        cache.fc_day == fc_day_offset) {
        *out = cache.entry;
        return;
    }

    const homebase_entry_t *compiled = homebase_get_entry(day_of_year);
    if (compiled != NULL) {
        *out = *compiled;
    } else {
        out->expected_daylight_min = 720;
        out->avg_temp_c10 = 150;
        out->seasonal_baseline = 60;
    }

    // If wearer updated location via Unified Comms or watch face and traveled > 1.5 deg
    // from compiled homebase_metadata, recompute expected daylight dynamically using sunriset.
    if (loc.reg != 0) {
        int32_t hb_lat_c = homebase_metadata.latitude_e6 / 10000;
        int32_t hb_lon_c = homebase_metadata.longitude_e6 / 10000;
        int32_t dlat = (int32_t)loc.bit.latitude - hb_lat_c;
        int32_t dlon = (int32_t)loc.bit.longitude - hb_lon_c;
        if (dlat < 0) dlat = -dlat;
        if (dlon < 0) dlon = -dlon;

        if (dlat > 150 || dlon > 150) {
            watch_date_time_t now = movement_get_local_date_time();
            int year = (int)now.unit.year + WATCH_RTC_REFERENCE_YEAR;
            int month = (now.unit.month >= 1 && now.unit.month <= 12) ? (int)now.unit.month : 1;
            int day = (now.unit.day >= 1 && now.unit.day <= 31) ? (int)now.unit.day : 1;
            double lat = (double)loc.bit.latitude / 100.0;
            double lon = (double)loc.bit.longitude / 100.0;
            double dl_hours = day_length(year, month, day, lon, lat);
            if (dl_hours < 0.0) dl_hours = 0.0;
            if (dl_hours > 24.0) dl_hours = 24.0;
            uint16_t dl_min = (uint16_t)(dl_hours * 60.0 + 0.5);
            out->expected_daylight_min = dl_min;
            int32_t base = 40 + ((int32_t)dl_min * 55) / 1440;
            if (base < 30) base = 30;
            if (base > 99) base = 99;
            out->seasonal_baseline = (uint8_t)base;
        }
    }

    // Apply fresh 7-day forecast entry for the matching day offset (0..6)
    if (fc_day_offset < 7u) {
        const homebase_entry_t *fc = forecast_get_entry(fc_day_offset);
        if (fc != NULL) {
            if (fc->expected_daylight_min <= 1440) {
                out->expected_daylight_min = fc->expected_daylight_min;
            }
            out->avg_temp_c10 = fc->avg_temp_c10;
            if (fc->seasonal_baseline > 0 && fc->seasonal_baseline <= 100) {
                out->seasonal_baseline = fc->seasonal_baseline;
            }
        }
    }

    cache.valid = true;
    cache.doy = day_of_year;
    cache.loc_reg = loc.reg;
    cache.fc_ts = forecast_last_update;
    cache.fc_day = fc_day_offset;
    cache.entry = *out;
}

void phase_engine_init(phase_state_t *state) {
    // Clear all state
    memset(state, 0, sizeof(phase_state_t));
    state->initialized = true;
}

uint16_t phase_compute(phase_state_t *state,
                       uint8_t hour,
                       uint16_t day_of_year,
                       uint16_t activity_level,
                       int16_t temp_c10,
                       uint16_t light_lux) {
    
    if (!state->initialized) {
        phase_engine_init(state);
    }
    
    // Input validation (from PR #56)
    if (hour > 23 || day_of_year < 1 || day_of_year > 366) {
        return 0;  // Invalid input
    }
    
    if (activity_level > 1000) {
        return 0;  // Invalid input
    }
    
    // Get effective seasonal baseline (compiled homebase + travel/forecast override)
    homebase_entry_t effective_baseline;
    homebase_get_effective_entry(day_of_year, &effective_baseline);
    const homebase_entry_t* baseline = &effective_baseline;
    
    // Calculate circadian curve (expected activity level at this hour).
    // Derive runtime chronotype offset dynamically from Active Hours midpoint
    // (centered on default 14:00 peak) unless explicitly overridden at build time.
    int8_t chrono_offset = (int8_t)PHASE_CHRONOTYPE_OFFSET;
    if (chrono_offset == 0) {
        movement_active_hours_t ah = movement_get_active_hours();
        if (ah.bit.enabled) {
            uint8_t start_h = (uint8_t)(ah.bit.start_quarter_hours / 4u);
            uint8_t end_h = (uint8_t)(ah.bit.end_quarter_hours / 4u);
            uint8_t dur = (start_h < end_h) ? (uint8_t)(end_h - start_h)
                                            : (uint8_t)((24u - start_h) + end_h);
            uint8_t midpoint = (uint8_t)((start_h + dur / 2u) % 24u);
            int16_t off = (int16_t)midpoint - 14;
            if (off > 12) off -= 24;
            if (off < -12) off += 24;
            if (off > 6) off = 6;
            if (off < -6) off = -6;
            chrono_offset = (int8_t)off;
        }
    }
    uint8_t chrono_hour = (uint8_t)((hour + 24 - chrono_offset) % 24);
    int16_t circadian_curve = circadian_lut_24[chrono_hour];
    
    // Expected activity: baseline * circadian_curve
    // baseline.seasonal_baseline is 0-100
    // circadian_curve is -1000 to +1000
    // Result scaled to 0-100 range
    int16_t expected_activity = ((int32_t)baseline->seasonal_baseline * 
                                 (1000 + circadian_curve)) / 2000;
    
    // Activity deviation (scaled to 0-100 range)
    // activity_level is 0-1000 (hourly density normalized to personal baseline), scale to 0-100
    int16_t actual_activity = activity_level / 10;
    int16_t activity_dev = (actual_activity > expected_activity) 
                          ? (actual_activity - expected_activity)
                          : (expected_activity - actual_activity);
    
    // On-wrist thermal stability deviation (0-15 penalty, never compared against outdoor weather!).
    // Inside a resin F-91W case, thermistor/die temp is an ambient-blended wrist proxy (~26-34 C).
    // Comparing against outdoor winter temp (-30 C) previously caused a permanent -30 pt penalty.
    // Instead, track a slow personal wrist-temp EMA (alpha = 1/16) and detect off-wrist removal.
    int16_t temp_dev = 0;
    if (temp_c10 > -200 && temp_c10 < 500) {
        if (!state->wrist_temp_initialized) {
            state->wrist_temp_ema_c10 = (temp_c10 >= 240 && temp_c10 <= 370) ? temp_c10 : 300;
            state->wrist_temp_initialized = true;
            state->off_wrist = false;
        } else {
            int16_t diff = temp_c10 - state->wrist_temp_ema_c10;
            // Off-wrist guard: >4.0 C cooler than personal wrist EMA with zero recent activity
            if (diff <= -40 && activity_level == 0) {
                state->off_wrist = true;
            } else {
                state->off_wrist = false;
                // Update slow personal wrist baseline only while on-wrist and plausible
                if (temp_c10 >= 240 && temp_c10 <= 370) {
                    state->wrist_temp_ema_c10 = (int16_t)(state->wrist_temp_ema_c10 + ((temp_c10 - state->wrist_temp_ema_c10) >> 4));
                }
            }
            int16_t abs_diff = (diff < 0) ? (int16_t)(-diff) : diff;
            // Small thermal stability penalty: 0 for <=1.5 C, up to 15 pts for >=6.0 C
            if (!state->off_wrist && abs_diff > 15) {
                temp_dev = (abs_diff - 15) / 3;
                if (temp_dev > 15) temp_dev = 15;
            }
        }
    }
    
    // Light deviation (simplified scoring)
    // Use homebase daylight data to determine day/night
    // Approximate sunrise: 12:00 - (daylight_min / 120) hours
    // Approximate sunset: 12:00 + (daylight_min / 120) hours
    uint16_t daylight_min = baseline->expected_daylight_min;
    uint8_t sunrise_hour = 12 - (daylight_min / 120);
    uint8_t sunset_hour = 12 + (daylight_min / 120);
    
    uint16_t expected_light = (hour >= sunrise_hour && hour < sunset_hour) ? 500 : 50;
    int32_t light_dev = (light_lux > expected_light)
                       ? ((int32_t)light_lux - (int32_t)expected_light)
                       : ((int32_t)expected_light - (int32_t)light_lux);
    // Scale to penalty (max ~20)
    light_dev = (light_dev > 1000) ? 20 : (light_dev / 50);
    
    // Compute final phase score
    // Start at 100, subtract deviations
    int16_t score = 100 - (activity_dev / 2) - temp_dev - light_dev;
    
    // Clamp to valid range
    if (score < 0) score = 0;
    if (score > 100) score = 100;
    
    bool same_hour_update = (state->last_day_of_year != 0 &&
                             hour == state->last_hour &&
                             day_of_year == state->last_day_of_year);

    state->last_phase_score = (uint16_t)score;
    state->last_hour = hour;
    state->last_day_of_year = day_of_year;

    // Update 24-hour circular buffer: overwrite current hour slot on intra-hour
    // ticks so phase_history[24] covers 24 full hours instead of 6 hours.
    uint8_t slot = same_hour_update ? (uint8_t)((state->history_index + 23) % 24)
                                    : state->history_index;
    uint8_t old_score = state->phase_history[slot];
    state->phase_history[slot] = (uint8_t)score;

    // Update cumulative sum with proper saturating arithmetic
    if (state->cumulative_phase >= old_score) {
        state->cumulative_phase -= old_score;
    } else {
        state->cumulative_phase = 0;
    }

    uint32_t temp = (uint32_t)state->cumulative_phase + score;
    if (temp > UINT16_MAX) {
        state->cumulative_phase = UINT16_MAX;
    } else {
        state->cumulative_phase = (uint16_t)temp;
    }

    if (!same_hour_update) {
        state->history_index = (state->history_index + 1) % 24;
    }

    return (uint16_t)score;
}

int16_t phase_get_trend(const phase_state_t *state, uint8_t hours) {
    if (hours == 0 || hours > 24) {
        return 0;
    }
    
    // Calculate average of first half vs second half
    uint8_t half = hours / 2;
    if (half == 0) half = 1;
    
    // Sum recent half (more recent)
    int32_t recent_sum = 0;
    uint8_t recent_count = 0;
    
    // Sum older half (earlier)
    int32_t older_sum = 0;
    uint8_t older_count = 0;
    
    // Work backwards from current position
    int8_t idx = state->history_index - 1;
    if (idx < 0) idx = 23;
    
    for (uint8_t i = 0; i < hours; i++) {
        if (i < half) {
            recent_sum += state->phase_history[idx];
            recent_count++;
        } else {
            older_sum += state->phase_history[idx];
            older_count++;
        }
        
        idx--;
        if (idx < 0) idx = 23;
    }
    
    if (recent_count == 0 || older_count == 0) {
        return 0;
    }
    
    // Calculate averages
    int16_t recent_avg = recent_sum / recent_count;
    int16_t older_avg = older_sum / older_count;
    
    // Trend is difference (scaled to -100 to +100)
    int16_t trend = recent_avg - older_avg;
    
    // Amplify small trends for better resolution
    trend = trend * 2;
    
    // Clamp to valid range
    if (trend < -100) trend = -100;
    if (trend > 100) trend = 100;
    
    return trend;
}

uint8_t phase_get_recommendation(uint16_t phase_score, 
                                 uint8_t hour,
                                 bool active_hours_enabled,
                                 uint8_t active_start,
                                 uint8_t active_end) {
    // Recommendation codes:
    // 0 = rest
    // 1 = moderate activity
    // 2 = active
    // 3 = peak performance
    
    // Check if we're within active hours
    bool in_active_hours;
    if (!active_hours_enabled) {
        in_active_hours = true;  // If disabled, always active
    } else if (active_start < active_end) {
        in_active_hours = (hour >= active_start && hour < active_end);
    } else if (active_start > active_end) {
        // Wraparound case (e.g., 22:00-06:00)
        in_active_hours = (hour >= active_start || hour < active_end);
    } else {
        // start == end: 24-hour active
        in_active_hours = true;
    }
    
    // Outside active hours: prefer rest/moderate only
    if (!in_active_hours) {
        if (phase_score < 30) return 0;  // Rest
        if (phase_score < 70) return 1;  // Moderate
        return 1;  // Even high scores -> moderate when resting
    }
    
    // Within active hours: calculate activity periods
    // Calculate active duration (handling wraparound)
    uint8_t active_duration;
    if (active_start < active_end) {
        active_duration = active_end - active_start;
    } else {
        active_duration = (24 - active_start) + active_end;
    }
    
    // Calculate position within active hours (0 to active_duration-1)
    uint8_t hours_into_active;
    if (active_start < active_end) {
        hours_into_active = hour - active_start;
    } else {
        // Wraparound case
        if (hour >= active_start) {
            hours_into_active = hour - active_start;
        } else {
            hours_into_active = (24 - active_start) + hour;
        }
    }
    
    // Define activity periods:
    // First 25% = early morning (gradual ramp)
    // Middle 50% = peak activity window
    // Last 25% = wind-down period
    uint8_t early_morning_end = active_duration / 4;  // First 25%
    uint8_t wind_down_start = (active_duration * 3) / 4;  // Last 25%
    
    if (hours_into_active < early_morning_end) {
        // Early active hours: gradual ramp
        if (phase_score < 30) return 0;
        if (phase_score < 50) return 1;
        if (phase_score < 70) return 2;
        return 3;
    } else if (hours_into_active >= wind_down_start) {
        // Wind-down period: moderate activity preferred
        if (phase_score < 30) return 0;
        if (phase_score < 50) return 1;
        if (phase_score < 70) return 2;
        return 2;  // Cap at active, not peak
    } else {
        // Peak activity window: full range available
        if (phase_score < 30) return 0;
        if (phase_score < 50) return 1;
        if (phase_score < 70) return 2;
        return 3;
    }
}

// Helper: Check if current hour is within active hours
static bool is_active_hours(uint8_t hour, 
                           bool enabled, 
                           uint8_t start, 
                           uint8_t end) {
    if (!enabled) {
        return true;  // If disabled, always active
    }
    
    // Handle wraparound case (e.g., 22:00 - 06:00)
    if (start < end) {
        return (hour >= start && hour < end);
    } else if (start > end) {
        return (hour >= start || hour < end);
    } else {
        // start == end: 24-hour active
        return true;
    }
}

void phase_detect_anomalies(phase_state_t *state,
                            int16_t sd,
                            uint8_t em,
                            uint8_t energy,
                            uint8_t comfort,
                            uint8_t hour,
                            bool active_hours_enabled,
                            uint8_t active_start,
                            uint8_t active_end) {
    if (!state || !state->initialized) {
        return;
    }
    
    // Check if we're in active hours
    bool in_active_hours = is_active_hours(hour, active_hours_enabled, 
                                          active_start, active_end);
    
    // Store previous anomaly flags to detect new anomalies
    uint8_t prev_flags = state->anomaly_flags;
    uint8_t new_flags = ANOMALY_NONE;
    
    // Detect Sleep Debt anomalies: SD is 0 (well-rested) to 100 (severe deficit).
    // Being well-rested (sd == 0) is healthy, never an anomaly!
    if (sd >= 40) {
        new_flags |= ANOMALY_SD_HIGH;
    }
    
    // Detect Emotional anomalies (midpoint 50, threshold ±20)
    if (em >= 70) {  // 50 + 20
        new_flags |= ANOMALY_EM_HIGH;
    } else if (em <= 30) {  // 50 - 20
        new_flags |= ANOMALY_EM_LOW;
    }
    
    // Detect Energy anomalies (midpoint 50, threshold ±20)
    if (energy >= 70) {
        new_flags |= ANOMALY_ENERGY_HIGH;
    } else if (energy <= 30) {
        new_flags |= ANOMALY_ENERGY_LOW;
    }
    
    // Detect Comfort anomalies (midpoint 50, threshold ±20)
    if (comfort >= 70) {
        new_flags |= ANOMALY_COMFORT_HIGH;
    } else if (comfort <= 30) {
        new_flags |= ANOMALY_COMFORT_LOW;
    }
    
    // Update state
    state->anomaly_flags = new_flags;
    
    // Trigger soft chime if new anomalies detected during active hours
    // Only chime if there are new flags that weren't present before
    uint8_t newly_detected = new_flags & ~prev_flags;
    
    if (in_active_hours && newly_detected != ANOMALY_NONE) {
        // Respect unified global chime gate & quiet_mute (never emit ungated loud beeps)
        extern bool movement_chime_should_sound(void);
        extern void movement_play_phase_tone(uint8_t zone_idx);
        if (movement_chime_should_sound()) {
            movement_play_phase_tone(2); // crisp Active detent
        }
    }
}

#endif // PHASE_ENGINE_ENABLED
