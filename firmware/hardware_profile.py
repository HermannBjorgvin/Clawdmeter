"""Compile the selected family's presets, isolating each HAL in a C++ namespace."""

import re
from pathlib import Path

from SCons.Script import COMMAND_LINE_TARGETS

Import("env")

if any(target.startswith("upload") for target in COMMAND_LINE_TARGETS):
    raise ValueError(
        "Direct upload lacks a board preset and the correct partition layout. "
        "Flash a packaged USB image instead (docs/development.md)."
    )

src = Path(env.subst("$PROJECT_SRC_DIR"))
family = env["PIOENV"].removeprefix("shared_")
if family.partition("_")[0] != env.BoardConfig().get("build.mcu"):
    raise ValueError(f"Unexpected hardware environment: {env['PIOENV']}")

rows = (src / "board_presets.def").read_text().splitlines()
boards = {}
for row in rows:
    if not row.startswith("PRESET("):
        continue
    chip, board, _ = re.fullmatch(r"PRESET\((\w+), (\w+), (\d+)\)", row).groups()
    if chip != family:
        continue
    folder = "diy_esp32" if board.startswith("diy_") else board
    if folder in boards or not (src / "boards" / folder).is_dir():
        raise ValueError(f"Duplicate or missing HAL folder: {folder}")
    boards[folder] = board

env.Replace(SRC_FILTER=["+<*>", "-<boards/>"] + [f"+<boards/{b}/>" for b in boards])


def board_options(env, node):
    path = Path(node.srcnode().get_abspath())
    if path.parent.parent != src / "boards":
        return node
    board = boards[path.parent.name]
    flags = [("CLAWD_BOARD", board)]
    if board == "lilygo_t4s3":
        flags.append("XPOWERS_CHIP_SY6970")
    else:
        flags.append("XPOWERS_CHIP_AXP2101")
    return env.Object(node, CPPDEFINES=list(env["CPPDEFINES"]) + flags)


env.AddBuildMiddleware(board_options)
