#!/usr/bin/env python3
"""Build and package all boards in one hardware profile.

    python tools/ci/build_profile.py s3_16_spi --version v1.9.0

Run with the Python that has PlatformIO and esptool installed. As for single
environment builds, PLATFORMIO_BUILD_FLAGS supplies the embedded version.
"""

import argparse
import os
import subprocess
import sys
from pathlib import Path

from hardware_envs import DEFAULT_INI, profiles, read_ini


def main() -> None:
    groups = profiles(read_ini(DEFAULT_INI))
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("profile", choices=groups)
    ap.add_argument("--version", required=True)
    ap.add_argument("--out-dir", type=Path, default=Path("dist"))
    args = ap.parse_args()

    boards = groups[args.profile]
    # Stable source, library and object paths let SCons reuse all unchanged
    # compilation units. Isolate the scratch build from normal pio run/upload.
    project = DEFAULT_INI.parent
    base = Path(os.environ.get("PLATFORMIO_WORKSPACE_DIR", project / ".pio"))
    workspace = base.resolve() / "profiles" / args.profile
    pio = os.environ.get("PIO", "pio")
    for board in boards:
        print(f"Building {args.profile} / {board}", flush=True)
        env = dict(os.environ, CLAWD_BUILD_BOARD=board,
                   PLATFORMIO_WORKSPACE_DIR=str(workspace),
                   PLATFORMIO_BUILD_DIR=str(workspace / "build"))
        subprocess.run([pio, "run", "-d", str(project), "-e", boards[0]], env=env, check=True)
        # Preserve this board's factory image and sidecar before relinking.
        subprocess.run([sys.executable, str(Path(__file__).with_name("merge_firmware.py")),
                        "--env", board, "--build-env", boards[0], "--version", args.version,
                        "--out-dir", str(args.out_dir)], env=env, check=True)


if __name__ == "__main__":
    main()
