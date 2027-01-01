# Second Movement - Phase Engine Web Firmware Builder

Browser-based Schema v2 firmware configurator (`builder/index.html`) for building custom Sensor Watch UF2 images locally or via GitHub Actions.

## Features

- **Hardware & Display Selection:** Supports `sensorwatch_pro`, `sensorwatch_green`, `sensorwatch_red`, and `sensorwatch_blue` with Classic F-91W or Custom LCDs, automatically gating Pro-only faces.
- **5 Curated Presets (`builder/presets.json`):** `Phase Engine`, `Expedition / Frogman`, `Minimalist Daily`, `Sovereign Air-Gap`, and `Astronaut / Celestial`, plus custom user templates saved in `localStorage`.
- **Three-Tier Navigation Layout:** Drag-and-drop Primary, Secondary (`long-press MODE`), and Tertiary (`long-press ALARM`) watch faces with live Flash (`240.0 KB`) and static RAM (`24.0 KB`) gauges derived from real ARM `.o` measurements (`builder/face_sizes.json`).
- **Audio, Chimes & Alarm Schedules:**
  - 39 compiled hourly chimes including 4 hour-aware 64 Hz `TCC0` bell-decay Sonnerie chimes (`Patek Cathedral`, `Credor Orin`, `Glass Armonica`, `Regulator`) with in-browser WebAudio auditioning.
  - 12 compiled Wake Alarm chimes (`ALARM_TUNE_*`) and 12 compiled Smart Alarm chimes (`SMART_ALARM_TUNE_*`).
  - Quiet-Hours Whisper (`2%` duty) toggle + `[2%]` preview.
  - Up to 4 first-boot alarm schedule slots + Smart Alarm wake window.
- **Schema v2 Export & Sharing:** Export `build_config.json`, copy `#v2=` share URLs, hand off directly to Unified Comms (`#cfg?m=...`), or dispatch `.github/workflows/custom-build.yml` with an optional session-scoped GitHub token.

## Local Build from Exported Config

```bash
python3 .github/scripts/apply_build_config.py --config build_config.json --emit-env /tmp/build.env
source /tmp/build.env
make clean && make BOARD="$BOARD" DISPLAY="$DISPLAY" $MAKE_FLAGS
```

## Registry Maintenance

```bash
make clean && make BOARD=sensorwatch_pro DISPLAY=classic PHASE_ENGINE_ENABLED=1 SMOOTH_LED_FADE=1
python3 .github/scripts/measure_flash_sizes.py --build-dir build --output builder/face_sizes.json
python3 .github/scripts/generate_face_registry.py --repo-root . --output builder/face_registry.json
python3 .github/scripts/settings_discovery.py --repo-root . --output builder/settings_registry.json
```

## License

MIT License. Copyright (c) 2026 dlorp.
