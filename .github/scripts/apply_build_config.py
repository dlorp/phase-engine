#!/usr/bin/env python3
"""
apply_build_config.py - Canonical Schema v2 generator for dlorp/phase-engine.

Reads a build_config.json (schema_version: 2), validates hardware/feature/flash
constraints against builder/face_registry.json, and deterministically emits:
  1. movement_config.h       (contiguous [Primary | Secondary | Tertiary] layout + macros)
  2. movement_defaults.h     (first-boot defaults for BKUP[0..3] and env_cfg.bin)
  3. movement_face_config.h  (per-face #define overrides, included via movement.h)
  4. watch-faces.mk          (only selected faces + declared extra_sources)

Can also emit shell env vars (`--emit-env FILE`) for CI or local `make`.
"""

import argparse
import json
import math
import os
import re
import sys

VALID_BOARDS = {"sensorwatch_pro", "sensorwatch_green", "sensorwatch_red", "sensorwatch_blue"}
VALID_DISPLAYS = {"classic", "custom"}
VALID_VOLUMES = {"SOFT": "WATCH_BUZZER_VOLUME_SOFT", "LOUD": "WATCH_BUZZER_VOLUME_LOUD"}
VALID_TUNES = {
    "SIGNAL_TUNE_SONNERIE_PATEK", "SIGNAL_TUNE_SONNERIE_ORIN",
    "SIGNAL_TUNE_SONNERIE_ARMONICA", "SIGNAL_TUNE_SONNERIE_REGULATOR",
    "SIGNAL_TUNE_PHASE_ORCHESTRAL", "SIGNAL_TUNE_WESTMINSTER", "SIGNAL_TUNE_CATHEDRAL_GONG",
    "SIGNAL_TUNE_KYOTO_YO", "SIGNAL_TUNE_SHIPS_BELL", "SIGNAL_TUNE_GREENWICH_PIPS",
    "SIGNAL_TUNE_APOLLO_QUINDAR", "SIGNAL_TUNE_CASIO_MELODY", "SIGNAL_TUNE_WHISPER_DROP",
    "SIGNAL_TUNE_DEFAULT", "SIGNAL_TUNE_GAMEBOY_BOOT", "SIGNAL_TUNE_INDIANA_JONES",
    "SIGNAL_TUNE_SUPERMAN", "SIGNAL_TUNE_ZELDA_SECRET", "SIGNAL_TUNE_MARIO_THEME",
    "SIGNAL_TUNE_MGS_CODEC", "SIGNAL_TUNE_KIM_POSSIBLE", "SIGNAL_TUNE_POWER_RANGERS",
    "SIGNAL_TUNE_LAYLA", "SIGNAL_TUNE_HARRY_POTTER_SHORT", "SIGNAL_TUNE_HARRY_POTTER_LONG",
    "SIGNAL_TUNE_JURASSIC_PARK", "SIGNAL_TUNE_EVANGELION", "SIGNAL_TUNE_NOKIA",
    "SIGNAL_TUNE_TETRIS", "SIGNAL_TUNE_IMPERIAL", "SIGNAL_TUNE_POKEMON",
    "SIGNAL_TUNE_VICTORY", "SIGNAL_TUNE_TRITONE", "SIGNAL_TUNE_SOSUMI",
    "SIGNAL_TUNE_OLDPHONE", "SIGNAL_TUNE_MGS_ALERT", "SIGNAL_TUNE_SONIC",
    "SIGNAL_TUNE_PACMAN", "SIGNAL_TUNE_WINERROR",
}
VALID_ALARM_TUNES = {
    "ALARM_TUNE_CLASSIC", "ALARM_TUNE_LYDIAN_LADDER", "ALARM_TUNE_SONNERIE_DAWN",
    "ALARM_TUNE_ORIN_DAWN", "ALARM_TUNE_ARMONICA_SWELL", "ALARM_TUNE_FAIRY_FOUNTAIN",
    "ALARM_TUNE_WESTMINSTER_WAKE", "ALARM_TUNE_REVEILLE", "ALARM_TUNE_CASIO_MELODY",
    "ALARM_TUNE_ZELDA_SECRET", "ALARM_TUNE_EVANGELION", "ALARM_TUNE_NOKIA",
}
VALID_SMART_ALARM_TUNES = {
    "SMART_ALARM_TUNE_FAIRY_FOUNTAIN", "SMART_ALARM_TUNE_LYDIAN_LADDER",
    "SMART_ALARM_TUNE_SONNERIE_DAWN", "SMART_ALARM_TUNE_ORIN_DAWN",
    "SMART_ALARM_TUNE_ARMONICA_SWELL", "SMART_ALARM_TUNE_WESTMINSTER_WAKE",
    "SMART_ALARM_TUNE_CLASSIC", "SMART_ALARM_TUNE_REVEILLE",
    "SMART_ALARM_TUNE_CASIO_MELODY", "SMART_ALARM_TUNE_ZELDA_SECRET",
    "SMART_ALARM_TUNE_EVANGELION", "SMART_ALARM_TUNE_NOKIA",
}
LEGACY_ALARM_TUNE_MAP = {
    "SIGNAL_TUNE_DEFAULT": "ALARM_TUNE_CLASSIC",
    "SIGNAL_TUNE_SONNERIE_PATEK": "ALARM_TUNE_SONNERIE_DAWN",
    "SIGNAL_TUNE_SONNERIE_ORIN": "ALARM_TUNE_ORIN_DAWN",
    "SIGNAL_TUNE_SONNERIE_ARMONICA": "ALARM_TUNE_ARMONICA_SWELL",
    "SIGNAL_TUNE_WESTMINSTER": "ALARM_TUNE_WESTMINSTER_WAKE",
    "SIGNAL_TUNE_CASIO_MELODY": "ALARM_TUNE_CASIO_MELODY",
    "SIGNAL_TUNE_ZELDA_SECRET": "ALARM_TUNE_ZELDA_SECRET",
    "SIGNAL_TUNE_EVANGELION": "ALARM_TUNE_EVANGELION",
    "SIGNAL_TUNE_NOKIA": "ALARM_TUNE_NOKIA",
}
LEGACY_SMART_TUNE_MAP = {
    "SIGNAL_TUNE_DEFAULT": "SMART_ALARM_TUNE_FAIRY_FOUNTAIN",
    "SIGNAL_TUNE_SONNERIE_PATEK": "SMART_ALARM_TUNE_SONNERIE_DAWN",
    "SIGNAL_TUNE_SONNERIE_ORIN": "SMART_ALARM_TUNE_ORIN_DAWN",
    "SIGNAL_TUNE_SONNERIE_ARMONICA": "SMART_ALARM_TUNE_ARMONICA_SWELL",
    "SIGNAL_TUNE_WESTMINSTER": "SMART_ALARM_TUNE_WESTMINSTER_WAKE",
    "SIGNAL_TUNE_CASIO_MELODY": "SMART_ALARM_TUNE_CASIO_MELODY",
    "SIGNAL_TUNE_ZELDA_SECRET": "SMART_ALARM_TUNE_ZELDA_SECRET",
    "SIGNAL_TUNE_EVANGELION": "SMART_ALARM_TUNE_EVANGELION",
    "SIGNAL_TUNE_NOKIA": "SMART_ALARM_TUNE_NOKIA",
}
ALARM_DAY_NAME_TO_IDX = {
    "MO": 0, "TU": 1, "WE": 2, "TH": 3, "FR": 4, "SA": 5, "SU": 6,
    "ED": 7, "1T": 8, "1t": 8, "MF": 9, "WN": 10,
}
VALID_UTZ = {
    "UTZ_PAGO_PAGO", "UTZ_HONOLULU", "UTZ_ANCHORAGE", "UTZ_LOS_ANGELES", "UTZ_DENVER",
    "UTZ_PHOENIX", "UTZ_CHICAGO", "UTZ_REGINA", "UTZ_NEW_YORK", "UTZ_HALIFAX",
    "UTZ_MANAUS", "UTZ_SANTIAGO", "UTZ_SAO_PAULO", "UTZ_ST_JOHNS", "UTZ_NUUK",
    "UTZ_UTC", "UTZ_LONDON", "UTZ_LAGOS", "UTZ_BERLIN", "UTZ_CAIRO", "UTZ_MAPUTO",
    "UTZ_JERUSALEM", "UTZ_HELSINKI", "UTZ_NAIROBI", "UTZ_RIYADH", "UTZ_MOSCOW",
    "UTZ_TEHRAN", "UTZ_DUBAI", "UTZ_KOLKATA", "UTZ_KATHMANDU", "UTZ_YANGON",
    "UTZ_BANGKOK", "UTZ_SHANGHAI", "UTZ_HONG_KONG", "UTZ_SINGAPORE", "UTZ_PERTH",
    "UTZ_TOKYO", "UTZ_SEOUL", "UTZ_DARWIN", "UTZ_ADELAIDE", "UTZ_BRISBANE",
    "UTZ_HOBART", "UTZ_SYDNEY", "UTZ_GUAM", "UTZ_TARAWA", "UTZ_AUCKLAND",
}
FACE_ID_RE = re.compile(r"^[a-z_][a-z0-9_]*$")
PRESET_ID_RE = re.compile(r"^[a-z0-9_-]{1,24}$")
STATION_RE = re.compile(r"^[A-Za-z0-9_-]{1,3}$")
SAFE_TZ_RE = re.compile(r"^[A-Za-z0-9_/+:-]{1,40}$")


def compute_cap_mask(board, display, all_faces, preset_id, g, pe_enabled):
    fset = set(all_faces)
    led = g.get("led", {})
    power = g.get("power", {})
    tide = g.get("tide", {})
    caps = 0
    if board == "sensorwatch_pro" and "comms_face" in fset:
        caps |= (1 << 0)  # CAP_OPTICAL_RX
    if pe_enabled:
        caps |= (1 << 1)  # CAP_PHASE_ENGINE
    if pe_enabled or (fset & {"sleep_tracker_face", "circadian_score_face", "fesk_demo_lite_face"}):
        caps |= (1 << 2)  # CAP_SLEEP_LOG
    if pe_enabled or (fset & {"sunrise_sunset_face", "moon_phase_face", "mars_time_face", "oracle_face"}):
        caps |= (1 << 3)  # CAP_SOLAR_ALMANAC
    if preset_id in ("expedition", "frogman") or clamp_int(tide.get("lunitidal_min", 0), 0, 745, 0) > 0:
        caps |= (1 << 4)  # CAP_TIDE_COASTAL
    caps |= (1 << 5)      # CAP_SYMPATHIQUE
    if "world_clock_face" in fset:
        caps |= (1 << 6)  # CAP_WORLD_CLOCK
    if fset & {"totp_face", "totp_lfs_face"}:
        caps |= (1 << 7)  # CAP_TOTP_AUTH
    if fset & {"temperature_display_face", "temperature_logging_face", "temperature_forecast_face"}:
        caps |= (1 << 8)  # CAP_TEMP_SENSOR
    if board == "sensorwatch_pro" and (pe_enabled or (fset & {"lis2dw_monitor_face", "accelerometer_status_face", "sleep_tracker_face", "steps_face"})):
        caps |= (1 << 9)  # CAP_ACCEL_SENSOR
    if "comms_face" in fset:
        caps |= (1 << 10)  # CAP_COMMS_FACE
    if fset & {"finetune_face", "nanosec_face"}:
        caps |= (1 << 11)  # CAP_FINETUNE
    if fset & {"advanced_alarm_face", "alarm_face", "smart_alarm_face"}:
        caps |= (1 << 12)  # CAP_ALARM_ADV
    if bool(led.get("circadian_spectral", pe_enabled)):
        caps |= (1 << 13)  # CAP_SPECTRAL_LED
    caps |= (1 << 14)      # CAP_CHIME_GATE
    caps |= (1 << 15)      # CAP_NO_SWEEP
    if bool(led.get("smooth_fade", False)):
        caps |= (1 << 16)  # CAP_SMOOTH_LED
    if bool(power.get("nosleep", False)):
        caps |= (1 << 17)  # CAP_NOSLEEP
    if display == "custom":
        caps |= (1 << 18)  # CAP_CUSTOM_LCD
    return caps


def parse_float(val, lo, hi, default=None):
    if val is None or val == "":
        return default
    try:
        v = float(val)
    except (TypeError, ValueError):
        return default
    if not (v == v) or v < lo or v > hi:
        return default
    return v


def clamp_int(val, lo, hi, default):
    try:
        fv = float(val)
        if not math.isfinite(fv):
            return default
        v = int(round(fv))
    except (TypeError, ValueError, OverflowError):
        return default
    return max(lo, min(hi, v))


def sanitize_ascii_code(raw, length, pad=" "):
    s = "".join(ch for ch in str(raw or "") if 0x20 <= ord(ch) <= 0x7E and ch not in ('"', "'", "\\"))
    return (s + pad * length)[:length]


def load_registry_map(registry_path):
    with open(registry_path, "r") as f:
        data = json.load(f)
    faces = data.get("faces", [])
    by_id = {e["id"]: e for e in faces if isinstance(e, dict) and "id" in e}
    return data, by_id


def validate_and_normalize(cfg, reg_data, reg_by_id):
    if not isinstance(cfg, dict):
        raise ValueError("build_config.json root must be a JSON object")

    hw = cfg.get("hardware", {})
    board = hw.get("board", "sensorwatch_pro")
    display = hw.get("display", "classic")
    if board not in VALID_BOARDS:
        raise ValueError(f"Unsupported board {board!r}")
    if display not in VALID_DISPLAYS:
        raise ValueError(f"Unsupported display {display!r}")

    faces_obj = cfg.get("faces", {})
    primary = [f.strip() for f in faces_obj.get("primary", []) if isinstance(f, str) and f.strip()]
    secondary = [f.strip() for f in faces_obj.get("secondary", []) if isinstance(f, str) and f.strip()]
    tertiary = [f.strip() for f in faces_obj.get("tertiary", []) if isinstance(f, str) and f.strip()]

    if not primary:
        raise ValueError("At least one primary watch face is required")

    g = cfg.get("global", {})
    pe = g.get("phase_engine", {})
    pe_enabled = bool(pe.get("enabled", False))

    all_faces = primary + secondary + tertiary
    for fid in all_faces:
        if not FACE_ID_RE.match(fid):
            raise ValueError(f"Invalid face ID: {fid!r}")
        entry = reg_by_id.get(fid)
        if entry is None:
            raise ValueError(f"Unknown face ID not in face_registry.json: {fid!r}")
        req_boards = entry.get("requires_board", [])
        if req_boards and board not in req_boards:
            raise ValueError(f"Face {fid!r} requires board in {req_boards}, but selected {board!r}")
        if entry.get("requires_phase_engine") and not pe_enabled:
            raise ValueError(f"Face {fid!r} requires phase_engine.enabled=true")

    # Compute exact flash estimate against hard ceiling
    fm = reg_data.get("meta", {}).get("flash_model", {})
    slibs = reg_data.get("meta", {}).get("shared_libs", {})
    base_flash = fm.get("baselines", {}).get(board, {}).get("flash_bytes", 124500)
    est_flash = base_flash
    if pe_enabled:
        est_flash += fm.get("phase_engine_overhead", {}).get("flash_bytes", 15400)
    if bool(g.get("led", {}).get("smooth_fade", False)):
        est_flash += fm.get("smooth_fade_overhead", {}).get("flash_bytes", 260)

    seen_unique = set()
    seen_libs = set()
    if pe_enabled:
        seen_libs.add("sunriset")
        est_flash += slibs.get("sunriset", {}).get("flash_bytes", 12800)
    for fid in all_faces:
        if fid not in seen_unique:
            seen_unique.add(fid)
            est_flash += reg_by_id[fid].get("flash_bytes", 1800)
            for lib in reg_by_id[fid].get("lib_deps", []):
                if lib not in seen_libs:
                    seen_libs.add(lib)
                    est_flash += slibs.get(lib, {}).get("flash_bytes", 0)

    usable = fm.get("usable_flash_bytes", 245760)
    if est_flash > usable:
        raise ValueError(f"Estimated flash {est_flash}B exceeds usable limit {usable}B")

    raw_preset = str(cfg.get("preset_id", "custom") or "custom").strip().lower()
    preset_id = raw_preset if PRESET_ID_RE.match(raw_preset) else "custom"
    cap_mask = compute_cap_mask(board, display, all_faces, preset_id, g, pe_enabled)

    return {
        "preset_id": preset_id,
        "board": board,
        "display": display,
        "primary": primary,
        "secondary": secondary,
        "tertiary": tertiary,
        "all_faces": all_faces,
        "global": g,
        "face_config": cfg.get("face_config", {}),
        "pe_enabled": pe_enabled,
        "est_flash": est_flash,
        "cap_mask": cap_mask,
    }


def render_movement_config_h(norm):
    primary = norm["primary"]
    secondary = norm["secondary"]
    tertiary = norm["tertiary"]
    all_faces = norm["all_faces"]
    g = norm["global"]
    led = g.get("led", {})
    audio = g.get("audio", {})
    power = g.get("power", {})
    pe = g.get("phase_engine", {})
    pe_enabled = norm["pe_enabled"]

    sec_idx = len(primary) if secondary else 0
    ter_idx = (len(primary) + len(secondary)) if tertiary else 0
    clock_idx = all_faces.index("clock_face") if "clock_face" in all_faces else 0

    def find_face_idx(name):
        return all_faces.index(name) if name in all_faces else 0xFF

    zb = pe.get("zone_boundaries", [25, 50, 75])
    z_em = clamp_int(zb[0] if len(zb) > 0 else 25, 1, 97, 25)
    z_mo = clamp_int(zb[1] if len(zb) > 1 else 50, z_em + 1, 98, 50)
    z_ac = clamp_int(zb[2] if len(zb) > 2 else 75, z_mo + 1, 99, 75)
    z_swap = 1 if pe.get("zone_swap_enabled", False) else 0

    default_tune = "SIGNAL_TUNE_SONNERIE_PATEK" if pe_enabled else "SIGNAL_TUNE_DEFAULT"
    tune = audio.get("hourly_chime_tune", default_tune)
    if tune not in VALID_TUNES:
        tune = default_tune

    raw_alarm_tune = str(audio.get("alarm_tune", "ALARM_TUNE_CLASSIC") or "ALARM_TUNE_CLASSIC")
    alarm_tune = LEGACY_ALARM_TUNE_MAP.get(raw_alarm_tune, raw_alarm_tune)
    if alarm_tune not in VALID_ALARM_TUNES:
        alarm_tune = "ALARM_TUNE_CLASSIC"

    raw_smart_tune = str(audio.get("smart_alarm_tune", "SMART_ALARM_TUNE_FAIRY_FOUNTAIN") or "SMART_ALARM_TUNE_FAIRY_FOUNTAIN")
    smart_alarm_tune = LEGACY_SMART_TUNE_MAP.get(raw_smart_tune, raw_smart_tune)
    if smart_alarm_tune not in VALID_SMART_ALARM_TUNES:
        smart_alarm_tune = "SMART_ALARM_TUNE_FAIRY_FOUNTAIN"

    btn_vol = VALID_VOLUMES.get(str(audio.get("button_volume", "SOFT")).upper(), "WATCH_BUZZER_VOLUME_SOFT")
    sig_vol = VALID_VOLUMES.get(str(audio.get("signal_volume", "LOUD")).upper(), "WATCH_BUZZER_VOLUME_LOUD")
    alm_vol = VALID_VOLUMES.get(str(audio.get("alarm_volume", "LOUD")).upper(), "WATCH_BUZZER_VOLUME_LOUD")

    red = clamp_int(led.get("red", 0), 0, 15, 0)
    green = clamp_int(led.get("green", 15), 0, 15, 15)
    blue = clamp_int(led.get("blue", 0), 0, 15, 0)
    led_dur = clamp_int(led.get("duration", 1), 0, 7, 1)

    lines = [
        "/* Auto-generated by .github/scripts/apply_build_config.py (schema v2) */",
        "#ifndef MOVEMENT_CONFIG_H_",
        "#define MOVEMENT_CONFIG_H_",
        "",
        '#include "movement_faces.h"',
        "",
    ]

    if bool(led.get("smooth_fade", False)):
        lines.extend([
            "#ifndef SMOOTH_LED_FADE",
            "#define SMOOTH_LED_FADE",
            "#endif",
            "",
        ])

    if bool(power.get("nosleep", False)):
        lines.extend([
            "#ifndef MOVEMENT_LOW_ENERGY_MODE_FORBIDDEN",
            "#define MOVEMENT_LOW_ENERGY_MODE_FORBIDDEN",
            "#endif",
            "",
        ])

    lines.append("const watch_face_t watch_faces[] = {")
    lines.append("    // PRIMARY FACES")
    for idx, f in enumerate(primary):
        lines.append(f"    {f}, // {idx}")
    if secondary:
        lines.append("    // SECONDARY FACES (Long-press MODE from face 0)")
        for i, f in enumerate(secondary):
            lines.append(f"    {f}, // {len(primary) + i}")
    if tertiary:
        lines.append("    // TERTIARY FACES (Long-press ALARM from face 0)")
        for i, f in enumerate(tertiary):
            lines.append(f"    {f}, // {len(primary) + len(secondary) + i}")
    lines.append("};")
    lines.append("")
    lines.append("#define MOVEMENT_NUM_FACES (sizeof(watch_faces) / sizeof(watch_face_t))")
    lines.append(f"#define MOVEMENT_SECONDARY_FACE_INDEX {sec_idx}")
    lines.append(f"#define MOVEMENT_TERTIARY_FACE_INDEX {ter_idx}")
    lines.append(f"#define MOVEMENT_CLOCK_FACE_INDEX {clock_idx}")

    if pe_enabled:
        lines.extend([
            f"#define PHASE_ROUTINE_FACE_INDEX        {find_face_idx('routine_face')}",
            f"#define PHASE_ZONE_FACE_EMERGENCE_INDEX {find_face_idx('emergence_face')}",
            f"#define PHASE_ZONE_FACE_MOMENTUM_INDEX  {find_face_idx('momentum_face')}",
            f"#define PHASE_ZONE_FACE_ACTIVE_INDEX    {find_face_idx('active_face')}",
            f"#define PHASE_ZONE_FACE_DESCENT_INDEX   {find_face_idx('descent_face')}",
        ])

    lines.extend([
        "",
        f"#define {tune}",
        f"#define {alarm_tune}",
        f"#define {smart_alarm_tune}",
        f"#define MOVEMENT_DEFAULT_RED_COLOR 0x{red:X}",
        f"#define MOVEMENT_DEFAULT_GREEN_COLOR 0x{green:X}",
        f"#define MOVEMENT_DEFAULT_BLUE_COLOR 0x{blue:X}",
        f"#define MOVEMENT_DEFAULT_24H_MODE {'true' if g.get('clock_24h', False) else 'false'}",
        f"#define MOVEMENT_DEFAULT_BUTTON_SOUND {'true' if audio.get('button_sound', True) else 'false'}",
        f"#define MOVEMENT_DEFAULT_BUTTON_VOLUME {btn_vol}",
        f"#define MOVEMENT_DEFAULT_SIGNAL_VOLUME {sig_vol}",
        f"#define MOVEMENT_DEFAULT_ALARM_VOLUME {alm_vol}",
        f"#define MOVEMENT_DEFAULT_TIMEOUT_INTERVAL {clamp_int(power.get('timeout_interval', 0), 0, 3, 0)}",
        f"#define MOVEMENT_DEFAULT_LOW_ENERGY_INTERVAL {clamp_int(power.get('low_energy_interval', 2), 0, 7, 2)}",
        f"#define MOVEMENT_DEFAULT_LED_DURATION {led_dur}",
        f"#define MOVEMENT_DEBOUNCE_TICKS {clamp_int(power.get('debounce_ticks', 0), 0, 16, 0)}",
        "",
        "#endif // MOVEMENT_CONFIG_H_",
        "",
    ])
    return "\n".join(lines)


def render_movement_defaults_h(norm):
    g = norm["global"]
    loc = g.get("location", {})
    tide = g.get("tide", {})
    ah = g.get("active_hours", {})
    led = g.get("led", {})
    audio = g.get("audio", {})
    pe = g.get("phase_engine", {})

    utz = g.get("timezone_utz", "UTZ_UTC")
    if utz not in VALID_UTZ:
        utz = "UTZ_UTC"

    lat_f = parse_float(loc.get("lat"), -90.0, 90.0, 0.0)
    lon_f = parse_float(loc.get("lon"), -180.0, 180.0, 0.0)
    lat_e2 = clamp_int(lat_f * 100.0, -9000, 9000, 0)
    lon_e2 = clamp_int(lon_f * 100.0, -18000, 18000, 0)
    decl_10 = clamp_int(loc.get("declination_deg10", 0), -1800, 1800, 0)
    lti = clamp_int(tide.get("lunitidal_min", 0), 0, 745, 0)
    rng = clamp_int(tide.get("range_dm", 0), 0, 250, 0)
    stn_raw = str(tide.get("station_code", "---") or "---").upper().strip()
    stn = stn_raw if STATION_RE.match(stn_raw) else "---"
    stn = sanitize_ascii_code(stn, 3, "-")

    ah_start = clamp_int(ah.get("start_qh", 16), 0, 95, 16)
    ah_end = clamp_int(ah.get("end_qh", 92), 0, 95, 92)
    ah_en = "true" if ah.get("enabled", True) else "false"

    use_imp = "true" if g.get("use_imperial_units", False) else "false"
    pe_boot = "true" if pe.get("default_active_on_boot", norm["pe_enabled"]) else "false"
    spectral = "true" if led.get("circadian_spectral", norm["pe_enabled"]) else "false"
    quiet = "true" if audio.get("quiet_mute", False) else "false"
    quiet_whisper = "true" if audio.get("quiet_hours_whisper", False) else "false"
    no_sweep = "true" if g.get("no_sweep", False) else "false"
    chime_en = "true" if audio.get("chime_enabled", norm["pe_enabled"]) else "false"
    symp_mode = clamp_int(g.get("symp_mode", 2 if norm["board"] == "sensorwatch_pro" else 1), 0, 2, 2)
    preset_id = norm.get("preset_id", "custom")
    board = norm["board"]
    cap_mask = norm.get("cap_mask", 0)

    return f"""// Auto-generated by .github/scripts/apply_build_config.py (schema v2)
#ifndef MOVEMENT_DEFAULTS_H_
#define MOVEMENT_DEFAULTS_H_

#include <stdbool.h>
#include "zones.h"

#ifndef MOVEMENT_DEFAULT_TIMEZONE
#define MOVEMENT_DEFAULT_TIMEZONE {utz}
#endif

#ifndef MOVEMENT_DEFAULT_USE_IMPERIAL_UNITS
#define MOVEMENT_DEFAULT_USE_IMPERIAL_UNITS {use_imp}
#endif

#ifndef MOVEMENT_DEFAULT_LATITUDE
#define MOVEMENT_DEFAULT_LATITUDE {lat_e2}
#endif

#ifndef MOVEMENT_DEFAULT_LONGITUDE
#define MOVEMENT_DEFAULT_LONGITUDE {lon_e2}
#endif

#ifndef MOVEMENT_DEFAULT_ACTIVE_HOURS_START
#define MOVEMENT_DEFAULT_ACTIVE_HOURS_START {ah_start}
#endif

#ifndef MOVEMENT_DEFAULT_ACTIVE_HOURS_END
#define MOVEMENT_DEFAULT_ACTIVE_HOURS_END {ah_end}
#endif

#ifndef MOVEMENT_DEFAULT_ACTIVE_HOURS_ENABLED
#define MOVEMENT_DEFAULT_ACTIVE_HOURS_ENABLED {ah_en}
#endif

#ifndef MOVEMENT_DEFAULT_PHASE_ENGINE_BOOT
#define MOVEMENT_DEFAULT_PHASE_ENGINE_BOOT {pe_boot}
#endif

#ifndef MOVEMENT_DEFAULT_CIRCADIAN_SPECTRAL_LED
#define MOVEMENT_DEFAULT_CIRCADIAN_SPECTRAL_LED {spectral}
#endif

#ifndef MOVEMENT_DEFAULT_QUIET_MUTE
#define MOVEMENT_DEFAULT_QUIET_MUTE {quiet}
#endif

#ifndef MOVEMENT_DEFAULT_NO_SWEEP
#define MOVEMENT_DEFAULT_NO_SWEEP {no_sweep}
#endif

#ifndef MOVEMENT_DEFAULT_CHIME_ENABLED
#define MOVEMENT_DEFAULT_CHIME_ENABLED {chime_en}
#endif

#ifndef MOVEMENT_DEFAULT_QUIET_HOURS_WHISPER
#define MOVEMENT_DEFAULT_QUIET_HOURS_WHISPER {quiet_whisper}
#endif

#ifndef MOVEMENT_DEFAULT_SYMP_MODE
#define MOVEMENT_DEFAULT_SYMP_MODE {symp_mode}
#endif

#ifndef MOVEMENT_BUILD_PRESET
#define MOVEMENT_BUILD_PRESET "{preset_id}"
#endif

#ifndef MOVEMENT_BUILD_BOARD
#define MOVEMENT_BUILD_BOARD "{board}"
#endif

#ifndef MOVEMENT_BUILD_CAPS
#define MOVEMENT_BUILD_CAPS 0x{cap_mask:08X}UL
#endif

#ifndef MOVEMENT_DEFAULT_DECLINATION_DEG10
#define MOVEMENT_DEFAULT_DECLINATION_DEG10 {decl_10}
#endif

#ifndef MOVEMENT_DEFAULT_LUNITIDAL_MIN
#define MOVEMENT_DEFAULT_LUNITIDAL_MIN {lti}
#endif

#ifndef MOVEMENT_DEFAULT_TIDE_RANGE_DM
#define MOVEMENT_DEFAULT_TIDE_RANGE_DM {rng}
#endif

#ifndef MOVEMENT_DEFAULT_TIDE_STATION
#define MOVEMENT_DEFAULT_TIDE_STATION "{stn}"
#endif

_Static_assert(MOVEMENT_DEFAULT_TIMEZONE < NUM_ZONE_NAMES,
    "MOVEMENT_DEFAULT_TIMEZONE must be < NUM_ZONE_NAMES");
_Static_assert(MOVEMENT_DEFAULT_ACTIVE_HOURS_START <= 95,
    "MOVEMENT_DEFAULT_ACTIVE_HOURS_START must be 0-95");
_Static_assert(MOVEMENT_DEFAULT_ACTIVE_HOURS_END <= 95,
    "MOVEMENT_DEFAULT_ACTIVE_HOURS_END must be 0-95");
_Static_assert(MOVEMENT_DEFAULT_LATITUDE >= -9000 && MOVEMENT_DEFAULT_LATITUDE <= 9000,
    "MOVEMENT_DEFAULT_LATITUDE must be -9000..9000");
_Static_assert(MOVEMENT_DEFAULT_LONGITUDE >= -18000 && MOVEMENT_DEFAULT_LONGITUDE <= 18000,
    "MOVEMENT_DEFAULT_LONGITUDE must be -18000..18000");
_Static_assert(MOVEMENT_DEFAULT_DECLINATION_DEG10 >= -1800 && MOVEMENT_DEFAULT_DECLINATION_DEG10 <= 1800,
    "MOVEMENT_DEFAULT_DECLINATION_DEG10 must be -1800..1800");
_Static_assert(MOVEMENT_DEFAULT_LUNITIDAL_MIN <= 745,
    "MOVEMENT_DEFAULT_LUNITIDAL_MIN must be 0..745");
_Static_assert(MOVEMENT_DEFAULT_TIDE_RANGE_DM <= 250,
    "MOVEMENT_DEFAULT_TIDE_RANGE_DM must be 0..250");
_Static_assert(MOVEMENT_DEFAULT_SYMP_MODE <= 2,
    "MOVEMENT_DEFAULT_SYMP_MODE must be 0..2");

#endif // MOVEMENT_DEFAULTS_H_
"""


def render_movement_face_config_h(norm):
    fc = norm["face_config"] or {}
    pe = norm["global"].get("phase_engine", {})
    lines = [
        "/* Auto-generated per-face and subsystem build-time configuration (schema v2) */",
        "#ifndef MOVEMENT_FACE_CONFIG_H_",
        "#define MOVEMENT_FACE_CONFIG_H_",
        "",
    ]

    if norm["pe_enabled"]:
        zb = pe.get("zone_boundaries", [25, 50, 75])
        z_em = clamp_int(zb[0] if len(zb) > 0 else 25, 1, 97, 25)
        z_mo = clamp_int(zb[1] if len(zb) > 1 else 50, z_em + 1, 98, 50)
        z_ac = clamp_int(zb[2] if len(zb) > 2 else 75, z_mo + 1, 99, 75)
        z_swap = 1 if pe.get("zone_swap_enabled", False) else 0
        lines.extend([
            f"#define PHASE_ZONE_EMERGENCE_MAX {z_em}",
            f"#define PHASE_ZONE_MOMENTUM_MAX {z_mo}",
            f"#define PHASE_ZONE_ACTIVE_MAX {z_ac}",
            f"#define PHASE_ZONE_SWAP_ENABLED {z_swap}",
            "",
        ])

    # sunrise_sunset_face presets
    ss = fc.get("sunrise_sunset_face", {})
    ss_raw = str(ss.get("presets", "") or "").strip()
    if ss_raw:
        entries = []
        for row in ss_raw.splitlines()[:6]:
            parts = [p.strip() for p in row.split(",")]
            if len(parts) == 3:
                lat_p = parse_float(parts[1], -90.0, 90.0)
                lon_p = parse_float(parts[2], -180.0, 180.0)
                if lat_p is None or lon_p is None:
                    continue
                code = sanitize_ascii_code(parts[0], 2, " ")
                lat = clamp_int(lat_p * 100.0, -9000, 9000, 0)
                lon = clamp_int(lon_p * 100.0, -18000, 18000, 0)
                entries.append(f'{{ .name = "{code}", .latitude = {lat}, .longitude = {lon} }}')
        if entries:
            lines.append("#define SUNRISE_SUNSET_CUSTOM_PRESETS " + ", ".join(entries))

    # world_clock_face zones
    wc = fc.get("world_clock_face", {})
    wc_raw = str(wc.get("zones", "") or "").strip()
    if wc_raw:
        entries = []
        for row in wc_raw.splitlines()[:8]:
            parts = [p.strip() for p in row.split(",")]
            if len(parts) == 2 and parts[1] in VALID_UTZ:
                code = sanitize_ascii_code(parts[0].upper(), 3, " ")
                entries.append(f'{{ {{ \'{code[0]}\', \'{code[1]}\', \'{code[2]}\' }}, {parts[1]} }}')
        if entries:
            lines.append("#define WORLD_CLOCK_CUSTOM_ZONES " + ", ".join(entries))

    # timer_face presets (encoded as 0xSSMMHH? No: watch timer_setting_t: hours=bits0..7, minutes=bits8..15, seconds=bits16..23)
    tf = fc.get("timer_face", {})
    tf_raw = str(tf.get("presets_sec", "") or "").strip()
    if tf_raw:
        vals = []
        for tok in tf_raw.split(",")[:9]:
            sec = clamp_int(tok.strip(), 1, 86399, 0)
            if sec > 0:
                hh = sec // 3600
                mm = (sec % 3600) // 60
                ss_v = sec % 60
                packed = (hh & 0xFF) | ((mm & 0xFF) << 8) | ((ss_v & 0xFF) << 16)
                vals.append(f"0x{packed:06X}")
        if vals:
            lines.append("#define TIMER_CUSTOM_VALUES " + ", ".join(vals))

    # countdown_face
    cd = fc.get("countdown_face", {})
    if "default_minutes" in cd:
        lines.append(f"#define DEFAULT_MINUTES {clamp_int(cd['default_minutes'], 1, 99, 3)}")

    # interval_face
    iv = fc.get("interval_face", {})
    if "work_min" in iv or "break_min" in iv:
        w = clamp_int(iv.get("work_min", 25), 1, 60, 25)
        b = clamp_int(iv.get("break_min", 5), 1, 30, 5)
        lines.append(
            f"#define INTERVAL_CUSTOM_TIMERS "
            f"{{0, -{w}, -{b}, 0, 0}}, {{0, 40, 20, 0, 0}}, {{0, 45, 15, 0, 0}}, "
            f"{{10, 20, 10, 8, 10}}, {{0, 35, 0, 0, 0}}, {{0, -20, -5, 0, 0}}"
        )

    # oracle_face
    oc = fc.get("oracle_face", {})
    bm = clamp_int(oc.get("birth_month", 0), 0, 12, 0)
    bd = clamp_int(oc.get("birth_day", 0), 0, 31, 0)
    if bm > 0 and bd > 0:
        lines.append(f"#define ORACLE_BIRTH_MONTH {bm}")
        lines.append(f"#define ORACLE_BIRTH_DAY {bd}")

    # tally_face
    tl = fc.get("tally_face", {})
    pm = str(tl.get("preset_mode", "NONE"))
    if pm in ("TALLY_FACE_PRESETS_MTG", "TALLY_FACE_PRESETS_YUGIOH"):
        lines.append(f"#define {pm} 1")

    # pulsometer_face
    pf = fc.get("pulsometer_face", {})
    if "calibration_default" in pf:
        lines.append(f"#define PULSOMETER_FACE_CALIBRATION_DEFAULT {clamp_int(pf['calibration_default'], 5, 60, 30)}")

    # clock_face
    cf = fc.get("clock_face", {})
    if "low_battery_mv" in cf:
        lines.append(f"#define CLOCK_FACE_LOW_BATTERY_VOLTAGE_THRESHOLD {clamp_int(cf['low_battery_mv'], 2000, 2900, 2500)}")

    # First-boot alarm schedule defaults (alarm_face, advanced_alarm_face, smart_alarm_face, future perfect_alarm_face)
    alarms = norm["global"].get("alarms", {})
    if isinstance(alarms, dict):
        raw_slots = alarms.get("slots", [])
        if isinstance(raw_slots, list) and raw_slots:
            slot_entries = []
            for idx, s in enumerate(raw_slots[:8]):
                if not isinstance(s, dict):
                    continue
                hh = clamp_int(s.get("hour", 7), 0, 23, 7)
                mm = clamp_int(s.get("minute", 0), 0, 59, 0)
                day_raw = str(s.get("day", "ED") or "ED").strip()
                day_idx = ALARM_DAY_NAME_TO_IDX.get(day_raw, ALARM_DAY_NAME_TO_IDX.get(day_raw.upper(), 7))
                en = 1 if s.get("enabled", False) else 0
                slot_entries.append(f"{{ {hh}, {mm}, {day_idx}, {en} }}")
                if idx == 0:
                    lines.append(f"#define ALARM_FACE_DEFAULT_HOUR {hh}")
                    lines.append(f"#define ALARM_FACE_DEFAULT_MINUTE {mm}")
                    lines.append(f"#define ALARM_FACE_DEFAULT_ENABLED {en}")
            if slot_entries:
                lines.append("#define ADVANCED_ALARM_CUSTOM_DEFAULTS " + ", ".join(slot_entries))

        sw = alarms.get("smart_window", {})
        if isinstance(sw, dict):
            sw_start = clamp_int(sw.get("start_qh", 27), 0, 95, 27)
            sw_end = clamp_int(sw.get("end_qh", 29), 0, 95, 29)
            sw_en = 1 if sw.get("enabled", False) else 0
            lines.append(f"#define SMART_ALARM_DEFAULT_START_QH {sw_start}")
            lines.append(f"#define SMART_ALARM_DEFAULT_END_QH {sw_end}")
            lines.append(f"#define SMART_ALARM_DEFAULT_ENABLED {sw_en}")

    lines.extend(["", "#endif // MOVEMENT_FACE_CONFIG_H_", ""])
    return "\n".join(lines)


def render_watchfaces_mk(norm, reg_by_id):
    srcs = []
    seen = set()
    # movement.c unconditionally references smart_alarm_face_loop and sleep_tracker_*
    # hooks; always link these sources so -Wl,--gc-sections keeps required symbols cleanly.
    core_required = [
        "./watch-faces/complication/smart_alarm_face.c",
        "./watch-faces/complication/sleep_tracker_face.c",
    ]
    for p in core_required:
        seen.add(p)
        srcs.append(p)
    for fid in norm["all_faces"]:
        entry = reg_by_id[fid]
        for path in [entry["source"]] + list(entry.get("extra_sources", [])):
            p = path if path.startswith("./") else "./" + path
            if p not in seen:
                seen.add(p)
                srcs.append(p)
    lines = ["# Auto-generated by apply_build_config.py (schema v2)", "SRCS += \\"]
    for p in srcs:
        lines.append(f"  {p} \\")
    lines.append("# End of generated watch faces")
    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description="Apply build_config.json (schema v2) to repo")
    parser.add_argument("--config", required=True, help="Path to build_config.json (or '-' for stdin)")
    parser.add_argument("--registry", default="builder/face_registry.json", help="Path to face_registry.json")
    parser.add_argument("--repo-root", default=".", help="Repository root directory")
    parser.add_argument("--emit-env", default=None, help="Optional file path to write KEY=VALUE build flags")
    parser.add_argument("--dry-run", action="store_true", help="Validate only; do not write files")
    args = parser.parse_args()

    if args.config == "-":
        cfg = json.load(sys.stdin)
    else:
        with open(args.config, "r") as f:
            cfg = json.load(f)

    reg_path = os.path.join(args.repo_root, args.registry) if not os.path.isabs(args.registry) else args.registry
    reg_data, reg_by_id = load_registry_map(reg_path)
    norm = validate_and_normalize(cfg, reg_data, reg_by_id)

    config_h = render_movement_config_h(norm)
    defaults_h = render_movement_defaults_h(norm)
    face_cfg_h = render_movement_face_config_h(norm)
    wf_mk = render_watchfaces_mk(norm, reg_by_id)

    if not args.dry_run:
        with open(os.path.join(args.repo_root, "movement_config.h"), "w") as f:
            f.write(config_h)
        with open(os.path.join(args.repo_root, "movement_defaults.h"), "w") as f:
            f.write(defaults_h)
        with open(os.path.join(args.repo_root, "movement_face_config.h"), "w") as f:
            f.write(face_cfg_h)
        with open(os.path.join(args.repo_root, "watch-faces.mk"), "w") as f:
            f.write(wf_mk)

    if args.emit_env:
        g = norm["global"]
        loc = g.get("location", {})
        make_flags = []
        if norm["pe_enabled"]:
            make_flags.append("PHASE_ENGINE_ENABLED=1")
        if bool(g.get("led", {}).get("smooth_fade", False)):
            make_flags.append("SMOOTH_LED_FADE=1")
        if bool(g.get("power", {}).get("nosleep", False)):
            make_flags.append("NOSLEEP=1")

        lat_f = parse_float(loc.get("lat"), -90.0, 90.0)
        lon_f = parse_float(loc.get("lon"), -180.0, 180.0)
        has_loc = (lat_f is not None and lon_f is not None and not (abs(lat_f) < 1e-6 and abs(lon_f) < 1e-6))
        tz_raw = str(loc.get("tz", "UTC") or "UTC").strip()
        safe_tz = tz_raw if SAFE_TZ_RE.match(tz_raw) else "UTC"

        env_lines = [
            f"BOARD={norm['board']}",
            f"DISPLAY={norm['display']}",
            f"CFG_PHASE_ENGINE_ENABLED={'1' if norm['pe_enabled'] else '0'}",
            f"MAKE_FLAGS={' '.join(make_flags)}",
            f"HOMEBASE_LAT={lat_f:.4f}" if has_loc else "HOMEBASE_LAT=",
            f"HOMEBASE_LON={lon_f:.4f}" if has_loc else "HOMEBASE_LON=",
            f"HOMEBASE_TZ={safe_tz}",
        ]
        # Append mode so writing directly to $GITHUB_ENV never truncates existing entries
        with open(args.emit_env, "a") as f:
            f.write("\n".join(env_lines) + "\n")

    print(
        f"OK: {len(norm['all_faces'])} faces ({len(norm['primary'])}P/{len(norm['secondary'])}S/{len(norm['tertiary'])}T) "
        f"for {norm['board']}/{norm['display']} | PE={norm['pe_enabled']} | est_flash={norm['est_flash']}B"
    )


if __name__ == "__main__":
    main()
