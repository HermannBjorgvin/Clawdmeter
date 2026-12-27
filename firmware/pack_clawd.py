"""Packs Clawd's animations for the firmware.

art/clawd/*.txt holds the official frames as text (art/clawd/README.md has the
format). Before every build this writes them, packed, to splash_animations.h in
the build folder. Needs nothing but Python, and runs without PlatformIO too:

  python3 firmware/pack_clawd.py OUT.h

Every distinct row of an animation is stored once, as runs of up to 16 cells:
one byte each, length - 1 in the high nibble and the colour in the low one. A
frame is the list of where its rows begin. clawd_frame_row() in
src/clawd_anim.h reads a row back.
"""

import os
import re
import sys
from pathlib import Path

PALETTE_SIZE = 16                      # a colour is a nibble, 0 the background
STAGE_W, STAGE_H = 55, 37

HEADER = """// Packed by firmware/pack_clawd.py from firmware/art/clawd/. Don't edit.
#pragma once
#include <stdint.h>

#define SPLASH_PALETTE_SIZE %d

typedef struct {
    const char *name;
    const char *category;      // "core" | "persona"
    uint8_t  w, h;             // frame size, cells
    uint8_t  ox, oy;           // crop origin on the 55x37 stage
    uint16_t frame_count;
    uint16_t loop_start, loop_end; // loopable region (the whole animation if it has none)
    uint8_t  palette_count;
    const uint16_t *palette;   // RGB565; index 0 = background
    const uint16_t *frames;    // frame_count x h: where in rows each row begins
    const uint8_t  *rows;      // runs until w cells: length - 1 << 4 | palette index
    const uint16_t *holds;     // ms per frame
} splash_anim_def_t;

""" % PALETTE_SIZE


class Animation:
    """What one file says. frames: (ms, rows of palette indices as bytes)"""

    def __init__(self, path):
        self.path, self.frames = path, []
        said, letters, self.palette = {}, {".": 0}, [(0, 0, 0)]
        lines = Path(path).read_text(encoding="utf-8").splitlines()
        for n, line in enumerate(lines, 1):
            def wrong(what):
                raise ValueError("%s:%d: %s" % (path, n, what))

            line = line.rstrip()
            if not line or line.startswith("# "):
                continue
            frame = re.fullmatch(r"frame (\d+) ms", line)
            color = re.fullmatch(r"color (\S) #([0-9A-Fa-f]{6})", line)
            word = re.fullmatch(r"(name|category|origin|loop) (.+)", line)
            if frame:
                if not 0 < int(frame[1]) < 65536:
                    wrong("a frame stays 1 to 65535 ms")
                self.frames.append((int(frame[1]), []))
            elif self.frames:
                try:
                    self.frames[-1][1].append(bytes(letters[c] for c in line))
                except KeyError as c:
                    wrong("no color %s" % c)
            elif color:
                if color[1] in letters:
                    wrong("color %s is there twice" % color[1])
                letters[color[1]] = len(self.palette)
                self.palette.append(tuple(bytes.fromhex(color[2])))
            elif word:
                said[word[1]] = word[2]
            else:
                wrong("not understood: " + line)

        def wrong(what):
            raise ValueError("%s: %s" % (path, what))

        if set(said) < {"name", "category", "origin"} or not self.frames:
            wrong("needs a name, a category, an origin and frames")
        self.name, self.category = said["name"], said["category"]
        self.w, self.h = len(self.frames[0][1][0]) if self.frames[0][1] else 0, len(self.frames[0][1])
        for i, (_, rows) in enumerate(self.frames):
            if len(rows) != self.h or any(len(r) != self.w for r in rows) or not self.w:
                wrong("frame %d isn't %d x %d cells like the first" % (i, self.w, self.h))
        self.ox, self.oy = map(int, said["origin"].split())
        if self.ox + self.w > STAGE_W or self.oy + self.h > STAGE_H:
            wrong("reaches over the %d x %d stage" % (STAGE_W, STAGE_H))
        self.loop = tuple(map(int, said["loop"].split("-"))) if "loop" in said else (0, len(self.frames) - 1)
        if not self.loop[0] <= self.loop[1] < len(self.frames):
            wrong("has no frames %s to loop" % said["loop"])
        if len(self.palette) > PALETTE_SIZE:
            wrong("%d colors, and there is room for %d" % (len(self.palette) - 1, PALETTE_SIZE - 1))


def load(folder):
    out = [Animation(p) for p in sorted(Path(folder).glob("*.txt"))]
    if not out or len({a.name for a in out}) != len(out):
        raise ValueError("%s: no animations, or two with one name" % folder)
    return out


def runs(row):
    out, x = bytearray(), 0
    while x < len(row):
        end = x + 1
        while end < len(row) and end - x < 16 and row[end] == row[x]:
            end += 1
        out.append(end - x - 1 << 4 | row[x])
        x = end
    return out


def pack(animation):
    """(the rows' bytes, for every frame and row where it begins)"""
    packed, known, starts = bytearray(), {}, []
    for _, rows in animation.frames:
        for row in rows:
            if row not in known:
                known[row] = len(packed)
                packed += runs(row)
            starts.append(known[row])
    if len(packed) > 65535:
        raise ValueError("%s: its rows take %d bytes, and there is room for 65535" % (animation.path, len(packed)))
    return packed, starts


def rgb565(c):
    return c[0] >> 3 << 11 | c[1] >> 2 << 5 | c[2] >> 3


def array(kind, name, values, per_line):
    lines = [",".join(map(str, values[i:i + per_line])) for i in range(0, len(values), per_line)]
    return "static const %s %s[%d] = {\n%s};\n" % (kind, name, len(values), ",\n".join(lines))


def source(animations):
    out, table = [HEADER], []
    for a in animations:
        name = "splash_" + re.sub("[^a-z0-9]+", "_", a.name.lower())
        rows, starts = pack(a)
        palette = [rgb565(c) for c in a.palette] + [0] * (PALETTE_SIZE - len(a.palette))
        out += [array("uint16_t", name + "_palette", palette, 16), array("uint8_t", name + "_rows", rows, 32),
                array("uint16_t", name + "_frames", starts, a.h), array("uint16_t", name + "_holds", [ms for ms, _ in a.frames], 32), "\n"]
        table.append('    {"%s", "%s", %s, %s_palette, %s_frames, %s_rows, %s_holds},\n' % (
            a.name, a.category, ", ".join(map(str, (a.w, a.h, a.ox, a.oy, len(a.frames), *a.loop, len(a.palette)))), *[name] * 4))
    out += ["#define SPLASH_ANIM_COUNT %d\n" % len(animations),
            "static const splash_anim_def_t splash_anims[SPLASH_ANIM_COUNT] = {\n", *table, "};\n"]
    return "".join(out)


def generate(art, out):
    """writes out, but only if it says something new: whoever includes it is compiled again"""
    text = source(load(art)).encode()
    out = Path(out)
    if not out.is_file() or out.read_bytes() != text:
        out.parent.mkdir(parents=True, exist_ok=True)
        fresh = out.with_name("%s.%d" % (out.name, os.getpid()))
        fresh.write_bytes(text)
        os.replace(fresh, out)         # whoever reads it now has all of the old one


try:
    Import("env")                      # PlatformIO: a pre: script of every environment
except NameError:
    if __name__ == "__main__":
        if len(sys.argv) != 2:
            sys.exit(__doc__)
        generate(Path(__file__).resolve().parent / "art/clawd", sys.argv[1])
else:
    generated = Path(env.subst("$BUILD_DIR")) / "generated"
    generate(Path(env.subst("$PROJECT_DIR")) / "art/clawd", generated / "splash_animations.h")
    env.Append(CPPPATH=[str(generated)])
