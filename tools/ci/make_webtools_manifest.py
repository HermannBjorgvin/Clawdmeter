#!/usr/bin/env python3
"""Emit one ESP Web Tools manifest per stock preset.

    python3 tools/ci/make_webtools_manifest.py --dist dist [--base-url URL]

Split only the USB prefix around NVS so an update preserves BLE bonds and
settings. All boards in one family reference the same raw application.
"""

import argparse
import json
import struct
import sys
from pathlib import Path

PARTITION_TABLE = 0x8000


def preserved_ranges(image: bytes) -> list[tuple[int, int]]:
    """NVS and NVS-keys partitions, as (start, end), from the image's own table.

    Mirrors clawdmeter-flash's device::preserved_ranges."""
    out = []
    table = image[PARTITION_TABLE:PARTITION_TABLE + 0xC00]
    for i in range(0, len(table) - 31, 32):
        e = table[i:i + 32]
        if e[:2] != b"\xaa\x50":
            break
        kind, subtype = e[2], e[3]
        off, size = struct.unpack("<II", e[4:12])
        if kind == 0x01 and subtype in (0x02, 0x04):
            out.append((off, off + size))
    return sorted(out)


def write_segments(length: int, keep: list[tuple[int, int]]) -> list[tuple[int, int]]:
    """The parts of 0..length outside `keep`."""
    out, at = [], 0
    for start, end in keep:
        if start >= length:
            break
        if start > at:
            out.append((at, start))
        at = max(at, end)
    if at < length:
        out.append((at, length))
    return out


def split_image(dist: Path, file: str, offset: int) -> list[dict]:
    """Write the image's parts next to it; return them as (path, offset) parts."""
    image = (dist / file).read_bytes()
    segments = write_segments(len(image), preserved_ranges(image))
    if segments != [(0, 0x9000), (0xE000, 0x10000)]:
        raise ValueError(f"{file}: unexpected NVS layout")
    stem = file[:-4] if file.endswith(".bin") else file
    parts = []
    for n, (start, end) in enumerate(segments):
        name = f"{stem}.part{n}.bin"
        (dist / name).write_bytes(image[start:end])
        parts.append({"path": name, "offset": offset + start})
    return parts

# esptool chip name -> ESP Web Tools chipFamily
CHIP_FAMILIES = {
    "esp32": "ESP32",
    "esp32s2": "ESP32-S2",
    "esp32s3": "ESP32-S3",
    "esp32c3": "ESP32-C3",
    "esp32c6": "ESP32-C6",
    "esp32h2": "ESP32-H2",
}


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--dist", type=Path, required=True)
    ap.add_argument("--manifest", type=Path, help="default: <dist>/manifest-v3.json")
    ap.add_argument("--base-url", default="", help="prefix for part paths")
    args = ap.parse_args()

    manifest = json.loads((args.manifest or args.dist / "manifest-v3.json").read_text())
    if manifest["schema"] != 2:
        raise ValueError("expected a shared firmware catalog")
    base = args.base_url.rstrip("/") + "/" if args.base_url else ""
    prefixes = {}
    for board in manifest["boards"]:
        # Custom wiring needs the desktop app's USB configuration step.
        if board["env"].startswith("diy_"):
            continue
        family = CHIP_FAMILIES.get(board["chip"])
        if family is None:
            print(f"error: no ESP Web Tools family for chip {board['chip']}", file=sys.stderr)
            return 1
        prefix, profile = board["usb"]
        name = prefix["file"]
        if name not in prefixes:
            prefixes[name] = split_image(args.dist, name, prefix["offset"])
        parts = prefixes[name] + [{"path": p["file"], "offset": p["offset"]}
                                  for p in (board, profile)]
        web = {
            "name": f"Clawdmeter — {board['display_name']}",
            "version": manifest["version"],
            "new_install_prompt_erase": True,
            "builds": [{
                "chipFamily": family,
                "parts": [{"path": base + p["path"], "offset": p["offset"]}
                          for p in parts],
            }],
        }
        out = args.dist / f"webtools-{board['env']}.json"
        out.write_text(json.dumps(web, indent=2, ensure_ascii=False) + "\n")
        print(f"wrote {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
