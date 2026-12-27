"""Is the first picture of the change the meters, pixel by pixel?

  python3 tools/voxel/handover.py [out-folder] [--boards round,216]

Takes the meters out of the simulator (LVGL's picture) and has the renderer draw
them from what ui_measure() found on the glass, with many different numbers,
palettes and settings. Nothing may differ, but for the rounding of one pixel. With a folder it saves both pictures
and where they differ."""
import argparse
import sys
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "simgrid")]
import engine
from profiles import select
from round_meters import told

THEMES = ("", "101418e8eef08a949e5aa0f0243040303c485fb98ae0b050d8604cd8805a8f7ac0", "fff8ec201a14786c60b45a28e8dcc8d8ccb84f8a4fc08020b03028c0592a7850a8")
CASES = [
    dict(s=42, sr=125, w=57, wr=5220, wf=22, pm=1),
    dict(s=0, sr=-1, w=57, wr=5220, wf=0, pm=1),
    dict(s=100, sr=48, w=100, wr=10079, wf=100, pm=1),
    dict(s=1, sr=299, w=2, wr=10000, wf=3, pm=1),
    dict(s=3, sr=2, w=12, wr=9000, wf=24, pm=0),
    dict(s=0, sr=-1, w=48, wr=5442, wf=21, acct="week", pm=1),
    dict(s=88, sr=288, w=88, wr=3420, wf=80, pm=1, rt=1),
    dict(s=88, sr=288, w=88, wr=3420, wf=80, pm=1, rt=2, tf=24),
]


def frame(sim, what):
    sim.send(what)
    w, h, _, _, n = (int(x) for x in sim.recv().split()[1:6])
    return Image.frombytes("RGB", (w, h), sim.io.read(n), "raw", "BGR;16")


def compared(board, here, there):
    d = ImageChops.difference(here, there).convert("L").point(lambda v: 255 if v else 0)
    if board in ("round", "lcd21"):    # beyond the glass the simulator shows the case
        glass = Image.new("L", here.size)
        ImageDraw.Draw(glass).ellipse((1, 1, here.width - 2, here.height - 2), fill=255)
        return ImageChops.multiply(d, glass)
    d.paste(0, (0, 0, 104 if here.width >= 400 else 96, 98))       # at the tap he sets off from his corner
    return d


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("out", nargs="?", type=Path)
    p.add_argument("--boards", default="round,lcd21,216,18,206")
    a = p.parse_args()
    if a.out:
        a.out.mkdir(parents=True, exist_ok=True)
    engine.build(select(a.boards), jobs=1)
    bad = count = rounded = 0
    for board in a.boards.split(","):
        for t, theme in enumerate(THEMES):
            for i, case in enumerate(CASES):
                for stale in (0, 1):
                    if stale and (t or i % 3):
                        continue
                    sims = engine.Engine(board)
                    sim = sims.sims[0]
                    sims.payload(**dict(dict(tf=12), **case, **({"th": theme} if theme else {})))
                    if stale:
                        sims.stale()
                    for again in range(8):     # he may be on his feet, and a drawing further in the second picture
                        sims.step(700 if again else 95000 if stale else 4000)
                        gone = sims.now // 60000 if stale else 0
                        n = told(dict(case, wf=case.get("wf", -1), **{k: max(0, case[k] - gone) if case[k] >= 0 else -1 for k in ("sr", "wr")}), stale, "", "")
                        here, there = frame(sim, "frame"), frame(sim, "change %d %d %f %f %d %d %d %d %d" % (*n.used, *n.pace, *n.level, n.fable, case.get("acct") == "week", stale))
                        d = compared(board, here, there)
                        if not d.histogram()[255]:
                            break
                    for s in sims.sims:
                        s.close()
                    n, count = d.histogram()[255], count + 1
                    if n == 1 and max(abs(p - q) for p, q in zip(here.getpixel(d.getbbox()[:2]), there.getpixel(d.getbbox()[:2]))) <= 8:
                        rounded, n = rounded + 1, 0        # by one step of RGB565, as in round_meters.py
                    if not n:
                        continue
                    bad += 1
                    print("%s, palette %d, numbers %d%s: %d pixels differ in %s" % (board, t, i, " stale" if stale else "", n, d.getbbox()))
                    if a.out:
                        o = Image.new("RGB", (here.width * 3, here.height))
                        for k, im in enumerate((here, there, d.convert("RGB"))):
                            o.paste(im, (k * here.width, 0))
                        o.save(a.out / ("%s-%d-%d-%d.png" % (board, t, i, stale)))
    print("%d pictures, %d of them differ%s." % (count, bad, ", %d by one step in one pixel" % rounded if rounded else ""))
    return bad > 0


if __name__ == "__main__":
    sys.exit(main())
