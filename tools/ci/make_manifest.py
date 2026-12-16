#!/usr/bin/env python3
"""Build the release manifest.json from merge_firmware.py's per-env sidecars.

    python3 tools/ci/make_manifest.py --version v1.9.0 --dist dist

Reads dist/<env>-<version>.json for every env, verifies each image's sha256
against the file on disk, and writes dist/manifest.json:

    {
      "schema": 1,
      "version": "v1.9.0",
      "boards": [
        {"env": "...", "chip": "esp32s3", "flash_size": "16MB",
         "display_name": "...", "file": "<env>-v1.9.0.bin",
         "offset": 0, "size": 2235664, "sha256": "..."}
      ]
    }

The desktop flasher (desktop/crates/clawdmeter-flash) reads this file from the
latest GitHub Release; `file` is the release asset name, always written at
`offset` 0. Adding a board: give it a DISPLAY_NAMES entry below. An env with no
entry still ships (named after the env) but the run prints a warning.
"""

import argparse
import hashlib
import json
import sys
from pathlib import Path

SCHEMA = 1

# env -> human name shown in the flasher's board picker. Keep in sync with the
# [env:...] blocks in firmware/platformio.ini.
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
    "lilygo_t_display_s3": "LILYGO T-Display S3",
    "waveshare_lcd_2": "Waveshare ESP32-S3 Touch LCD 2\"",
    "waveshare_epaper_154": "Waveshare ESP32-S3 ePaper 1.54\"",
    "waveshare_epaper_154_c6": "Waveshare ESP32-C6 ePaper 1.54\"",
    "xingzhi_cube_183": "Xingzhi Cube 1.83 inch TFT WiFi",
    "freenove_s3_display_nontouch": "Freenove ESP32-S3 Display 2.8 inch (non-touch)",
    "sensecap_indicator_d1l": "Seeed SenseCAP Indicator D1L",
    "spotpear_s3_154": "SpotPear ESP32-S3 LCD 1.54\" MUMA",
}

REQUIRED = ("env", "chip", "flash_size", "file", "sha256")


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def load_boards(dist: Path, version: str) -> list[dict]:
    boards = []
    for sidecar in sorted(dist.glob(f"*-{version}.json")):
        info = json.loads(sidecar.read_text())
        missing = [k for k in REQUIRED if k not in info]
        if missing:
            raise ValueError(f"{sidecar.name}: missing {missing}")
        image = dist / info["file"]
        if not image.is_file():
            raise ValueError(f"{sidecar.name}: image {info['file']} not in {dist}")
        digest = sha256(image)
        if digest != info["sha256"]:
            raise ValueError(f"{info['file']}: sha256 {digest} != sidecar {info['sha256']}")
        name = DISPLAY_NAMES.get(info["env"])
        if name is None:
            print(f"warning: no DISPLAY_NAMES entry for {info['env']}", file=sys.stderr)
            name = info["env"]
        boards.append({
            "env": info["env"],
            "chip": info["chip"],
            "flash_size": info["flash_size"],
            "display_name": name,
            "file": info["file"],
            "offset": 0,
            "size": image.stat().st_size,
            "sha256": digest,
        })
    return boards


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--version", required=True)
    ap.add_argument("--dist", type=Path, required=True)
    ap.add_argument("--out", type=Path, help="default: <dist>/manifest.json")
    ap.add_argument("--expect", help="JSON array of envs that must all be present "
                    "(e.g. the output of hardware_envs.py)")
    args = ap.parse_args()

    try:
        boards = load_boards(args.dist, args.version)
    except ValueError as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    if not boards:
        print(f"error: no *-{args.version}.json sidecars in {args.dist}", file=sys.stderr)
        return 1
    if args.expect:
        want = set(json.loads(args.expect))
        got = {b["env"] for b in boards}
        if want - got:
            print(f"error: missing images for {sorted(want - got)}", file=sys.stderr)
            return 1

    manifest = {"schema": SCHEMA, "version": args.version, "boards": boards}
    out = args.out or args.dist / "manifest.json"
    out.write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"wrote {out} ({len(boards)} boards)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
