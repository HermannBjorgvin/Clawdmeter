"""Pictures of the voxel world, drawn by the firmware's own renderer.

  python3 tools/voxel/preview.py [options] sheet out.png 1000 2500 ...   some moments (ms), side by side
  python3 tools/voxel/preview.py [options] one out.png 31000             one of them, twice as large, without the case
  python3 tools/voxel/preview.py [options] film out.mp4 0 12000          30 pictures a second; a folder instead of out.mp4: each of them
  python3 tools/voxel/preview.py [options] plan                          when each act begins, loops and leaves (s)

--glass round|square|410x502-r114   which glass; panels.py lists them
--level -1|0|1|2   how hard Claude works (vg_level in world.h)
--weather 0|1|2    over his home (vg_weather); --snow .6,1 how much lies and how much comes down
--town 2500        how far the town has grown: century * 1000 + how far towards the next, 0 (the 17th) to 5999 (the 22nd)
--wear 60          0: in good order, up to 100: it crumbles (both: world_town.h)
--used 100         on the sign, with --hour; -1: nobody knows
--week 90          and of the week: so untidy is his room (world_room.c)
--gap 45000        busy: so many ms at home between two trips; a board has 45000 at its busiest
--seed 7           another order of his trips and of the spinner words
--pace 3           every loop a third as long
--play RACE@1000   have him do that at 1000 ms; more than once is fine
--walk 40,0/40,40  he walks there: x cells to the right of where he sets out, and so many
                   behind his lane, up to eight places; "round": a square and its
                   diagonals, in all eight directions (world_walk.c)
--call 4000        he is needed from then on
--answer 7000      and has been answered then
--hour 10.4        it stays that late, instead of a day in four minutes
--at 610           he begins there on the lap round his home, in cells (0 to 1760)
--lap 1            and has been round once already; what happens at home now and
                   then (world_scenes.c) counts them
DAY=2026-12-24 in the environment is the day it starts, for the moon.
A film needs ffmpeg, but for one into a folder."""
import argparse
import ctypes
import os
import shutil
import subprocess
import sys

from PIL import Image, ImageDraw

from world import Now, World

ROUND = "40,0/0,40/40,0/40,40/0,0/40,40/0,40/0,0"
DESK, CASE, BLACK = (203, 199, 190), (58, 57, 55), (0, 0, 0)


def in_case(glass, im):
    """the glass as it sits on the desk, with the corners it really has"""
    rim, k = 14, 4
    room = rim + 12
    w, h = glass.w + 2 * room, glass.h + 2 * room

    def shape(mode, back, fills):
        o = Image.new(mode, (w * k, h * k), back)
        d = ImageDraw.Draw(o)
        for r, fill in fills:
            box = [(room - r) * k, (room - r) * k, (w - room + r) * k - 1, (h - room + r) * k - 1]
            d.ellipse(box, fill=fill) if glass.round else d.rounded_rectangle(box, (glass.corner + r) * k, fill=fill)
        return o.reduce(k)

    o = shape("RGB", DESK, ((rim + 4, CASE), (rim, BLACK)))
    o.paste(im, (room, room), shape("L", 0, ((0, 255),)).crop((room, room, w - room, h - room)))
    return o


def sheet(pictures, labels, path, columns):
    """side by side, in rows as high as what is in them"""
    gap, line = 4, 22
    rows = [list(zip(pictures, labels))[i:i + columns] for i in range(0, len(pictures), columns)]
    heights = [max(im.height for im, _ in row) + line + gap for row in rows]
    o = Image.new("RGB", (max(sum(im.width + gap for im, _ in row) for row in rows) + gap, sum(heights) + gap), (36, 36, 36))
    d = ImageDraw.Draw(o)
    y = gap
    for row, height in zip(rows, heights):
        x = gap
        for im, label in row:
            d.text((x + im.width // 2, y + line // 2), label, fill=(200, 200, 195), anchor="mm")
            o.paste(im, (x, y + line))
            x += im.width + gap
        y += height
    o.save(path)


def ffmpeg():
    return shutil.which("ffmpeg") or sys.exit("a film needs ffmpeg, and there is none in PATH")


def film(pictures, path, fps=30):
    """a film out of them, as they come"""
    to = None
    for im in pictures:
        im = im.crop((0, 0, im.width & ~1, im.height & ~1))
        if not to:
            to = subprocess.Popen([ffmpeg(), "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", "%dx%d" % im.size, "-r", str(fps), "-i", "-",
                                   "-c:v", "libx264", "-preset", "veryfast", "-crf", "16", "-pix_fmt", "yuv420p", path], stdin=subprocess.PIPE)
        to.stdin.write(im.tobytes())
    to.stdin.close()
    if to.wait():
        sys.exit("ffmpeg ended with %d" % to.returncode)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--glass", default="round")
    p.add_argument("--level", type=int, default=-1)
    p.add_argument("--pace", type=float, default=1)
    p.add_argument("--gap", type=float)
    p.add_argument("--seed", type=int, default=1)
    p.add_argument("--weather", type=int, default=0)
    p.add_argument("--snow")
    p.add_argument("--town", type=int, default=0, metavar="0-5999")
    p.add_argument("--wear", type=int, default=0, metavar="0-100")
    p.add_argument("--used", type=int, default=42)
    p.add_argument("--week", type=int, default=67)
    p.add_argument("--play", action="append", default=[])
    p.add_argument("--walk", metavar="X,DEEP/X,DEEP...")
    p.add_argument("--call", type=float)
    p.add_argument("--answer", type=float)
    p.add_argument("--hour", type=float)
    p.add_argument("--at", type=float)
    p.add_argument("--lap", type=int, default=0)
    p.add_argument("what", choices=("sheet", "one", "film", "plan"))
    p.add_argument("out", nargs="?")
    p.add_argument("moments", nargs="*", type=float)
    a = p.parse_intermixed_args()
    if not 0 <= a.town <= 5999 or not 0 <= a.wear <= 100:
        p.error("--town goes from 0 to 5999 and --wear from 0 to 100")

    w = World(a.glass)
    w["vg_level"], w["vg_pace"], w["vg_weather"], w["vg_laps"] = a.level, a.pace, a.weather, a.lap
    w["vg_seed"] = a.seed
    w["vg_town"], w["vg_wear"] = a.town, a.wear
    if a.gap is not None:
        w["vg_gap"] = a.gap
    if a.snow:
        w.lib.vg_snow(*map(float, a.snow.split(",")))
    if a.at is not None:
        w["vg_start"] = a.at
    if a.hour is not None:
        now = Now(hour=a.hour, used=(a.used, a.week), fable=31, pace=(55, 48), level=(1, 2), clock=b"%d:%02d" % (a.hour, a.hour % 1 * 60),
                  epoch=int(w["vg_epoch"] + a.hour * 3600))
        w.lib.vg_now(ctypes.byref(now))
    w.lib.vg_reset()
    todo = [(float(v.split("@")[1]), lambda v=v: w.play(v.split("@")[0])) for v in a.play]
    if a.walk:
        todo.append((300, lambda: w.walk([tuple(map(float, v.split(","))) for v in (ROUND if a.walk == "round" else a.walk).split("/")])))
    if a.call is not None:
        todo.append((a.call, lambda: w.lib.vg_call(120000)))
    if a.answer is not None:
        todo.append((a.answer, w.lib.vg_calm))
    todo.sort(key=lambda v: v[0])

    def moment(t):
        while todo and todo[0][0] <= t:
            at, do = todo.pop(0)
            w.lib.vg_begin(at)
            do()
        return w.picture(t)

    if a.what == "plan":
        for name, *times in w.plan():
            print("%-10s" % name, " ".join("%8.2f" % (t / 1000) if t is not None else "       -" for t in times))
    elif a.what == "one":
        moment(a.moments[0]).resize((w.w * 2, w.h * 2), Image.NEAREST).save(a.out)
    elif a.what == "sheet":
        few = len(a.moments) <= 12
        pictures = [in_case(w.glass, moment(t)) for t in a.moments]
        sheet(pictures if few else [im.resize((im.width * 300 // im.height, 300), Image.LANCZOS) for im in pictures], ["%.1f s" % (t / 1000) for t in a.moments], a.out, min(len(pictures), 4 if few else 8))
    else:
        first, last = a.moments
        pictures = (in_case(w.glass, moment(first + i * 1000 / 30)) for i in range(int((last - first) * 30 / 1000)))
        if a.out.endswith(".mp4"):
            film(pictures, a.out)
        else:
            os.makedirs(a.out, exist_ok=True)
            for i, im in enumerate(pictures):
                im.save("%s/%05d.png" % (a.out, i), compress_level=1)


if __name__ == "__main__":
    main()
