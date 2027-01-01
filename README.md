# Phase Engine

[![License](https://img.shields.io/badge/license-MIT-blue)](LICENSE.md)
[![Build](https://img.shields.io/github/actions/workflow/status/dlorp/phase-engine/build.yml?label=build)](https://github.com/dlorp/phase-engine/actions/workflows/build.yml)
[![Platform](https://img.shields.io/badge/platform-Sensor%20Watch-lightgrey)](https://www.sensorwatch.net/)
[![Upstream](https://img.shields.io/badge/fork-second--movement-blue)](https://github.com/joeycastillo/second-movement)

A fork of [Second Movement](https://github.com/joeycastillo/second-movement) (the community firmware for [Sensor Watch](https://github.com/joeycastillo/Sensor-Watch)) with an integrated **Phase Engine**: a circadian rhythm tracking and optimization system for the Casio F-91W classic LCD.

## What is Phase Engine?

Phase Engine turns your Sensor Watch into a **circadian awareness tool**: it tracks your daily rhythm through four natural phases and surfaces your current phase, zone words, and daily alignment score.

### The Four Phases

**Emergence** (Dawn)
- Morning transition and mental clarity
- Best for: Planning, creative thinking, learning

**Momentum** (Sustained Output)
- Consistent productivity phase
- Best for: Execution, collaboration, routine work

**Active** (Peak Performance)
- Maximum energy and focus
- Best for: Physical activity, complex tasks, meetings

**Descent** (Recovery)
- Wind-down and restoration
- Best for: Reflection, light tasks, rest preparation

### Key Features

**Core Phase Engine (`lib/phase/` + `lib/metrics/`):**
- Real-time circadian phase tracking with adaptive zone boundaries driven by your location and season
- Five integer-computed daily metrics (Sleep Debt, Emotional, Wake Momentum, Energy, Comfort) and a weighted zone playlist controller
- Adaptive EMA sensor filtering (`lib/phase/rls_filter.c`) for ambient light and motion, plus compiled DSP building blocks (`pid_tuner.c`, `int_fft.c`, `rls_filter.c`, `psg_tones.c`)
- Daily circadian score (0-100 alignment metric) and 7-night sleep tracking
- Runtime Phase Engine ON/OFF toggle in Settings (stored in RTC BKUP[3], no reflash required)
- Optional smooth quadratic LED afterglow fade (`SMOOTH_LED_FADE=1`, MR-G inspired 312 ms fade-in / 500 ms fade-out)

**Shipped Watch Faces:**
- **Primary**: Wyoscan (unbroken 32 Hz pen-stroke reveal -> 1 Hz static), Clock, Timer, Fast Stopwatch, Advanced Alarm, Sleep Tracker, Circadian Score, Oracle (2-word daily reading), World Clock, Moon Phase, Sunrise/Sunset
- **Tertiary (long-press ALARM from face 0)**: Four dedicated Phase Zone faces (Emergence, Momentum, Active, Descent) with 7-segment-safe zone words and live metrics
- **Secondary (long-press MODE from face 0)**: Comms (FESK acoustic TX + optical RX + WebSerial), LIS2DW Monitor, Light Sensor (Pro), Battery Voltage, Settings, Bench Debug
- **Optional (selectable in Web Builder)**: Temperature Forecast (7-day / homebase seasonal fallback with daylight hours toggle), Smart Alarm, Sleep Score, Zone Display, Minimal Phase, plus 40+ classic Sensor Watch faces

**Web Firmware Builder & Unified Comms:**
- Browser-based custom firmware builder (`Schema v2`) with board/display selector, 5 curated presets, three-tier face ordering, Phase Engine zone thresholds, smooth LED fade toggle, 39 hourly chimes (including 4 hour-aware 64 Hz TCC0 bell-decay Sonnerie chimes), 12 compiled wake/smart-alarm chimes, 4-slot first-boot alarm schedules, quiet-hours whisper (2%) chime toggle, and live Homebase coordinate/timezone validation
- Unified Comms 5-band offline PWA (`companion-app/index.html`) supporting WebSerial USB handshake & delta diff, TLV config sync (`0x01..0x07`), Breguet Sympathique quartz auto-regulation (`time.is`), 16 bps optical time/config TX, and multi-format 4-FSK acoustic telemetry decoding

### How It Works

1. **Homebase Configuration**: Your location (lat/lon/elevation) and standard timezone generate a 365-day seasonal table (`lib/phase/homebase_table.h`)
2. **Climate & Daylight Data**: Historical climate normals and expected daylight duration adapt zone baselines across the year
3. **Sensor Sampling**: Motion (LIS2DW12 on Pro), ambient light (phototransistor on Pro), and temperature (thermistor on Green / LIS2DW12 die fallback on Pro) feed the 15-minute Phase Engine update loop
4. **Personal Calibration**: Sleep tracking and optional paired Bangle.js 2 logging refine boundaries over time

Phase Engine core calculations (`lib/phase/` and `lib/metrics/`) use **integer-only math** and fit comfortably within the SAM L22's 256 KB flash / 32 KB RAM budget (~15.1 KB flash and ~1.8 KB RAM overhead when `PHASE_ENGINE_ENABLED=1`).

## Differences from Upstream

This fork adds:
- Phase Engine core, metrics engine, zone playlist, and DSP library (`lib/phase/`, `lib/metrics/`)
- Three-tier navigation (Primary, Secondary, and Tertiary zone faces)
- Zone faces, Oracle, Circadian Score, Sleep Tracker, Smart Alarm, Temperature Forecast, and Unified Comms (FESK TX + optical RX)
- Optional `SMOOTH_LED_FADE=1` backlight fade, 64 Hz TCC0 bell-decay synthesis, 39 hourly chimes, 12 compiled wake/smart-alarm chimes, and quiet-hours whisper (2%) chime mode
- On-wrist Bench Debug diagnostic face (`bench_debug_face`) for hardware audio, LED, load-sag, Sympathique, and LCD testing
- Web Firmware Builder (`builder/`), Unified Comms PWA (`companion-app/`), and Bangle.js 2 calibration logger (`tools/`)
- Homebase generation CLI (`utils/generate_homebase.py`) with city presets

**Base:** [joeycastillo/second-movement](https://github.com/joeycastillo/second-movement) (upstream compatible; Phase Engine is opt-in via `PHASE_ENGINE_ENABLED=1`).

## Quick Start

### 1. Generate Homebase Data

```bash
# Use city preset
python3 utils/generate_homebase.py --city anchorage

# Or custom coordinates
python3 utils/generate_homebase.py --lat 61.2181 --lon -149.9003
```

### 2. Build Firmware

**Web Builder:** https://dlorp.github.io/phase-engine/builder/

**Unified Comms** (offline 5-band companion PWA for Comms Face: WebSerial USB handshake, TLV config sync, Sympathique crystal trim, optical time-sync, and 4-FSK telemetry): https://dlorp.github.io/phase-engine/companion-app/

Or build locally with ARM GCC (use `sensorwatch_pro` for accel + light sensor + RGB LED, or `sensorwatch_green` for thermistor):
```bash
make BOARD=sensorwatch_pro DISPLAY=classic PHASE_ENGINE_ENABLED=1
# Optional smooth LED afterglow:
make BOARD=sensorwatch_pro DISPLAY=classic PHASE_ENGINE_ENABLED=1 SMOOTH_LED_FADE=1
```

Omit `PHASE_ENGINE_ENABLED=1` for a standard upstream-compatible build.

### 3. Flash to Watch

Double-tap the reset button on the Sensor Watch board to mount `WATCHBOOT`, then copy `build/firmware.uf2` onto the drive.

### 4. Configure Phase Engine

- Long-press **MODE** from face 0 to enter Secondary faces, then step to **Settings**
- Press **LIGHT** to reach **PE engine** and press **ALARM** to toggle `Y` / `n`
- Configure **Active Hours** (`AH`) for your normal waking window
- Long-press **ALARM** from face 0 to enter the Tertiary zone faces

## Building the Simulator & Running Tests

### WebAssembly Emulator (Emscripten)

```bash
# If using emsdk:
source ~/emsdk/emsdk_env.sh
emmake make clean
emmake make BOARD=sensorwatch_pro DISPLAY=classic PHASE_ENGINE_ENABLED=1 SMOOTH_LED_FADE=1
python3 -m http.server 8765 --directory build-sim
# Open http://127.0.0.1:8765/firmware.html
```

### Host Unit Tests

```bash
bash tests/test_sympathique.sh
bash tests/test_pid_tuner.sh
bash tests/test_rls_filter.sh
bash tests/test_integer_fft.sh
python3 .github/scripts/generate_face_registry.py --check
```

## Documentation

- **Phase Engine Library:** `lib/phase/README.md`
- **Data Architecture:** `docs/PHASE_ENGINE_DATA_ARCHITECTURE.md`
- **DSP Modules:** `docs/PHASE_ENGINE_RLS_AEMA_FILTER.md`, `docs/PHASE_ENGINE_PID_AUTOTUNER.md`, `docs/PHASE_ENGINE_INTEGER_FFT.md`
- **Homebase Generation:** `utils/README_HOMEBASE.md`
- **Flash Size Audit:** `docs/archive/root_cleanup_2026-09-13/FLASH_SIZE_AUDIT.md`
- **Web Builder Guide:** `builder/README.md`
- **Unified Comms Guide:** `companion-app/README.md`

## Bangle.js 2 Calibration Logger

A companion app for the [Bangle.js 2](https://www.espruino.com/Bangle.js2) smartwatch that logs multi-sensor data to CSV for Phase Engine calibration.

**Sensors:** Accelerometer (12.5 Hz), heart rate (VC31B PPG), barometer/temperature (BMP280/SPL06), GPS (AT6558), magnetometer/compass.

**CSV columns (21):** `ts, accel_x/y/z/mag/diff, hrm_bpm/confidence/raw/filt/ppg_raw/ppg_offset, mag_x/y/z/heading, temp_c, pressure_hpa, gps_lat/lon/fix`

### Upload

1. Open [Espruino Web IDE](https://www.espruino.com/ide/) in Chrome
2. Connect via Web Bluetooth, open the Storage tab, and upload `tools/phasecalib.app.js`
3. Paste `tools/phasecalib-setup.js` into the left REPL panel and press Enter
4. Long-press button to open launcher and start "PhaseCal"

### Paired Calibration

Wear both watches (Sensor Watch F-91W + Bangle.js 2) on the same wrist. The F-91W computes Phase Engine scores locally while the Bangle logs raw sensor CSV data. Download the CSV via the Web IDE Storage tab to cross-reference against F-91W scores.

### Display & Settings

5-zone layout on the Bangle's 176x176 3-bit RGB LCD:
- **Status bar**: elapsed time, sample counter, recording dot
- **Primary reading**: HRM bpm or accel magnitude, confidence bar
- **Sensor grid**: TEMP, PRESS, ACCEL, GPS live values
- **Waveform**: accelerometer sparkline via built-in graph module
- **Min/max tracking**: session extremes shown during recording and on completion

Configurable via `phasecalib.json` on the watch:
- `sampleInterval`: CSV write interval (default 30s)
- `gpsInterval`: GPS fix interval (default 300s)
- `recordingDuration`: max session length (default 7 days)
- `brightness` / `lcdTimeout`: power management
- `wakeOnSample`: relight screen on each write

| File | Purpose |
| --- | --- |
| `tools/phasecalib.app.js` | Main app (v3.10) |
| `tools/phasecalib-setup.js` | Launcher registration + icon |
| `tools/phasecalib.default.json` | Default settings |
| `tools/bangle_calib_logger.js` | Archived v1 |
| `tools/bangle_calib_logger_v2.js` | Archived v2 |

## Credits

- **Original Firmware:** [Joey Castillo - Second Movement](https://github.com/joeycastillo/second-movement) / [Sensor Watch](https://github.com/joeycastillo/Sensor-Watch)
- **Phase Engine Design & Implementation:** dlorp
- **Builder Framework:** Sensor Watch community
- **Climate Data:** [Open-Meteo API](https://open-meteo.com/)

## License

MIT License (see `LICENSE.md`), same as upstream Sensor Watch.

---

**Note:** This is a personal fork with experimental circadian tracking features. For the official firmware, see [joeycastillo/second-movement](https://github.com/joeycastillo/second-movement).
