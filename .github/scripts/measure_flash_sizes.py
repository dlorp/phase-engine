#!/usr/bin/env python3
"""
measure_flash_sizes.py - Measure real per-face .o flash and RAM sizes via arm-none-eabi-size.

Reads compiled object files from build/ (produced by `make BOARD=sensorwatch_pro DISPLAY=classic PHASE_ENGINE_ENABLED=1`)
and writes builder/face_sizes.json so generate_face_registry.py and the Web Builder display accurate
Flash (240.0 KB usable ceiling) and RAM (24.0 KB static budget) estimates.
"""

import argparse
import json
import os
import subprocess
import sys


USABLE_FLASH_BYTES = 245760  # saml22n18.ld: 0x40000 - 0x2000 (bootloader) - 0x2000 (EEPROM/LFS)
STATIC_RAM_BUDGET = 24576    # 24 KB static (.data + .bss), leaving >= 8 KB of 32 KB SRAM for stack/heap

DEFAULT_BASELINES = {
    "sensorwatch_pro":   {"flash_bytes": 124500, "ram_bytes": 5600},
    "sensorwatch_green": {"flash_bytes": 122000, "ram_bytes": 5500},
    "sensorwatch_red":   {"flash_bytes": 121000, "ram_bytes": 5400},
    "sensorwatch_blue":  {"flash_bytes": 121000, "ram_bytes": 5400},
}


def run_size(obj_path):
    """Return (text, data, bss) ints from arm-none-eabi-size (or fallback `size`)."""
    for tool in ("arm-none-eabi-size", "size"):
        try:
            out = subprocess.check_output([tool, obj_path], text=True, stderr=subprocess.DEVNULL)
            lines = [ln.strip() for ln in out.splitlines() if ln.strip()]
            if len(lines) >= 2:
                parts = lines[1].split()
                return int(parts[0]), int(parts[1]), int(parts[2])
        except (FileNotFoundError, subprocess.CalledProcessError, ValueError, IndexError):
            continue
    return None


def main():
    parser = argparse.ArgumentParser(description="Measure per-face flash/RAM sizes from build/*.o")
    parser.add_argument("--build-dir", default="build", help="Directory containing compiled .o files")
    parser.add_argument("--output", default="builder/face_sizes.json", help="Output JSON path")
    args = parser.parse_args()

    if not os.path.isdir(args.build_dir):
        print(f"ERROR: build directory {args.build_dir!r} not found. Run a build first.", file=sys.stderr)
        sys.exit(1)

    faces = {}
    comms_rx_extra = run_size(os.path.join(args.build_dir, "comms_rx.o"))

    for fname in sorted(os.listdir(args.build_dir)):
        if not fname.endswith("_face.o"):
            continue
        face_id = fname[:-2]  # strip .o
        res = run_size(os.path.join(args.build_dir, fname))
        if res is None:
            continue
        text, data, bss = res
        flash = text + data
        ram = data + bss
        if face_id == "comms_face" and comms_rx_extra is not None:
            flash += comms_rx_extra[0] + comms_rx_extra[1]
            ram += comms_rx_extra[1] + comms_rx_extra[2]
        faces[face_id] = {
            "flash_bytes": flash,
            "ram_bytes": ram,
        }

    if not faces:
        print(f"ERROR: no *_face.o object files found in {args.build_dir!r}", file=sys.stderr)
        sys.exit(1)

    # Measure Phase Engine lib overhead from compiled lib/phase + lib/metrics objects if present
    pe_objs = [
        "phase_engine.o", "forecast_table.o", "playlist.o", "sensors.o", "sleep_data.o",
        "zone_words.o", "psg_tones.o", "rls_filter.o", "pid_tuner.o", "int_fft.o",
        "metrics.o", "metric_sd.o", "metric_em.o", "metric_wk.o", "metric_energy.o", "metric_comfort.o",
    ]
    pe_flash = 0
    pe_ram = 0
    for obj in pe_objs:
        res = run_size(os.path.join(args.build_dir, obj))
        if res is not None:
            pe_flash += res[0] + res[1]
            pe_ram += res[1] + res[2]
    if pe_flash == 0:
        pe_flash = 15400
    # Phase Engine runtime structs live inside movement_state in movement.o (~1900 B BSS)
    pe_ram += 1900

    payload = {
        "version": "2.0",
        "flash_model": {
            "usable_flash_bytes": USABLE_FLASH_BYTES,
            "static_ram_budget_bytes": STATIC_RAM_BUDGET,
            "warn_flash_pct": 85,
            "hard_block_flash_pct": 96,
            "baselines": DEFAULT_BASELINES,
            "phase_engine_overhead": {"flash_bytes": pe_flash, "ram_bytes": pe_ram},
            "smooth_fade_overhead": {"flash_bytes": 260, "ram_bytes": 8},
        },
        "faces": faces,
    }

    out_dir = os.path.dirname(args.output)
    if out_dir:
        os.makedirs(out_dir, exist_ok=True)
    with open(args.output, "w") as f:
        json.dump(payload, f, indent=2, sort_keys=True)
        f.write("\n")

    print(f"Measured {len(faces)} face objects (PE overhead: {pe_flash}B flash / {pe_ram}B RAM) -> {args.output}")


if __name__ == "__main__":
    main()
