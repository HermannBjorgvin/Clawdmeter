#!/usr/bin/env python3
"""Package one raw family application, plus USB boot prefixes and preset data.

    pio run -d firmware -e shared_esp32s3
    python tools/ci/merge_firmware.py --env shared_esp32s3 --version v3.0.0 --out-dir dist

Only bootloaders and partition tables vary with flash size. Never merge the
application into these assets or edit its header: OTA and USB use the same file.
"""

import argparse
import hashlib
import json
import os
import shlex
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

from hardware_envs import DEFAULT_INI, presets

# Application family -> image chip ID. A suffix names a memory variant of a chip.
CHIP_IDS = {"esp32": 0x00, "esp32s3": 0x09, "esp32s3_quad": 0x09, "esp32c6": 0x0D}
APP_OFFSET = 0x10000
PROFILE_SIZE = 0x1000
# Match v2.9.x exactly through the end of the last app slot. USB allocates
# one sector of the unused SPIFFS space to a profile, leaving NVS intact.
SLOT_SIZES = {4: 0x300000, 8: 0x330000, 16: 0x640000, 32: 0xC80000}


def chip_name(family: str) -> str:
    return family.partition("_")[0]


def profile_offset(mb: int) -> int:
    return APP_OFFSET + SLOT_SIZES[mb] * (1 if mb == 4 else 2)


def profile_data(env: str) -> bytes:
    body = f"CM-PROFILE-1\n{env}\n".encode("ascii")
    if len(env) > 40:  # firmware profile::MAX_ID and OTA BEGIN
        raise ValueError(f"preset name too long: {env}")
    body = body.ljust(64, b"\x00")
    return (body + hashlib.sha256(body).digest()).ljust(PROFILE_SIZE, b"\xff")


def partition_csv(mb: int) -> str:
    slot = SLOT_SIZES[mb]
    profile = profile_offset(mb)
    spiffs = profile + PROFILE_SIZE
    coredump = (mb << 20) - 0x10000
    # The published 32 MiB table has a gap before coredump.
    end = 0x1FD0000 if mb == 32 else coredump
    rows = [
        "nvs, data, nvs, 0x9000, 0x5000",
        "otadata, data, ota, 0xe000, 0x2000",
        f"app0, app, ota_0, {APP_OFFSET:#x}, {slot:#x}",
    ]
    if mb != 4:
        rows.append(f"app1, app, ota_1, {APP_OFFSET + slot:#x}, {slot:#x}")
    rows.extend([
        f"cm_profile, 0x40, 0x00, {profile:#x}, {PROFILE_SIZE:#x}",
        f"spiffs, data, spiffs, {spiffs:#x}, {end - spiffs:#x}",
        f"coredump, data, coredump, {coredump:#x}, 0x10000",
    ])
    return "\n".join(rows) + "\n"


def check_chip(data: bytes, family: str) -> None:
    if len(data) < 24 or data[0] != 0xE9 or struct.unpack_from("<H", data, 12)[0] != CHIP_IDS[family]:
        raise ValueError(f"expected an ESP image for {family}")


def check_app(app: bytes, family: str) -> None:
    check_chip(app, family)
    # Every family keeps to the smallest slot, whatever presets it has now.
    if len(app) > SLOT_SIZES[4]:
        raise ValueError(f"{family} application ({len(app)} bytes) exceeds the {SLOT_SIZES[4]} byte limit")
    if app[23] != 1 or hashlib.sha256(app[:-32]).digest() != app[-32:]:
        raise ValueError(f"invalid {family} application digest")
    if f"CM-SHARED-1:{family}\0".encode() not in app:
        raise ValueError(f"missing shared application marker for {family}")
    for env, (owner, _) in presets().items():
        if owner == family and env.encode() + b"\0" not in app:
            raise ValueError(f"missing preset ID {env} in {family} application")


def boot_prefix(factory: bytes, family: str, mb: int, generator: Path) -> bytes:
    """Retain PlatformIO's flash mode, frequency and OTA selection image."""
    chip = chip_name(family)
    start = 0x1000 if chip == "esp32" else 0
    check_chip(factory[start:0x8000], family)
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp) / "partitions.csv"
        table = Path(tmp) / "partitions.bin"
        boot = Path(tmp) / "bootloader.bin"
        ota = Path(tmp) / "boot_app0.bin"
        out = Path(tmp) / "prefix.bin"
        src.write_text(partition_csv(mb))
        subprocess.run([sys.executable, str(generator), "--flash-size", f"{mb}MB",
                        str(src), str(table)], check=True)
        boot.write_bytes(factory[start:0x8000])
        ota.write_bytes(factory[0xE000:APP_OFFSET])
        subprocess.run([sys.executable, "-m", "esptool", "--chip", chip, "merge-bin",
                        "--flash-size", f"{mb}MB", "-o", str(out),
                        hex(start), str(boot), "0x8000", str(table), "0xe000", str(ota)],
                       check=True)
        data = out.read_bytes()
    if len(data) != APP_OFFSET or data[start + 3] >> 4 != mb.bit_length() - 1:
        raise ValueError(f"incorrect bootloader flash size for {family} {mb}MB")
    return data


def package_family(family: str, version: str, build: Path, dist: Path, generator: Path) -> None:
    boards = {env: mb for env, (owner, mb) in presets().items() if owner == family}
    app = (build / "firmware.bin").read_bytes()
    factory = (build / "firmware.factory.bin").read_bytes()
    if factory[APP_OFFSET:] != app:
        raise ValueError(f"factory image does not contain this build at {APP_OFFSET:#x}")
    check_app(app, family)
    dist.mkdir(parents=True, exist_ok=True)
    hashes = {}

    def emit(stem: str, data: bytes) -> None:
        name = f"{stem}-{version}.bin"
        (dist / name).write_bytes(data)
        hashes[name] = hashlib.sha256(data).hexdigest()

    emit(f"shared_{family}", app)
    for mb in sorted(set(boards.values())):
        emit(f"boot_{family}_{mb}MB", boot_prefix(factory, family, mb, generator))
    for env in boards:
        emit(f"preset_{env}", profile_data(env))
    (dist / f"shared_{family}-{version}.json").write_text(json.dumps(hashes, indent=2) + "\n")
    print(f"{family}: {len(app)} application bytes, {len(boards)} presets")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--env", required=True, choices=[f"shared_{family}" for family in CHIP_IDS])
    parser.add_argument("--version", required=True)
    parser.add_argument("--out-dir", type=Path, default=Path("dist"))
    parser.add_argument("--usb-preset", help="also print a local USB flash command for this preset")
    args = parser.parse_args()
    family = args.env.removeprefix("shared_")
    if args.usb_preset and presets().get(args.usb_preset, (None,))[0] != family:
        parser.error("USB preset must belong to the selected family")
    core = Path(os.environ.get("PLATFORMIO_CORE_DIR", Path.home() / ".platformio"))
    packages = Path(os.environ.get("PLATFORMIO_PACKAGES_DIR", core / "packages"))
    workspace = Path(os.environ.get("PLATFORMIO_WORKSPACE_DIR", DEFAULT_INI.parent / ".pio"))
    build = Path(os.environ.get("PLATFORMIO_BUILD_DIR", workspace / "build"))
    package_family(family, args.version, build / args.env, args.out_dir,
                   packages / "framework-arduinoespressif32/tools/gen_esp32part.py")
    if args.usb_preset:
        from make_webtools_manifest import split_image

        mb = presets()[args.usb_preset][1]
        suffix = f"-{args.version}.bin"
        parts = split_image(args.out_dir, f"boot_{family}_{mb}MB{suffix}", 0)
        parts.extend([
            {"offset": APP_OFFSET, "path": f"shared_{family}{suffix}"},
            {"offset": profile_offset(mb), "path": f"preset_{args.usb_preset}{suffix}"},
        ])
        command = ["python", "-m", "esptool", "--chip", chip_name(family), "--port", "PORT", "write-flash"]
        for part in parts:
            command.extend([hex(part["offset"]), str(args.out_dir / part["path"])])
        print(shlex.join(command))


if __name__ == "__main__":
    main()
