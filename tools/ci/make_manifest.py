#!/usr/bin/env python3
"""Verify all family packages and write manifest-v<major>.json for the desktop.

    python3 tools/ci/make_manifest.py --dist dist --version v3.0.0
"""

import argparse
import hashlib
import json
from collections.abc import Iterator
from pathlib import Path

from hardware_envs import presets
from merge_firmware import APP_OFFSET, CHIP_IDS, check_app, chip_name, profile_data, profile_offset
from package_firmware import catalog_name

# Stable IDs from firmware/src/board_presets.def -> names in the board picker.
DISPLAY_NAMES = {
    "diy_esp32": "Custom ESP32 · SPI or QSPI display",
    "diy_esp32s3": "Custom ESP32-S3 · SPI or QSPI display",
    "diy_esp32c6": "Custom ESP32-C6 · SPI or QSPI display",
    "waveshare_amoled_216": "Waveshare ESP32-S3 AMOLED 2.16\"",
    "waveshare_amoled_18": "Waveshare ESP32-S3 AMOLED 1.8\"",
    "waveshare_amoled_216_c6": "Waveshare ESP32-C6 AMOLED 2.16\"",
    "waveshare_amoled_18_c6": "Waveshare ESP32-C6 AMOLED 1.8\"",
    "waveshare_amoled_206": "Waveshare ESP32-S3 AMOLED 2.06\" (watch)",
    "waveshare_lcd_154": "Waveshare ESP32-S3 LCD 1.54\"",
    "waveshare_lcd_4": "Waveshare ESP32-S3 LCD 4\"",
    "waveshare_lcd_147": "Waveshare ESP32-S3 LCD 1.47\"",
    "waveshare_lcd_147_c6_nontouch": "Waveshare ESP32-C6 LCD 1.47\" (non-touch)",
    "waveshare_lcd_147_c6": "Waveshare ESP32-C6 LCD 1.47\"",
    "waveshare_lcd_21": "Waveshare ESP32-S3 LCD 2.1\" (round)",
    "waveshare_lcd_28c": "Waveshare ESP32-S3 LCD 2.8\" C (round)",
    "lilygo_t4s3": "LILYGO T4-S3 AMOLED 2.41\"",
    "waveshare_lcd_183": "Waveshare ESP32-S3 LCD 1.83\"",
    "waveshare_lcd_35_c": "Waveshare ESP32-S3 LCD 3.5\" C",
    "esp32_s3_4848s040": "Guition ESP32-S3 4848S040 (4\")",
    "waveshare_amoled_143": "Waveshare ESP32-S3 AMOLED 1.43\" (round)",
    "waveshare_amoled_132": "Waveshare ESP32-S3 AMOLED 1.32\" (round)",
    "waveshare_amoled_175c": "Waveshare ESP32-S3 AMOLED 1.75\" C (round)",
    "waveshare_amoled_175": "Waveshare ESP32-S3 AMOLED 1.75\" (round)",
    "esp32_2432s024c": "ESP32-2432S024C CYD 2.4\"",
    "esp32_2432s028r": "ESP32-2432S028R CYD 2.8\"",
    "m5sticks3": "M5Stack M5StickS3",
    "m5stack_fire": "M5Stack FIRE",
    "m5stack_core2": "M5Stack Core2",
    "m5stack_cores3": "M5Stack CoreS3 SE",
    "lilygo_t_display_s3": "LILYGO T-Display S3",
    "waveshare_lcd_2": "Waveshare ESP32-S3 Touch LCD 2\"",
    "waveshare_epaper_154": "Waveshare ESP32-S3 ePaper 1.54\"",
    "waveshare_epaper_154_c6": "Waveshare ESP32-C6 ePaper 1.54\"",
    "xingzhi_cube_183": "Xingzhi Cube 1.83 inch TFT WiFi",
    "freenove_s3_display_nontouch": "Freenove ESP32-S3 Display 2.8 inch (non-touch)",
    "sensecap_indicator_d1l": "Seeed SenseCAP Indicator D1L",
    "spotpear_s3_154": "SpotPear ESP32-S3 LCD 1.54\" MUMA",
}


def load_boards(dist: Path, version: str) -> Iterator[dict]:
    catalog = presets()
    if set(catalog) != set(DISPLAY_NAMES):
        raise ValueError(f"preset and display names disagree: {sorted(set(catalog) ^ set(DISPLAY_NAMES))}")
    for family in CHIP_IDS:
        assets = {}
        sidecar = dist / f"shared_{family}-{version}.json"
        hashes = json.loads(sidecar.read_text())

        def asset(stem: str, offset: int) -> dict:
            name = f"{stem}-{version}.bin"
            if name not in assets:
                data = (dist / name).read_bytes()
                digest = hashlib.sha256(data).hexdigest()
                if hashes.get(name) != digest:
                    raise ValueError(f"{name}: sha256 mismatch")
                assets[name] = dict(file=name, offset=offset, size=len(data), sha256=digest)
            return assets[name]

        boards = {env: mb for env, (owner, mb) in catalog.items() if owner == family}
        app = asset(f"shared_{family}", APP_OFFSET)
        check_app((dist / app["file"]).read_bytes(), family, min(boards.values()))
        for env, mb in boards.items():
            flash_size = f"{mb}MB"
            prefix = asset(f"boot_{family}_{flash_size}", 0)
            profile = asset(f"preset_{env}", profile_offset(mb))
            expected = hashlib.sha256(profile_data(env)).hexdigest()
            if prefix["size"] != APP_OFFSET or profile["sha256"] != expected:
                raise ValueError(f"invalid USB assets for {env}")
            yield dict(env=env, chip=chip_name(family), flash_size=flash_size, display_name=DISPLAY_NAMES[env],
                       **app, usb=[prefix, profile])


def write_manifest(dist: Path, version: str) -> Path:
    path = dist / catalog_name(version)
    boards = sorted(load_boards(dist, version), key=lambda b: b["env"])
    files = {part["file"] for b in boards for part in (b, *b["usb"])}
    unexpected = {p.name for p in dist.glob("*.bin")} - files
    if unexpected:
        raise ValueError(f"unexpected binaries in release: {sorted(unexpected)}")
    manifest = dict(schema=2, version=version, boards=boards)
    path.write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"wrote {path} ({len(boards)} presets, {len(CHIP_IDS)} applications)")
    return path


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--version", required=True)
    parser.add_argument("--dist", type=Path, required=True)
    args = parser.parse_args()
    write_manifest(args.dist, args.version)
