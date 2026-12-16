#!/usr/bin/env python3
"""Read the public board catalog and CI build matrix without installing PlatformIO.

    python3 tools/ci/hardware_envs.py             # public IDs for the manifest
    python3 tools/ci/hardware_envs.py --native    # host envs instead
    python3 tools/ci/hardware_envs.py --profiles  # one job per compiler profile
"""

import argparse
import configparser
import json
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


def profiles(cp: configparser.ConfigParser) -> dict[str, list[str]]:
    groups = {}
    for name in envs(cp):
        opts = cp["env:" + name]
        profile = opts.get("extends", "")
        if not profile.startswith("profile:") or profile not in cp:
            raise ValueError(f"{name} must extend one hardware profile")
        # The first member provides the PlatformIO environment for every build
        # in a group. Reject any per-board setting that wouldn't carry over.
        extra = set(opts) - {"extends", "build_src_filter", "custom_hal_defines"}
        if extra:
            raise ValueError(f"{name}: move {sorted(extra)} into a hardware profile")
        if not opts.get("build_src_filter"):
            raise ValueError(f"{name} needs a HAL source filter")
        groups.setdefault(profile.removeprefix("profile:"), []).append(name)
    return groups


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--ini", type=Path, default=DEFAULT_INI)
    ap.add_argument("--native", action="store_true")
    ap.add_argument("--matrix", action="store_true", help="emit env and board pairs")
    ap.add_argument("--profiles", action="store_true", help="emit profile and board pairs")
    args = ap.parse_args()

    cp = read_ini(args.ini)
    names = envs(cp, args.native)
    if not names:
        print(f"no matching envs in {args.ini}", file=sys.stderr)
        return 1
    if args.profiles:
        print(json.dumps([{"profile": name, "board": board_id(cp, "profile:" + name)}
                          for name in profiles(cp)]))
    elif args.matrix:
        print(json.dumps([{"env": name, "board": board_id(cp, "env:" + name) or "native"}
                          for name in names]))
    else:
        print(json.dumps(names))
    return 0


if __name__ == "__main__":
    sys.exit(main())
