"""Every way in and out: he goes from home to each place and comes back, at
normal speed, the same trip by day, at dusk, at night, in snow and under the
northern lights in Advent side by side.

  python3 tools/voxel/trips.py film out.mp4 [--glass square]             one film of all nine
  python3 tools/voxel/trips.py sheet out.png --act SAIL --light dusk     every third picture of one, or --every 1, --way in|out
  python3 tools/voxel/trips.py times                                     when each begins to turn, in ms

--at 610 begins there on the lap round his home; --act, --light: only these, and
may be named more than once. --to KICK: from the place straight on to that one;
--to CALL: an alert calls him back."""
import argparse
import ctypes
import multiprocessing
import os
import sys

from PIL import Image, ImageDraw, ImageFont

from preview import film, in_case, sheet
from world import Now, World, compile_

TRIPS = {"KICK": "the pitch", "BALL": "the court", "DANCE": "the jazz club", "SKATE": "New York", "RACE": "the race", "SAIL": "the sea", "FLY": "a flight",
         "TYPE": "the server farm", "SLEUTH": "the case"}
ALERT = "CALL"                         # as --to: somebody needs him while he is there
# the hour, vg_weather, and the time if it has to be that evening: 25 December 2026, 22:00, is one with northern lights
LIGHTS = {"day": (10.5, 0, 0), "dusk": (18.4, 0, 0), "night": (22.0, 0, 0), "snow": (14.0, 2, 0), "aurora": (22.0, 2, 1798236000)}
BEGINS = 3000                          # he is told to go then
STEP = 1000 / 30


def world(glass, light, at):
    w = World(glass)
    hour, w["vg_weather"], epoch = LIGHTS[light]
    w["vg_level"], w["vg_pace"], w["vg_start"] = 0, 2, at
    now = Now(hour=hour, epoch=epoch, used=(42, 67), fable=31, pace=(55, 48), level=(1, 2), clock=b"%d:%02d" % (hour, hour % 1 * 60))
    w.lib.vg_now(ctypes.byref(now))
    w.lib.vg_reset()
    return w


def go(w, act):
    if act == ALERT:
        w.lib.vg_call(ctypes.c_float(3000))
    else:
        w.play(act)


def stages(w):
    """how many places are there, and how long the last one has been, ms"""
    out = ctypes.create_string_buffer(200)
    w.lib.vg_where(out, 200)
    there = out.value.decode().split()
    return len(there), int(there[-1].split("@")[1])


def times(glass, act, at, to):
    """when he begins, when the ground begins to turn, and when it turns back (or into the next)"""
    w = world(glass, "day", at)
    t, begins, turns = 0, None, []
    was = 0
    while t < 60000 and len(turns) < 2:
        w.lib.vg_begin(ctypes.c_float(t))
        if t == BEGINS:
            w.play(act)
        if w.act() == act and begins is None:
            begins = t
            if to:
                go(w, to)
        n, age = stages(w)
        if age < was and begins is not None:
            turns.append(t - age)
        was = age
        t += 10
    return begins, *turns


def pictures(job):
    """the ways in and out of one trip in one light: [ms, picture as it is on the desk]"""
    glass, act, light, at, to, ways, every = job
    begins, there, back = times(glass, act, at, to)
    spans = {"in": (begins - 300, there + 3000), "out": (back - 700, back + 3000)}
    w = world(glass, light, at)
    w.lib.vg_begin(ctypes.c_float(BEGINS))
    w.play(act)
    gone = 0
    out = []
    for way in ways:
        t = spans[way][0]
        while t < spans[way][1]:
            if to and not gone and t > begins + 50:
                w.lib.vg_begin(ctypes.c_float(begins + 50))
                go(w, to)
                gone = 1
            if to and not gone:
                w.lib.vg_begin(ctypes.c_float(t))
            im = w.picture(t)
            out.append((way, t, t - (there if way == "in" else back), w.w, w.h, im.tobytes()))
            t += STEP * every
    return out


def shown(glass, one):
    return in_case(glass, Image.frombytes("RGB", one[3:5], one[5]))


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--glass", default="round")
    p.add_argument("--act", action="append", choices=TRIPS)
    p.add_argument("--light", action="append", choices=LIGHTS)
    p.add_argument("--way", action="append", choices=("in", "out"))
    p.add_argument("--at", type=float, default=64)
    p.add_argument("--to", choices=[*TRIPS, ALERT])
    p.add_argument("--every", type=int, default=3)
    p.add_argument("--height", type=int, default=200)
    p.add_argument("--from", dest="first", type=float, default=-1e9, help="ms after it begins to turn")
    p.add_argument("--until", type=float, default=1e9)
    p.add_argument("what", choices=("film", "sheet", "times"))
    p.add_argument("out", nargs="?")
    a = p.parse_args()
    acts, lights, ways = a.act or list(TRIPS), a.light or list(LIGHTS), a.way or ["in", "out"]
    compile_("world.so", "-shared", "-fPIC")
    if a.what == "times":
        for act in acts:
            print("%-7s" % act, *("%7.0f" % t for t in times(a.glass, act, a.at, a.to)))
        return
    every = 1 if a.what == "film" else a.every
    glass = world(a.glass, "day", 64).glass
    jobs = [(a.glass, act, light, a.at, a.to, ways, every) for act in acts for light in lights]
    with multiprocessing.get_context("spawn").Pool(min(len(jobs), os.cpu_count() or 4, 8 if a.what == "film" else 16), maxtasksperchild=1) as pool:
        done = pool.imap(pictures, jobs)
        if a.what == "sheet":
            cells = [(act, light, one) for (_, act, light, *_), of in zip(jobs, done) for one in of if a.first <= one[2] <= a.until]
            ims = []
            for _, _, one in cells:
                im = Image.frombytes("RGB", one[3:5], one[5])
                ims.append(im.resize((im.width * a.height // im.height, a.height), Image.LANCZOS) if a.height != im.height else im)
            sheet(ims, ["%s %s %s %+d" % (act, light, one[0], one[2]) for act, light, one in cells], a.out, max(1, 2000 // (ims[0].width + 4)))
            return
        film(frames(glass, acts, lights, done), a.out)


def frames(glass, acts, lights, done):
    """the lights beside each other, two or three in a row, and the name of the trip above"""
    font = ImageFont.load_default(34)
    head = 64
    for act in acts:
        rows = [next(done) for _ in lights]
        for together in zip(*rows):
            ims = [shown(glass, one) for one in together]
            w, h = ims[0].size
            across = min(3 if len(ims) > 4 else 2, len(ims))
            o = Image.new("RGB", (w * across, head + h * -(-len(ims) // across)), (36, 36, 36))
            d = ImageDraw.Draw(o)
            name = "%s: %s" % (TRIPS[act], "the way there" if together[0][0] == "in" else "the way back")
            d.text((o.width // 2, head // 2), name[0].upper() + name[1:], fill=(236, 234, 226), font=font, anchor="mm")
            for i, im in enumerate(ims):
                empty = across - min(across, len(ims) - i // across * across)          # places in this row
                o.paste(im, (i % across * w + empty * w // 2, head + i // across * h))
            yield o


if __name__ == "__main__":
    sys.exit(main())
