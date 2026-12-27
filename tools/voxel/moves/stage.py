"""The stage new movements are drawn on, cell for cell that of the official animations: 55 x 37 cells, he in the
middle of it, the ground under row 36, and a clock of 12 pictures a second.

A pose is a dict {(x, y): colour letter}: o his orange, s its shade, # an eye. official("jumping", 9) is a drawing of
Anthropic's as the firmware has it (firmware/art/clawd/); theirs(...) the same in its colours, with what he holds and
sits in; pose(rows) a new one, written in letters, its last row on the ground and its first column at x 11.

Needs nothing but Python: what the world is built from comes from here (clawd.py). Films and sheets of a movement:
flat.py and look.py."""
import sys
from functools import cache
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "firmware"))

from pack_clawd import load, rgb565  # noqa: E402

W, H, GROUND, LEFT = 55, 37, 36, 11
ORANGE, SHADE, EYE = (222, 117, 82), (189, 105, 74), (0, 0, 0)
HIM = {"o": ORANGE, "s": SHADE, "#": EYE}
FILLED = (16, 20, 16)                  # what the converter fills gaps with


@cache
def _art():
    return {a.name: a for a in load(ROOT / "firmware/art/clawd")}


@cache
def theirs(name, i):
    """{(x, y): rgb}"""
    a = _art()[name]
    colors = [tuple((v >> s & m) * 255 // m for s, m in ((11, 31), (5, 63), (0, 31))) for v in (rgb565(c) for c in a.palette)]
    return {(a.ox + x, a.oy + y): colors[c] for y, row in enumerate(a.frames[i][1]) for x, c in enumerate(row) if c and colors[c] != FILLED}


def official(name, i):
    return {at: "#" if max(c) < 40 else "s" if c[0] < 205 else "o" for at, c in theirs(name, i).items()}


def pose(text, foot=GROUND):
    rows = [r for r in text.strip("\n").split("\n")]
    return {(LEFT + x, foot - len(rows) + 1 + y): c for y, r in enumerate(rows) for x, c in enumerate(r) if c in HIM}


def moved(p, dx=0, up=0):
    return {(x + dx, y - up): c for (x, y), c in p.items()}


def mirrored(p):
    return {(53 - x, y): c for (x, y), c in p.items()}
