"""What a file in tools/voxel/town/ is written with. A file describes drawings,
one for each of the six ages, and says where the smoke, the light or the writing
goes. Where a thing stands and what it does is firmware/src/voxel/world_ages.c.

    from town_kit import *

    a = Drawing(48, 26)                        # w x h cells; one cell is one pixel of Clawd, who is 26 wide and 19 high
    a.rect(10, 13, 38, 25, PLASTER)            # corners included, from the top left; None makes a hole
    a.rows(4, 0, ("..rr..", ".rrrr."), {"r": RED})
    a.mark(smoke=(34, 0))                      # MARKS below. A cell of the drawing
    piece("HOUSE", 0, a)                       # ages 0 to 5. (3, 4): the same in both, ALL: in every one

piece(name, age, a, b, every=300) are frames, a change every 300 ms.
piece(name, age, a, b) without it are several kinds of the same thing.
All colours of props.py are there by name, and any (r, g, b) will do: a file has
256 of its own. glow(CYAN) shines by day and night, glow(PANE, AT_NIGHT) is glass
by day and lit by night (LAMPLIGHT is that already).

Look at it:  python3 tools/voxel/piece.py houses"""
import subprocess
import traceback
from pathlib import Path

import clawd  # noqa: F401            it says where pack_clawd is
import props
from pack_clawd import Animation
from props import *  # noqa: F403
from rows import Rows

GRANITE, GRANITE_LIGHT, GRANITE_DARK = (98, 100, 108), (150, 152, 156), (70, 74, 86)

HOLLOW = (38, 44, 46)
HARD_HAT = ('..yYYyyy..', '.yyYYyyyy.', '.yyyyyyyy.', '.hhhhhhhhhh')              # everybody who builds wears one, and nobody any other
HAT_KEY = {'y': (250, 206, 70), 'Y': (255, 232, 140), 'h': (222, 164, 44)}
CEDAR, CEDAR_DARK = (150, 118, 92), (114, 88, 70)          # wood of the 21st century: further from his orange than what was there
BRONZE_DARK, BRONZE, BRONZE_LIGHT, RUBBED = (70, 116, 104), (112, 170, 148), (160, 208, 184), (206, 160, 80)       # nothing in props.py has them now

HERE = Path(__file__).resolve().parent
FOLDER = HERE / "town"
AGES = ("17th", "18th", "19th", "20th", "21st", "22nd")
ALL = tuple(range(6))
ALWAYS, AT_NIGHT = 1, 2
# What a mark can say. smoke, steam: comes out here. light: a lamp hangs here and lights the ground. blink: a red one that
# blinks. text: the top left corner of the 33 x 10 cells the sign writes on. door: the middle of its foot; the path leads there. eaves, eaves_end: the lamps of Advent hang
# between them. hand: where what somebody carries is. top: somebody can stand here. window, window_end: from here up to there is the window that stays lit
# when nobody has come for long.
MARKS = ("smoke", "steam", "light", "blink", "text", "eaves", "eaves_end", "hand", "top", "door", "window", "window_end")
NO_MARK = 127
FIELD = (23, 6)                        # of the figures on the sign
# The room there is for each thing where it stands: w, h. Larger is drawn too, but stands in something's way.
ROOM = {"HOUSE": (58, 46), "GOAT": (16, 14), "SIGN": (26, 36), "LAMP": (14, 30), "CREW": (16, 15), "CREW_CARRY": (16, 18), "CREW_WAIT": (16, 15), "CREW_LUNCH": (16, 15), "CREW_FREE": (16, 15),
        "FOREMAN": (16, 15), "YARD_HOUSE": (40, 24), "YARD_BENCH": (24, 9), "POST": (8, 12), "LETTERS": (12, 6), "FENCE": (24, 9), "FENCE_DOWN": (24, 9), "PATH": (16, 8),
        "YARD": (20, 16), "CART": (42, 24), "PASSER": (44, 24), "SCAFFOLD": (60, 46), "BOUGH": (9, 9), "IVY": (60, 40), "WEEDS": (13, 19), "NEST": (8, 6), "BEACON": (27, 40),
        "MILL": (40, 42), "WELL": (16, 16), "RAIL": (24, 10), "SKY": (40, 64), "SKY_FLYER": (16, 21), "SKY_CRANE": (26, 44), "SKY_CREW": (4, 4)}

SKY_COLORS = 176                       # in all of skyline.py
THINGS = {}                            # name: (file, {age: (drawings, every)})
FILES = {}                             # file: its glow
SNOW = {}                              # file: what snow does to a colour of it (snowy, dry)
WRITING = {}                           # age: (rgb, glows, dots)
_file = None


class Drawing(props.Drawing):
    def __init__(self, w, h):
        super().__init__(w, h)
        self.marks, self.snowed, self.swayed = {}, 0, 0

    def mark(self, **where):
        for name in where:
            assert name in MARKS, "no such mark: %s. There are %s" % (name, ", ".join(MARKS))
        self.marks.update(where)
        return self

    def snow(self, rows=1):
        """1: snow stays on what is open to the sky; more: also on so many rows from the top"""
        self.snowed = rows
        return self

    def sway(self, cells):
        """in the wind, so far at the top"""
        self.swayed = cells
        return self

    def rows(self, x, y, rows, key):
        """a picture in letters: anything that isn't in key is left as it is"""
        for j, row in enumerate(rows):
            for i, c in enumerate(row):
                if c in key:
                    self.rect(x + i, y + j, x + i, y + j, key[c])
        return self

    def put(self, other, x=0, y=0):
        """another drawing on top of this one"""
        for j, row in enumerate(other.cells):
            for i, c in enumerate(row):
                if c is not None:
                    self.rect(x + i, y + j, x + i, y + j, c)
        return self

    def copy(self):
        d = Drawing(self.w, self.h).put(self)
        d.marks, d.snowed, d.swayed = dict(self.marks), self.snowed, self.swayed
        return d

    def flipped(self):
        d = self.copy()
        d.cells = [r[::-1] for r in d.cells]
        d.marks = {k: (self.w - 1 - v[0], v[1]) for k, v in d.marks.items()}
        return d


def old(name):
    """one that has always been in the world, from props.py"""
    a = props.DRAWINGS[name]
    return Drawing(a.w, a.h).put(a).sway(props.SWAY.get(name, 0))


def nothing():
    """for an age that has none"""
    return Drawing(1, 1)


def piece(name, age, *drawings, every=0):
    for k in (age if isinstance(age, (tuple, range, list)) else (age,)):
        THINGS.setdefault(name, (_file, {}))[1][k] = (list(drawings), every)


def glow(color, when=ALWAYS):
    FILES[_file][color] = when
    return color


def snowy(color, shade=False):
    """snow comes to lie on all of this colour, not only on its open tops: a roof, the lit side of a crown.
    shade: where it is a little darker. For a colour of its own; one step of blue nobody sees"""
    SNOW[_file][color] = 8 if shade else 4
    return color


def dry(color):
    """no snow on this one: it is under a roof, or too thin"""
    SNOW[_file][color] = 16
    return color


def writing(age, color, glows=False, dots=False):
    """how the sign writes in that age"""
    WRITING[age] = (color, glows, dots)


def painter(f):
    """The official Micro Painter without his brush, drawing 0 or 1: 8 wide and 9 high, in the lower left of 16 x 15,
    with room for a hat over him and a tool beside him. Never change him: a hat goes on him, a tool beside him."""
    a = Drawing(16, 15)
    for y, row in enumerate(Animation(HERE / "painter.txt").frames[f][1]):
        for x, c in enumerate(row):
            if c:
                a.rect(x - 1, y + 6, x - 1, y + 6, (222, 117, 82) if c == 1 else BLACK)  # noqa: F405
    return a


def _run(path, text):
    global _file
    _file = path.stem
    FILES[_file] = dict(props.GLOW)
    SNOW[_file] = {}
    exec(compile(text, str(path), "exec"), {"__name__": "town." + _file, "__file__": str(path)})


def load(whole=None):
    """All files. If another one than whole is broken just now, it is taken as it was committed"""
    for path in sorted(FOLDER.glob("*.py")):
        kept = dict(THINGS)
        try:
            _run(path, path.read_text(encoding="utf-8"))
        except Exception:
            if whole is None or path.stem == whole:
                raise
            print("%s is broken just now; I take the committed one\n  %s" % (path.name, traceback.format_exc().strip().splitlines()[-1]))
            THINGS.clear()
            THINGS.update(kept)
            before = subprocess.run(["git", "show", "HEAD:./town/" + path.name], cwd=HERE, stdout=subprocess.PIPE, text=True)
            if before.returncode == 0:
                _run(path, before.stdout)
    return THINGS


# ---- For the board

def table():
    arts, rows, marks, colors, glows, things = [], Rows(), [], [], [], []
    palettes, sky = {}, [0]
    for name in THINGS:
        file, _ = THINGS[name]
        palettes.setdefault(file, [])
    pieces = {}
    for name, (file, ages) in THINGS.items():
        for age, (drawings, _) in ages.items():
            for d in drawings:
                pieces.setdefault(id(d), (d, file))
                for row in d.cells:
                    for c in row:
                        if c is not None and tuple(c) not in palettes[file]:
                            palettes[file].append(tuple(c))
    first = {}
    for file, palette in palettes.items():
        assert len(palette) <= 256, "%s has %d colours, and there is room for 256" % (file, len(palette))
        first[file] = len(colors)
        if "SKY" in THINGS and THINGS["SKY"][0] == file:
            assert len(palette) <= SKY_COLORS, "%s has %d colours, and there is room for %d" % (file, len(palette), SKY_COLORS)
            sky[0] = len(palette)
        colors += palette
        glows += [FILES[file].get(c, 0) or SNOW[file].get(c, 0) for c in palette]       # a lamp stays a lamp

    def runs_of(d, palette):
        for y, row in enumerate(d.cells):
            x = 0
            while x < d.w:
                end = x + 1
                if row[x] is not None:
                    while end < d.w and row[end] == row[x]:
                        end += 1
                    yield y, x, end, palette.index(tuple(row[x]))
                x = end

    def art_of(d, file):
        its = [d.marks.get(m, (NO_MARK, NO_MARK)) for m in MARKS]
        if its not in marks:
            marks.append(its)
        arts.append((d.w, d.h, d.snowed, round(d.swayed * 10), rows.add(d.w, d.h, list(runs_of(d, palettes[file])), file), first[file], marks.index(its)))
        return len(arts) - 1

    for name, (file, ages) in THINGS.items():
        assert set(ages) == set(ALL), "%s: nothing for the %s" % (name, ", ".join(AGES[a] for a in ALL if a not in ages))
        seen, row = {}, []
        for age in ALL:
            drawings, every = ages[age]
            key = tuple(map(id, drawings))
            if key not in seen:
                seen[key] = len(arts)
                for d in drawings:
                    art_of(d, file)
            row.append((seen[key], len(drawings), every))
        things.append((name, row))
    rows.finish()
    assert len(marks) < 256
    return things, [(*a[:4], *rows.place(a[4]), *a[5:]) for a in arts], rows, marks, colors, glows, sky[0]


HEADER = """#pragma once
#include "world_data.h"

// Made by tools/voxel/gen.py from tools/voxel/town/; don't edit. The tables are
// in world_town_data.inc. Only the names are here, so a drawing that changes
// changes only that file.

#define TOWN_PROP 300                  // prop ids from here on: TOWN_ART[id - TOWN_PROP]
enum {
%s
};
// Places in a drawing, from its top left (town_kit.py says what each is for)
enum { %s, MARKS_OF_IT };
#define NO_MARK 127
typedef struct {
    uint8_t w, h, snow, sway;          // as SNOW_ON_PROP and PROP_SWAY
    uint16_t row0, inks, runs, color0;             // as in PropArt; its colours begin there in TOWN_RGB
    uint8_t marks;                     // which of TOWN_MARKS
} TownArt;
typedef struct { uint16_t art; uint8_t many; uint16_t every; } TownThing;      // every: frames, ms each. 0: that many kinds of it
typedef struct { uint8_t rgb[3], glows, dots; } TownInk;
extern const TownThing TOWN_THINGS[N_TOWN_THINGS][6];
extern const TownArt TOWN_ART[];
extern const int8_t TOWN_MARKS[][MARKS_OF_IT][2];
extern const uint16_t TOWN_ROWS[];
extern const uint8_t TOWN_BYTES[], TOWN_INKS[];
extern const uint8_t TOWN_RGB[][3], TOWN_GLOW[];
extern const TownInk TOWN_INK[6];
extern const int TOWN_SKY_COLORS;      // so many of TOWN_RGB are the skyline's
"""


def _lines(items, per):
    return ",\n".join(",".join(items[i:i + per]) for i in range(0, len(items), per))


def header():
    names = ["TOWN_" + n for n in THINGS] + ["N_TOWN_THINGS"]
    return HEADER % (",\n".join("    " + ", ".join(names[i:i + 8]) for i in range(0, len(names), 8)), ", ".join("MARK_" + m.upper() for m in MARKS))


def source(names=None):
    """names: those the header has; others are left out (piece.py --home)"""
    things, arts, rows, marks, colors, glows, sky = table()
    braced = lambda v: "{%s}" % ",".join(braced(x) if isinstance(x, (tuple, list)) else str(int(x)) for x in v)  # noqa: E731
    ink = [WRITING.get(a, ((255, 255, 255), False, False)) for a in ALL]
    return "".join([
        '#include "world_town_data.h"\n\n// Made by tools/voxel/gen.py; don\'t edit.\n\n',
        "const TownThing TOWN_THINGS[N_TOWN_THINGS][6] = {\n%s};\n" % ",\n".join("[TOWN_%s] = %s" % (n, braced(r)) for n, r in things if names is None or n in names),
        "const TownArt TOWN_ART[] = {\n%s};\n" % _lines([braced(a) for a in arts], 3),
        "const int8_t TOWN_MARKS[][MARKS_OF_IT][2] = {\n%s};\n" % _lines([braced(m) for m in marks], 2),
        "const uint16_t TOWN_ROWS[] = {\n%s};\n" % _lines([str(r) for r in rows.rows], 24),
        "const uint8_t TOWN_BYTES[] = {\n%s};\n" % _lines([str(b) for b in rows.bytes], 80),
        "const uint8_t TOWN_INKS[] = {\n%s};\n" % _lines([str(i) for i in rows.inks], 60),
        "const uint8_t TOWN_RGB[][3] = {\n%s};\n" % _lines([braced(c) for c in colors], 12),
        "const uint8_t TOWN_GLOW[] = {\n%s};\n" % _lines([str(g) for g in glows], 60),
        "const TownInk TOWN_INK[6] = {%s};\n" % ",".join(braced((c, g, d)) for c, g, d in ink),
        "const int TOWN_SKY_COLORS = %d;\n" % sky])
