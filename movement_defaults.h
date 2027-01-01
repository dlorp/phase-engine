// movement_defaults.h - First-boot runtime defaults
// These values initialize BKUP registers and env_cfg.bin on first boot only.
// After first boot, user changes (on-wrist or via Unified Comms) are preserved across resets.
// Override any value by passing -DMOVEMENT_DEFAULT_* to the compiler or via movement_defaults.h.
#ifndef MOVEMENT_DEFAULTS_H_
#define MOVEMENT_DEFAULTS_H_

#include <stdbool.h>
#include "zones.h"

// BKUP[0]: Initial timezone index (UTZ_* enum, 0..NUM_ZONE_NAMES-1)
#ifndef MOVEMENT_DEFAULT_TIMEZONE
#define MOVEMENT_DEFAULT_TIMEZONE UTZ_UTC
#endif

// BKUP[0]: Measurement units (false = metric C/m, true = imperial F/ft)
#ifndef MOVEMENT_DEFAULT_USE_IMPERIAL_UNITS
#define MOVEMENT_DEFAULT_USE_IMPERIAL_UNITS false
#endif

// BKUP[1]: Location (hundredths of a degree, int16_t range -18000 to 18000)
// Default 0,0 means no location pre-configured (user sets via watch face or Unified Comms).
#ifndef MOVEMENT_DEFAULT_LATITUDE
#define MOVEMENT_DEFAULT_LATITUDE 0
#endif

#ifndef MOVEMENT_DEFAULT_LONGITUDE
#define MOVEMENT_DEFAULT_LONGITUDE 0
#endif

// BKUP[2]: Active hours (quarter-hour increments, 0-95; 0=00:00, 4=01:00, 92=23:00)
#ifndef MOVEMENT_DEFAULT_ACTIVE_HOURS_START
#define MOVEMENT_DEFAULT_ACTIVE_HOURS_START 16  // 04:00
#endif

#ifndef MOVEMENT_DEFAULT_ACTIVE_HOURS_END
#define MOVEMENT_DEFAULT_ACTIVE_HOURS_END 92    // 23:00
#endif

#ifndef MOVEMENT_DEFAULT_ACTIVE_HOURS_ENABLED
#define MOVEMENT_DEFAULT_ACTIVE_HOURS_ENABLED true
#endif

// BKUP[3]: Phase Engine and backlight craft defaults
#ifndef MOVEMENT_DEFAULT_PHASE_ENGINE_BOOT
#define MOVEMENT_DEFAULT_PHASE_ENGINE_BOOT true
#endif

#ifndef MOVEMENT_DEFAULT_CIRCADIAN_SPECTRAL_LED
#ifdef PHASE_ENGINE_ENABLED
#define MOVEMENT_DEFAULT_CIRCADIAN_SPECTRAL_LED true
#else
#define MOVEMENT_DEFAULT_CIRCADIAN_SPECTRAL_LED false
#endif
#endif

#ifndef MOVEMENT_DEFAULT_QUIET_MUTE
#define MOVEMENT_DEFAULT_QUIET_MUTE false
#endif

#ifndef MOVEMENT_DEFAULT_NO_SWEEP
#define MOVEMENT_DEFAULT_NO_SWEEP false
#endif

#ifndef MOVEMENT_DEFAULT_CHIME_ENABLED
#define MOVEMENT_DEFAULT_CHIME_ENABLED false
#endif

// BKUP[3] bit 6: allow hourly chime at whisper (2% duty) during quiet/sleep hours
#ifndef MOVEMENT_DEFAULT_QUIET_HOURS_WHISPER
#define MOVEMENT_DEFAULT_QUIET_HOURS_WHISPER false
#endif

// Breguet Pendule Sympathique auto-regulation default mode:
// 0 = off, 1 = static+aging auto-trim, 2 = auto-trim + Harrison H4 thermal parabola
#ifndef MOVEMENT_DEFAULT_SYMP_MODE
#define MOVEMENT_DEFAULT_SYMP_MODE 2
#endif

// Build identity & 32-bit capability manifest (overridden by apply_build_config.py)
#ifndef MOVEMENT_BUILD_PRESET
#define MOVEMENT_BUILD_PRESET "custom"
#endif

#ifndef MOVEMENT_BUILD_BOARD
#define MOVEMENT_BUILD_BOARD "sensorwatch_pro"
#endif

#ifndef MOVEMENT_BUILD_CAPS
#define MOVEMENT_BUILD_CAPS 0x00000000UL
#endif

// env_cfg.bin: Navigation and marine/almanac defaults (updatable live via Unified Comms)
#ifndef MOVEMENT_DEFAULT_DECLINATION_DEG10
#define MOVEMENT_DEFAULT_DECLINATION_DEG10 0    // tenths of a degree (-1800..1800)
#endif

#ifndef MOVEMENT_DEFAULT_LUNITIDAL_MIN
#define MOVEMENT_DEFAULT_LUNITIDAL_MIN 0        // lunitidal interval in minutes (0..745)
#endif

#ifndef MOVEMENT_DEFAULT_TIDE_RANGE_DM
#define MOVEMENT_DEFAULT_TIDE_RANGE_DM 0        // mean tide range in decimeters (0..250)
#endif

#ifndef MOVEMENT_DEFAULT_TIDE_STATION
#define MOVEMENT_DEFAULT_TIDE_STATION "---"     // 3-char station code
#endif

// Compile-time range guards -- catches out-of-range -D overrides at build time.
_Static_assert(MOVEMENT_DEFAULT_TIMEZONE < NUM_ZONE_NAMES,
    "MOVEMENT_DEFAULT_TIMEZONE must be a valid UTZ_* index (< NUM_ZONE_NAMES)");
_Static_assert(MOVEMENT_DEFAULT_ACTIVE_HOURS_START <= 95,
    "MOVEMENT_DEFAULT_ACTIVE_HOURS_START must be 0-95 (quarter-hour increments)");
_Static_assert(MOVEMENT_DEFAULT_ACTIVE_HOURS_END <= 95,
    "MOVEMENT_DEFAULT_ACTIVE_HOURS_END must be 0-95 (quarter-hour increments)");
_Static_assert(MOVEMENT_DEFAULT_LATITUDE >= -9000 && MOVEMENT_DEFAULT_LATITUDE <= 9000,
    "MOVEMENT_DEFAULT_LATITUDE must be -9000 to 9000 (hundredths of a degree)");
_Static_assert(MOVEMENT_DEFAULT_LONGITUDE >= -18000 && MOVEMENT_DEFAULT_LONGITUDE <= 18000,
    "MOVEMENT_DEFAULT_LONGITUDE must be -18000 to 18000 (hundredths of a degree)");
_Static_assert(MOVEMENT_DEFAULT_DECLINATION_DEG10 >= -1800 && MOVEMENT_DEFAULT_DECLINATION_DEG10 <= 1800,
    "MOVEMENT_DEFAULT_DECLINATION_DEG10 must be -1800 to 1800 (tenths of a degree)");
_Static_assert(MOVEMENT_DEFAULT_LUNITIDAL_MIN <= 745,
    "MOVEMENT_DEFAULT_LUNITIDAL_MIN must be 0-745 (minutes)");
_Static_assert(MOVEMENT_DEFAULT_TIDE_RANGE_DM <= 250,
    "MOVEMENT_DEFAULT_TIDE_RANGE_DM must be 0-250 (decimeters)");

#endif // MOVEMENT_DEFAULTS_H_
