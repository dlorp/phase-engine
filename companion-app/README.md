# Unified Comms - Phase Engine Companion App

Offline single-file 5-band PWA (`companion-app/index.html`) for syncing, calibrating, and reading telemetry from **Second Movement - Phase Engine Edition** watches.

## Capabilities

1. **Band 1 - Watch Identity & Live Telemetry:** Auto-detects preset, board, LCD type, and 32-bit capability bitmask via live WebSerial USB `info` handshake, Builder URL handoff (`#cfg?m=...`), or imported `build_config.json`.
2. **Band 2 - Core Precision Sync & Breguet Sympathique:** `time.is` offset calibration, 1-tap sub-second time sync, timezone/location/magnetic declination sync, and quartz drift regulation telemetry (`symp`).
3. **Band 3 - Active Instrument Modules:** Dynamically filtered by the watch capability bitmask (Phase 7-Day Forecast `0x06`, Coastal Tide Port `0x04`, and location-aware solar forecast).
4. **Band 4 - Global Craft Policy & 61B MTU Packer:** Syncs 24h mode, Imperial units, Spectral LED, Phase Engine enable, Quiet Mute, Button Sound, No Sweep (instant snap), Global Chime, and Quiet-Hours Whisper (2%) via `TLV 0x05`, with automatic multi-frame chunking for Optical TX or WebSerial `cfg`.
5. **Band 5 - Multi-Format Telemetry Receiver (`#rx`):** Decodes 4-FSK acoustic exports (`512B` Phase 4E, `112B` circadian, `287B` legacy) and Sympathique drift history directly in the browser with zero external server or cloud tracking.

## Quick Start

- **Hosted:** https://dlorp.github.io/phase-engine/companion-app/
- **Local:** Serve the repository root (`python3 -m http.server 8765 --bind 127.0.0.1`) and open `http://127.0.0.1:8765/companion-app/index.html`.
- **Direct Builder Handoff:** Configure your firmware in `builder/index.html` and click `[OPEN IN UNIFIED COMMS]` to pass your board, capabilities, location, tide port, and craft settings straight into Unified Comms.

## License

MIT License. Copyright (c) 2026 dlorp.
