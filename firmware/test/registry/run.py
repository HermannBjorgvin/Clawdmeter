#!/usr/bin/env python3
"""Link a single host executable per family with every real capabilities table.

Run each USB preset and each legacy OTA from either slot. Hardware, flash
and NVS are simulated. No PlatformIO toolchain or attached board needed.
"""

from collections import Counter
import hashlib
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
SRC = HERE.parents[1] / "src"
PRESETS = re.findall(r"^PRESET\((\w+), (\w+), (\d+)\)$",
                     (SRC / "board_presets.def").read_text(), re.M)
# The registry's weak references to hooks a board leaves out are null at run
# time. Apple's linker rejects them unless told to leave them to the loader,
# which looks up everything at launch so a missing function can't go unnoticed.
LINK = ["-Wl,-undefined,dynamic_lookup,-bind_at_load"] if sys.platform == "darwin" else []
LEGACY = re.findall(r'LEGACY\((\w+), "([0-9a-f]{64})"\)', (SRC / "legacy_boards.def").read_text())


def check(family: str, out: Path) -> None:
    chip, _, quad = family.partition("_")
    boards = [(board, size) for f, board, size in PRESETS if f == family]
    foreign = next(board for f, board, _ in PRESETS if f != family)
    (out / "sdkconfig.h").write_text(
        f'#define CONFIG_IDF_TARGET "{chip}"\n#define CONFIG_IDF_TARGET_{chip.upper()} 1\n'
        + ('#define CONFIG_SPIRAM_MODE_QUAD 1\n' if quad else '')
    )
    (out / "mbedtls").mkdir(exist_ok=True)
    for header in ("Preferences.h", "Arduino.h", "esp_ota_ops.h", "esp_partition.h", "mbedtls/sha256.h"):
        (out / header).write_text('#include "storage.h"\n')
    cxx = [os.environ.get("CXX", "c++"), "-std=c++20", "-I", str(out), "-I", str(HERE), "-I", str(SRC)]
    objects = []
    for board, _ in boards:
        folder = "diy_esp32" if board.startswith("diy_") else board
        obj = out / f"{board}.o"
        subprocess.run([*cxx, f"-DCLAWD_BOARD={board}", "-c", SRC / "boards" / folder / "caps.cpp",
                        "-o", obj], check=True)
        objects.append(obj)
    app = out / family
    subprocess.run([*cxx, SRC / "board_registry.cpp", SRC / "build_info.cpp",
                    SRC / "profile_store.cpp", HERE / "smoke.cpp",
                    *objects, *LINK, "-o", app], check=True)

    names = set()
    for board, size in boards:
        header = f"CM-PROFILE-1\n{board}\n".encode().ljust(64, b"\0")
        record = header + hashlib.sha256(header).digest()
        def boot(slot=-1, image=b""):
            return subprocess.run([app, board, size, foreign, str(slot)], check=True, input=record + image,
                                  stdout=subprocess.PIPE).stdout

        result = boot()
        for env, digest in LEGACY:
            if board == env:
                for slot in (0, 1):
                    assert boot(slot, bytes.fromhex(digest)) == result
        name = result.decode().strip()
        assert name and name not in names, (board, name)
        names.add(name)
        print(f"{family} / {board} -> {name}")


if __name__ == "__main__":
    # Catch a missing release before a partial lookup table can pass the boot loop.
    counts = Counter(env for env, _ in LEGACY)
    assert len(counts) == 25 and set(counts.values()) == {3}
    assert counts.keys() <= {board for _, board, _ in PRESETS}
    assert len({digest for _, digest in LEGACY}) == len(LEGACY)
    with tempfile.TemporaryDirectory() as folder:
        for family in ("esp32", "esp32s3", "esp32s3_quad", "esp32c6"):
            check(family, Path(folder))
