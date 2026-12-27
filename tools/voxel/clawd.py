"""Clawd's official frames, straight from the firmware (firmware/art/clawd/),
and how much ground he covers in each of them.

Every ground speed is read off the drawings, so nothing ever slides:
  walking      planted feet drift 6 cells a cycle (the firmware's gait table)
  crab         4 cells a cycle (same table)
  skateboard   the pushing foot slides 3 cells back in one frame of 80 ms; the
               4-cell wheels make a quarter turn a frame, 3.1 cells
  racing car   7-cell wheels, one turn in four frames
  ship, cloud  how fast the ripples run along the hull and the wisps trail
               behind, matched frame against frame
A drawn frame always covers the same distance. When he speeds up or brakes,
the frames themselves play faster or slower.
"""
import math
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "firmware"))

from pack_clawd import generate as pack_art, load as read_art, rgb565  # noqa: E402, F401

IDLE = ("walking", 0)                  # the pose every animation starts from


def rgb(c):
    return ((c >> 11 & 31) * 255 // 31, (c >> 5 & 63) * 255 // 63, (c & 31) * 255 // 31)


class Animation:
    """w x h cells at ox, oy of the 55 x 37 stage; cells: colour indexes, 0 is nothing. thick: a thing, and it is so many of his arms deep; 0: he, as deep as he is"""

    thick = 0

    def __init__(self, w, h, ox, oy, count, palette, cells, holds):
        self.w, self.h, self.ox, self.oy, self.count = w, h, ox, oy, count
        self.palette, self.cells, self.holds = [rgb(c) for c in palette], cells, holds

    def frame(self, f):
        size = self.w * self.h
        return self.cells[f * size:(f + 1) * size]


def load():
    return {a.name: Animation(a.w, a.h, a.ox, a.oy, len(a.frames), [rgb565(c) for c in a.palette],
                              [c for _, rows in a.frames for row in rows for c in row], [ms for ms, _ in a.frames])
            for a in read_art(ROOT / "firmware/art/clawd")}


ANIMATIONS = load()


def cells(name, f, pick):
    """x, y on the stage of all cells of a frame whose colour pick(rgb) likes"""
    a = ANIMATIONS[name]
    return [(a.ox + i % a.w, a.oy + i // a.w) for i, c in enumerate(a.frame(f)) if c and pick(a.palette[c])]


def ours(name, poses, ms=1000 / 12, thick=0):
    """an animation of our own (moves/): poses as {(x, y): letter}, in the official colours, or (r, g, b) for what he has with him. thick: see Animation"""
    xs, ys = [x for p in poses for x, _ in p], [y for p in poses for _, y in p]
    ox, oy, like = min(xs), min(ys), ANIMATIONS["walking"]
    w, h = max(xs) - ox + 1, max(ys) - oy + 1
    if ox < 0 or ox + w > 55:
        raise ValueError("%s: a drawing goes from column %d to %d. The stage has 0 to 54, and the rest would be cut off" % (name, ox, ox + w - 1))
    number = {None: 0, "o": 1, "s": 2, "#": 3}
    more = sorted({c for p in poses for c in p.values() if c not in number})
    number.update((c, 4 + i) for i, c in enumerate(more))
    a = Animation(w, h, ox, oy, len(poses), [], [number[p.get((ox + x, oy + y))] for p in poses for y in range(h) for x in range(w)], [ms] * len(poses))
    a.palette = like.palette[:4] + more
    a.thick = thick
    ANIMATIONS[name] = a


sys.path.insert(0, str(Path(__file__).resolve().parent / "moves"))
import abacus  # noqa: E402
import aboard  # noqa: E402
import bench  # noqa: E402
import eight_ways  # noqa: E402
import slip  # noqa: E402


def drawn(name, f):
    """{(x, y): letter} of an official drawing"""
    letters = {(222, 117, 82): "o", (189, 105, 74): "s"}
    return {c[:2]: v for v in "os#" for c in cells(name, f, lambda p: letters.get(p, "#") == v)}


def eyeless(name, f):
    """what is black in the walk: his eyes, and between his legs the page"""
    p = drawn(name, f)
    return {at: "o" if c == "#" else c for at, c in p.items() if c != "#" or at[1] < 30}


# His walk in eight directions (WAYS in acts.py). After the sets of eight_ways.py come the frames 2 to 6 of the official walk, without eyes.
ours("eight ways", eight_ways.FRAMES + [eyeless("walking", f) for f in range(2, 7)])
# Into his boat and out of it, and the boat without him.
ours("aboard", aboard.POSES)
ours("boat", aboard.BOAT_DRAWINGS)
# On the ice.
ours("slip", slip.POSES)
# At his abacus, and that itself with the bead that comes off it.
ours("counting", abacus.POSES)
ours("abacus", abacus.THINGS, thick=abacus.THICK)
# On the bench.
ours("bench", bench.POSES)


def flow(name, frames, pick, columns, rows, lo, hi):
    """cells per ms that a pattern runs backwards, by laying each frame over the next"""
    a = ANIMATIONS[name]
    distance = ms = 0

    def seen(f):
        return {c for c in cells(name, f, pick) if columns[0] <= c[0] <= columns[1] and rows[0] <= c[1] <= rows[1]}

    for f, g in zip(frames, frames[1:]):
        now, then = seen(f), seen(g)

        def match(shift):
            both = len({(x - shift, y) for x, y in now} & then)
            possible = len([1 for x, _ in now if x - shift >= columns[0]]) + len([1 for x, _ in then if x <= columns[1] - shift])
            return 2 * both / max(1, possible), -shift

        distance += max(range(lo, hi + 1), key=match)
        ms += a.holds[f]
    return distance / ms


def _speed(name, first, last, distance):
    return distance / sum(ANIMATIONS[name].holds[first:last])


# Cells per ms.
WALK = _speed("walking", 2, 7, 6)
CRAB = _speed("crab walking", 1, 9, 4)
SKATE = (3 + math.pi) / 2 / 80
RACE = _speed("racing car", 15, 19, math.pi * 7)
SAIL = flow("sailing scene", range(14, 25), lambda c: c == (148, 93, 24), (11, 42), (35, 35), 2, 9)
FLY = flow("cloud", range(19, 34), lambda c: c[2] > 150, (4, 19), (32, 34), 2, 9)


def ground(name):
    """cells of ground each frame of an animation covers"""
    a = ANIMATIONS[name]
    out = [0.0] * a.count

    def even(first, last, speed):
        for f in range(first, last + 1):
            out[f] = speed * a.holds[f]

    def shares(first, speed, *parts):
        for f, part in enumerate(parts, first):
            out[f] = speed * a.holds[f] * part

    if name == "walking":
        even(2, 6, WALK)
    if name == "crab walking":
        even(1, 8, CRAB)
    if name == "skateboard":
        even(13, 38, SKATE)
        out[39], out[40] = 2, 1.2      # the foot goes down and drags him to a stop
    if name == "racing car":
        even(8, 30, RACE)
    if name == "sailing scene":
        shares(10, SAIL, .15, .35, .6, .85, *[1] * 11, .6, .25)
    if name == "cloud":
        shares(4, FLY, .2, .5, .8, *[1] * 27, .75, .45, .2)
    return out


def rates(name):
    """how fast each frame plays, 1 is the official timing"""
    out = [1.0] * ANIMATIONS[name].count
    if name == "racing car":
        out[8:31] = [.4, .6, .8, 1.0, 1.2, 1.4, 1.6] + [1.75] * 16
    if name == "cloud":
        out[6:36] = [1.25] * 30
    return out


GROUND = {n: ground(n) for n in ANIMATIONS}
RATES = {n: rates(n) for n in ANIMATIONS}


def airborne(name, f):
    """how many cells his feet are off the ground in one of the jumps"""
    a = ANIMATIONS[name]
    rows = [i // a.w for i, c in enumerate(a.frame(f)) if c]
    return max(0, 37 - (a.oy + max(rows) + 1)) if rows else 0
