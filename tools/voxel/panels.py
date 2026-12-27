"""Every glass there is: the panels of all the boards, in every way they can
lie, but for those with the minimal UI (BoardCaps::minimal_ui), which never
show the world. The one list the previews and the checks go by.

The radius of the corners is BoardCaps::corner_px; where each number comes from
is said at the board (firmware/src/boards/<board>/caps.cpp).

  python3 tools/voxel/panels.py     the list, and whether it agrees with the boards"""
import re
from dataclasses import dataclass
from pathlib import Path

BOARDS = Path(__file__).resolve().parents[2] / "firmware/src/boards"
ROUND = -1


@dataclass(frozen=True)
class Panel:
    w: int                 # upright
    h: int
    corner: int            # radius in pixels, or ROUND
    boards: tuple          # that have it
    turns: tuple = (0,)    # the quarter turns they offer
    even: bool = False     # takes only even pixels (AMOLED)


PANELS = (
    Panel(466, 466, ROUND, ("waveshare_amoled_175c", "waveshare_amoled_175", "waveshare_amoled_132"), (0, 1, 2, 3), even=True),
    Panel(466, 466, ROUND, ("waveshare_amoled_143",), even=True),
    Panel(480, 480, ROUND, ("waveshare_lcd_21", "waveshare_lcd_28c")),
    Panel(480, 480, 72, ("waveshare_amoled_216", "waveshare_amoled_216_c6"), (0, 1, 2, 3), even=True),
    Panel(480, 480, 0, ("waveshare_lcd_4", "esp32_s3_4848s040", "sensecap_indicator_d1l")),
    Panel(450, 600, 0, ("lilygo_t4s3",), even=True),
    Panel(410, 502, 114, ("waveshare_amoled_206",), even=True),
    Panel(368, 448, 58, ("waveshare_amoled_18", "waveshare_amoled_18_c6"), even=True),
    Panel(320, 480, 0, ("waveshare_lcd_35_c",), (0, 1, 2, 3)),
    Panel(240, 320, 0, ("waveshare_lcd_2",)),
    Panel(240, 320, 0, ("esp32_2432s024c", "esp32_2432s028r"), (0, 1)),
    Panel(320, 240, 0, ("m5stack_fire", "m5stack_core2")),
    Panel(240, 284, 38, ("waveshare_lcd_183",)),
    Panel(284, 240, 38, ("xingzhi_cube_183",)),
    Panel(240, 240, 0, ("waveshare_lcd_154",), (0, 1, 2, 3)),
    Panel(240, 240, 0, ("spotpear_s3_154",)),
    Panel(320, 172, 23, ("waveshare_lcd_147", "waveshare_lcd_147_c6", "waveshare_lcd_147_c6_nontouch")),
    Panel(170, 320, 0, ("lilygo_t_display_s3",)),
    Panel(135, 240, 0, ("m5sticks3",)),
)


def diy_panels():
    """what the DIY boards can be told to have. Their corners are anybody's
    guess, so they are taken to be those of the panel above of that size"""
    corners = {(p.w, p.h): p.corner for p in reversed(PANELS) if p.corner > 0}
    out = []
    for line in (BOARDS / "diy_esp32/catalog.def").read_text().splitlines():
        if m := re.match(r"PANEL\(\d+, \w+, \w+, (\d+), (\d+), (\w+), (\d), .*?(\d+)\)", line):
            w, h, turns = int(m[1]), int(m[2]), int(m[5])
            corner = ROUND if m[4] == "1" else corners.get((w, h)) or corners.get((h, w)) or 0
            out.append(Panel(w, h, corner, ("diy",), tuple(t for t in range(4) if turns >> t & 1), even=m[3] == "QSPI"))
    return out


@dataclass(frozen=True)
class Glass:
    """a panel as somebody looks at it"""
    w: int
    h: int
    corner: int
    boards: tuple          # with the quarter turns: "waveshare_lcd_35_c 1,3"
    turns: tuple           # of those boards together
    even: bool

    @property
    def round(self):
        return self.corner == ROUND

    @property
    def half(self):
        """one of the boards has a C6, which draws a world of this size at half of it"""
        return self.w * self.h > 128000 and any(b.split()[0].endswith("_c6") for b in self.boards)

    @property
    def name(self):
        return "%dx%d%s" % (self.w, self.h, "-round" if self.round else "-r%d" % self.corner if self.corner else "")


def glasses():
    found = {}
    for p in PANELS + tuple(diy_panels()):
        for lying in (0, 1):
            turns = [t for t in p.turns if p.w == p.h or t & 1 == lying]
            if not turns or lying and p.w == p.h:
                continue
            g = found.setdefault((p.h, p.w, p.corner) if lying else (p.w, p.h, p.corner), dict(boards=[], turns=set(), even=False))
            g["boards"] += [b for b in ["%s %s" % (b, ",".join(map(str, turns))) if turns != [0] else b for b in p.boards] if b not in g["boards"]]
            g["turns"] |= set(turns)
            g["even"] |= p.even
    return [Glass(*k, tuple(g["boards"]), tuple(sorted(g["turns"])), g["even"]) for k, g in found.items()]


GLASSES = {g.name: g for g in glasses()}
GLASSES.update({"round": GLASSES["466x466-round"], "square": GLASSES["480x480-r72"]})       # the two the world was made on


def chosen(words):
    """the glasses of a shape, or with a word in their name or that of a board; all of them without words"""
    shapes = dict(round=lambda g: g.round, square=lambda g: g.w == g.h and not g.round, tall=lambda g: g.w < g.h, wide=lambda g: g.w > g.h)
    real = [g for n, g in GLASSES.items() if n == g.name]
    out = []
    for word in words:
        out += [g for g in real if (shapes[word](g) if word in shapes else word == g.name or word not in GLASSES and (word in g.name or any(word in b for b in g.boards)))]
    if words and not out:
        raise SystemExit("no such glass: %s\nthere are %s" % (" ".join(words), " ".join(g.name for g in real)))
    return list(dict.fromkeys(out)) if words else real


def minimal(text):
    return bool(re.search(r"\.minimal_ui\s*=\s*true", text))


def disagreements():
    """boards whose caps.cpp or board.h says something else"""
    out, known = [], {b: p for p in PANELS for b in p.boards}
    for folder in sorted(BOARDS.iterdir()):
        caps = folder / "caps.cpp"
        if not caps.exists() or folder.name in ("template", "sim", "diy_esp32"):
            continue
        p = known.get(folder.name)
        if not p:
            if not minimal(caps.read_text()):
                out.append("%s is not in panels.py" % folder.name)
            continue
        if other := re.search(r'#include "(\.\./\w+/)caps.cpp"', caps.read_text()):     # the same as another board's
            folder = folder / other[1]
        text = "".join((folder / f).read_text() for f in ("caps.cpp", "board.h"))
        if minimal(text):
            out.append("%s has the minimal UI, and no world" % folder.name)
            continue
        corner = int((re.search(r"\.corner_px\s*=\s*(\d+)", text) or [0, 0])[1])
        is_round = bool(re.search(r"\.round_panel\s*=\s*true", text))
        size = [int(m[1]) if (m := re.search(r"define\s+LCD_%s\s+(\d+)" % v, text)) else None for v in ("WIDTH", "HEIGHT")]
        if is_round != (p.corner == ROUND) or (not is_round and corner != p.corner) or any(a and a != b for a, b in zip(size, (p.w, p.h))):
            out.append("%s: %s round %d corner %d, but panels.py has %dx%d corner %d" % (folder.name, size, is_round, corner, p.w, p.h, p.corner))
    return out


if __name__ == "__main__":
    for name, g in GLASSES.items():
        if name == g.name:
            print("%-14s %s%s" % (name, ", ".join(g.boards), " (even pixels)" * g.even))
    print("\n".join(disagreements()) or "the boards agree")
