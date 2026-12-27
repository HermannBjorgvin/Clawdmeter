"""The pieces of one file of tools/voxel/town/, by themselves, in about a second and without compiling anything:

  python3 tools/voxel/piece.py houses                all of it, the six ages side by side, by day and by night, Clawd beside each
  python3 tools/voxel/piece.py houses --only 4       only the 21st
  python3 tools/voxel/piece.py signs --thing SIGN    only that
  python3 tools/voxel/piece.py houses --home         where they stand, drawn by the board's own renderer (a few seconds):
                                                     --glass square (panels.py), --wear 60, --at 100 on the lap, --hour 22, --plus 150: he has built on for so long, --ms 4000 later
  python3 tools/voxel/piece.py houses --out x.png    otherwise tools/voxel/build/piece_houses.png, and with --home piece_houses_home.png

How large they are shown says nothing: the grid under them is one cell of Clawd's, the yellow figures are the size
in cells. Sky pieces are three pixels of the panel a cell, whatever stands in front."""
import argparse
import sys
from pathlib import Path

from PIL import Image, ImageDraw

import town_kit as kit

HERE = Path(__file__).resolve().parent
DAY = {"sky": (150, 198, 226), "ground": (128, 176, 80), "light": (1, 1, 1)}
NIGHT = {"sky": (24, 32, 66), "ground": (40, 64, 62), "light": (.42, .47, .74)}
CLAWD = (222, 117, 82)
MARK = {"smoke": (255, 0, 255), "steam": (255, 0, 255), "light": (255, 200, 0), "blink": (255, 0, 0), "text": (0, 160, 255), "eaves": (0, 220, 0), "eaves_end": (0, 220, 0), "hand": (0, 0, 255), "top": (255, 255, 255), "door": (0, 90, 255)}


def clawd():
    """for the size: as he walks through the world, 26 x 19"""
    a = kit.Drawing(26, 19)
    a.rect(3, 0, 22, 14, CLAWD).rect(0, 6, 2, 9, CLAWD).rect(23, 6, 25, 9, CLAWD).rect(7, 3, 8, 6, (0, 0, 0)).rect(17, 3, 18, 6, (0, 0, 0))
    for x in (4, 8, 16, 20):
        a.rect(x, 15, x + 1, 18, CLAWD)
    return a


def shade(c, glow, when, k=1.0):
    if glow == kit.ALWAYS or (glow and when is NIGHT):
        return tuple(map(int, c))
    if glow:                           # glass by day
        c = (136, 176, 196)
    return tuple(min(255, int(v * l * k)) for v, l in zip(c, when["light"]))


def paint(im, a, x, foot, s, when, glows, marks=False):
    """as the board draws it: every open top is a little lighter"""
    d = ImageDraw.Draw(im)
    top = foot - a.h * s
    for j, row in enumerate(a.cells):
        for i, c in enumerate(row):
            if c is None:
                continue
            glow = glows.get(tuple(c), 0)
            d.rectangle((x + i * s, top + j * s, x + i * s + s - 1, top + j * s + s - 1), fill=shade(c, glow, when))
            if j == 0 or a.cells[j - 1][i] is None:
                d.rectangle((x + i * s, top + j * s - max(1, round(.42 * s)), x + i * s + s - 1, top + j * s - 1), fill=shade([min(255, v * 1.1 + 13) for v in c], glow, when))
    if marks:
        for name, (i, j) in a.marks.items():
            d.rectangle((x + i * s + s // 4, top + j * s + s // 4, x + i * s + s - 1 - s // 4, top + j * s + s - 1 - s // 4), fill=MARK[name], outline=(0, 0, 0))


def text_on(im, a, x, foot, s, age, when):
    """a number on the sign, as world_props.c writes it"""
    glyphs = {"3": 0o71717, "8": 0o75757, "%": 0o51245}
    rgb, glows, dots = kit.WRITING.get(age, ((255, 255, 255), False, False))
    d = ImageDraw.Draw(im)
    x0, y0 = a.marks["text"]
    big, said = 2, "38%"
    left, y0 = x0 + (kit.FIELD[0] - (len(said) * 4 - 1) * big) / 2, y0 + (kit.FIELD[1] - 5 * big) / 2
    for n, c in enumerate(said):
        for k in range(15):
            if glyphs[c] >> (14 - k) & 1:
                for j in range(big):
                    for i in range(big):
                        px, py = x + (left + (n * 4 + k % 3) * big + i) * s, foot - (a.h - y0 - k // 3 * big - j) * s
                        d.rectangle((px, py, px + s * (.8 if dots else 1) - 1, py + s * (.8 if dots else 1) - 1), fill=shade(rgb, kit.ALWAYS if glows else 0, when))


def alone(file, only, thing, out):
    names = [n for n, (f, _) in kit.THINGS.items() if f == file and thing in (None, n)]
    if not names:
        sys.exit("nothing there. %s has: %s" % (file, ", ".join(n for n, (f, _) in kit.THINGS.items() if f == file)))
    glows, him, strips = kit.FILES[file], clawd(), []
    for name in names:
        ages = kit.THINGS[name][1]
        shown, seen = [], {}
        for age in kit.ALL:
            if age not in ages:
                print("%s: nothing for the %s yet" % (name, kit.AGES[age]))
                continue
            key = tuple(map(id, ages[age][0]))
            if key in seen:
                seen[key][0].append(age)
            else:
                seen[key] = ([age], *ages[age])
                shown.append(seen[key])
        shown = [v for v in shown if only is None or only in v[0]]
        most = max(d.h for _, ds, _ in shown for d in ds)
        wide = sum(sum(d.w + 3 for d in ds) + (0 if name.startswith("SKY") else 30) + 4 for _, ds, _ in shown)
        per_row = len(shown) if wide < 330 else (len(shown) + 1) // 2 if wide < 660 else 1
        s = max(3, min(12, 1900 // max(1, max(sum(sum(d.w + 3 for d in ds) + (0 if name.startswith("SKY") else 30) + 4 for _, ds, _ in shown[i:i + per_row]) for i in range(0, len(shown), per_row)))))
        for i in range(0, len(shown), per_row):
            row = shown[i:i + per_row]
            for when in (DAY, NIGHT):
                high = (max(most, 19 if not name.startswith("SKY") else 0) + 7) * s + 22
                im = Image.new("RGB", (1920, high), when["sky"])
                d = ImageDraw.Draw(im)
                foot = high - 22 - 3 * s
                d.rectangle((0, foot, 1920, high), fill=when["ground"])
                for g in range(0, 1920, s):
                    d.line((g, foot, g, foot + (4 if g // s % 10 else 9)), fill=tuple(v // 2 for v in when["ground"]))
                x = 3 * s
                for its, drawings, every in row:
                    label = "%s %s" % (name, " ".join(kit.AGES[a] for a in its) if len(its) < 6 else "always") + (" frames, %d ms" % every if every else "")
                    d.text((x, high - 20), label, fill=(255, 255, 255))
                    if not name.startswith("SKY"):
                        paint(im, him, x, foot, s, when, {})
                        x += 28 * s
                    for a in drawings:
                        paint(im, a, x, foot, s, when, glows, marks=when is DAY)
                        if "text" in a.marks:
                            text_on(im, a, x, foot, s, its[0], when)
                        room = kit.ROOM.get(name)
                        too = room and (a.w > room[0] or a.h > room[1])
                        d.text((x + 2, foot - a.h * s - 14 - s // 2), "%d x %d%s" % (a.w, a.h, " TOO LARGE, there is room for %d x %d" % room if too else ""), fill=(255, 80, 60) if too else (255, 236, 90))
                        if too:
                            print("%s %s is %d x %d; there is room for %d x %d" % (name, kit.AGES[its[0]], a.w, a.h, *room))
                        x += (a.w + 3) * s
                    x += 4 * s
                strips.append(im)
    o = Image.new("RGB", (1920, sum(i.height + 3 for i in strips)))
    y = 0
    for im in strips:
        o.paste(im, (0, y))
        y += im.height + 3
    o.save(out)


# Where to look: on the lap, ms, so much further in the century, wear
LOOK = {"houses": (96, 4600, 0, 0), "signs": (96, 4600, 0, 0), "lamps": (128, 1500, 0, 0), "crew": (88, 1500, 220, 0), "skyline": (420, 1500, 0, 0), "street": (140, 1500, 0, 0),
        "garden": (30, 1500, 0, 0), "traffic": (80, 3000, 900, 0), "yard": (1190, 2000, 0, 0), "landmarks": (505, 1200, 0, 0), "wear": (60, 1500, 0, 62)}


def at_home(file, a, out):
    import re
    import world
    names = re.findall(r"\bTOWN_([A-Z_]+)\b", (world.generated() / "world_town_data.h").read_text().split("enum {")[1].split("}")[0])
    for n in kit.THINGS:
        if n not in names:
            print("%s is new: nobody puts it anywhere yet, so it isn't in the picture. Say where it should stand" % n)
    for n in names:
        if n not in kit.THINGS and n[0] != "N":
            sys.exit("%s is gone, but the world still puts it somewhere" % n)
    world.BUILD.mkdir(exist_ok=True)
    data = world.BUILD / ("piece_%s_data.c" % file)
    text = kit.source(names)
    if not data.exists() or data.read_text() != text:
        data.write_text(text)
    library = world.compile_("piece_%s.so" % file, "-shared", "-fPIC", instead={"world_town_data.c": data})
    at, ms, plus, wear = LOOK.get(file, LOOK["houses"])
    at, wear, plus, ms = (v if v is not None else w for v, w in ((a.at, at), (a.wear, wear), (a.plus, plus), (a.ms, ms)))
    w = world.World(a.glass, library=library)
    pictures = []
    for hour in ((11, 22.5) if a.hour is None else (a.hour,)):
        for age in kit.ALL if a.only is None else (a.only,):
            w["vg_town"], w["vg_wear"], w["vg_start"] = min(5999, age * 1000 + (plus if age < 5 else 0)), wear, at
            now = world.Now(hour=hour, used=(38, 67), fable=31, pace=(55, 48), level=(1, 2), clock=b"%d:%02d" % (hour, hour % 1 * 60), epoch=int(w["vg_epoch"] + hour * 3600))
            w.lib.vg_now(world.ctypes.byref(now))
            w["vg_level"] = 1
            w.lib.vg_reset()
            for t in range(100, ms, 100):
                w.lib.vg_begin(world.ctypes.c_float(t))
            pictures.append((kit.AGES[age], w.picture(ms)))
    columns = 3 if a.only is None else 2
    each = 960 if a.only is not None else 640
    k = each / w.w
    size = (each, round(w.h * k))
    o = Image.new("RGB", (columns * (each + 4), -(-len(pictures) // columns) * (size[1] + 4)), (36, 36, 36))
    for i, (label, im) in enumerate(pictures):
        o.paste(im.resize(size, Image.NEAREST if k > 1.5 else Image.LANCZOS), (i % columns * (each + 4), i // columns * (size[1] + 4)))
    o.save(out)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("file", choices=sorted(f.stem for f in kit.FOLDER.glob("[a-z]*.py")))
    p.add_argument("--home", action="store_true")
    p.add_argument("--only", type=int, choices=kit.ALL)
    p.add_argument("--thing")
    p.add_argument("--out")
    p.add_argument("--glass", default="square")
    for name, kind in (("wear", int), ("at", float), ("hour", float), ("plus", int), ("ms", int)):
        p.add_argument("--" + name, type=kind)
    a = p.parse_args()
    kit.load(whole=a.file)
    out = a.out or str(HERE / "build" / ("piece_%s%s.png" % (a.file, "_home" if a.home else "")))
    Path(out).parent.mkdir(exist_ok=True)
    if a.home:
        at_home(a.file, a, out)
    else:
        alone(a.file, a.only, a.thing, out)
    print(out)


if __name__ == "__main__":
    main()
