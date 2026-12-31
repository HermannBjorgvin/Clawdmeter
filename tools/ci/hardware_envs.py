#!/usr/bin/env python3
"""List the PlatformIO build matrix or read the firmware's public presets.

    python3 tools/ci/hardware_envs.py             # hardware envs
    python3 tools/ci/hardware_envs.py --native    # host envs instead
    python3 tools/ci/hardware_envs.py --matrix    # one job per family
"""

import argparse
import configparser
import json
import re
import sys
from pathlib import Path

DEFAULT_INI = Path(__file__).resolve().parents[2] / "firmware" / "platformio.ini"


def read_ini(path: Path) -> configparser.ConfigParser:
    cp = configparser.ConfigParser(inline_comment_prefixes=(";", "#"), interpolation=None)
    with path.open(encoding="utf-8") as ini:
        cp.read_file(ini)
    return cp


def envs(cp: configparser.ConfigParser, native: bool = False) -> list[str]:
    return [section.removeprefix("env:") for section in cp.sections()
            if section.startswith("env:") and (cp[section].get("platform") == "native") == native]


def board_id(cp: configparser.ConfigParser, section: str) -> str | None:
    """Find a literal board ID, following PlatformIO's last-parent-first order."""
    if board := cp[section].get("board"):
        return board
    for parent in reversed(cp[section].get("extends", "").split(",")):
        if parent.strip() and (board := board_id(cp, parent.strip())):
            return board
    return None


def presets(path: Path = DEFAULT_INI.parent / "src/board_presets.def") -> dict[str, tuple[str, int]]:
    """Public board ID -> (family, minimum flash in MiB)."""
    boards = {}
    for line in path.read_text().splitlines():
        line = line.partition("//")[0].strip()
        if not line or line.startswith("#"):
            continue
        match = re.fullmatch(r"PRESET\(\s*(esp32(?:s3(?:_quad)?|c6)?),\s*([a-z0-9_]+),\s*(4|8|16|32)\s*\)", line)
        if not match:
            raise ValueError(f"invalid preset: {line}")
        family, env, size = match.groups()
        if env in boards:
            raise ValueError(f"duplicate preset: {env}")
        boards[env] = (family, int(size))
    return boards


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--ini", type=Path, default=DEFAULT_INI)
    ap.add_argument("--native", action="store_true")
    ap.add_argument("--matrix", action="store_true", help="emit env and board pairs")
    args = ap.parse_args()

    cp = read_ini(args.ini)
    names = envs(cp, args.native)
    if not names:
        print(f"no matching envs in {args.ini}", file=sys.stderr)
        return 1
    if args.matrix:
        print(json.dumps([{"env": name, "board": board_id(cp, "env:" + name) or "native"}
                          for name in names]))
    else:
        print(json.dumps(names))
    return 0


if __name__ == "__main__":
    sys.exit(main())
