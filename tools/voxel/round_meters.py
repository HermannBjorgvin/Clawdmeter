"""Are the meters of a round panel and Voxel World the same where they meet?

  python3 tools/simgrid/simgrid.py build --boards round,lcd21     (or let this do it)
  python3 tools/voxel/round_meters.py [out-folder]

Takes the screen at rest out of the simulator (ui_round.cpp, drawn by LVGL) with
many different numbers, tells the world the same, and compares the rings, the
word and Clawd where he stands. Every pixel of them has to be the same: a tap
goes from one to the other, and nothing may jump. The rest of the lettering and
the battery go their way there: they are compared with the first picture of it
(change.py), which also says whether the stand-in for this screen that the other
tools have (meters.cpp) is still right. With a folder it also saves both and
where they differ."""
import ctypes
import sys
from pathlib import Path

from PIL import Image, ImageChops

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "simgrid")]
import engine
from profiles import select
from change import Change, span
from world import World, compile_, from_panel

BOARDS = {"round": "466x466-round", "lcd21": "480x480-round"}
ORANGE = (222, 117, 82)                # of his body and the word, as the panel has it
COLOURS = (0x1F1F1E, 0x788C5D, 0xD97757, 0xC0392B, 0x9775C7, 0xFAF9F5)          # what voxel.cpp hands over, in the theme it starts with


class Now(ctypes.Structure):
    """VgNow (world.h)"""
    _fields_ = [("hour", ctypes.c_float), ("epoch", ctypes.c_uint32), ("used", ctypes.c_int16 * 2), ("fable", ctypes.c_int16),
                ("pace", ctypes.c_float * 2), ("level", ctypes.c_uint8 * 2), ("none", ctypes.c_uint8), ("stale", ctypes.c_uint8),
                ("clock", ctypes.c_char * 10), ("word", ctypes.c_char * 40), ("name", ctypes.c_uint8), ("plain", ctypes.c_uint8)]


# What the app sends, and what voxel.cpp tell() makes of it. sr and wr in minutes.
CASES = [
    dict(s=42, sr=125, w=57, wr=5220, wf=22, pm=1),
    dict(s=0, sr=-1, w=57, wr=5220, wf=0, pm=1),
    dict(s=100, sr=48, w=71, wr=3120, wf=30, pm=1),
    dict(s=100, sr=299, w=100, wr=10079, wf=100, pm=1),
    dict(s=1, sr=299, w=2, wr=10000, wf=3, pm=1),
    dict(s=50, sr=150, w=50, wr=5040, wf=50, pm=1),
    dict(s=83, sr=150, w=99, wr=60, wf=100, pm=0),
    dict(s=25, sr=225, w=75, wr=2520, wf=99, pm=1),
    dict(s=3, sr=2, w=12, wr=9000, wf=24, pm=1),
    dict(s=64, sr=100, w=36, wr=6000, wf=71, pm=0),
]


def level(used, elapsed, marker):
    if marker and elapsed >= 0:
        return 3 if used >= 100 else 2 if used > elapsed + 1 else 1
    return 3 if used >= 80 else 2 if used >= 50 else 1


def told(case, stale, clock, word):
    n = Now(hour=-1, fable=case["wf"], stale=stale, clock=clock.encode(), word=word.encode())
    for r, (used, left, span) in enumerate(((case["s"], case["sr"], 300), (case["w"], case["wr"], 10080))):
        elapsed = -1 if left < 0 else max(0, min(100, 100 * (1 - left / span)))
        n.used[r] = used
        n.pace[r] = elapsed if case["pm"] else -1
        n.level[r] = level(used, elapsed, case["pm"])
    return n


def raw_frame(sim):
    """as the panel gets it, whatever its brightness"""
    sim.send("frame")
    w, h, _, _, n = (int(x) for x in sim.recv().split()[1:6])
    return Image.frombytes("RGB", (w, h), sim.io.read(n), "raw", "BGR;16")


def rings(w):
    """where the rings are, and nothing else"""
    m, dx = w // 2, (w - 466) // 2
    mask = Image.new("1", (w, w))
    mask.putdata([(186.5 + dx) ** 2 < (x + .5 - m) ** 2 + (y + .5 - m) ** 2 < (231 + dx) ** 2 for y in range(w) for x in range(w)])
    return mask


def only(im, colour):
    """what is purely that colour: letters without their soft edges, for the ground behind them is another"""
    flat, bare = Image.new("RGB", im.size, colour), Image.new("RGB", im.size)
    return Image.composite(bare, flat, different(im, flat))


def different(a, b, mask=None):
    d = ImageChops.difference(a, b).point(lambda v: 255 if v else 0).convert("L").point(lambda v: 255 if v else 0)
    if mask:
        d = ImageChops.multiply(d.convert("RGB"), mask.convert("RGB")).convert("L")
    return d


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else None
    if out:
        out.mkdir(parents=True, exist_ok=True)
    engine.build(select(",".join(BOARDS)), jobs=1)
    library = compile_("round_meters.so", "-shared", "-fPIC", flags=("-O2", "-ffp-contract=off"), sources=["round_meters.c"])
    bad = 0

    def compare(what, a, b, mask=None):
        nonlocal bad
        d = different(a, b, mask)
        n = d.histogram()[255]
        if n == 1:                     # by one step of RGB565 it is rounding: the two are compiled with other flags here
            at = d.getbbox()[:2]
            if max(abs(p - q) for p, q in zip(a.getpixel(at), b.getpixel(at))) <= 8:
                print("%-34s      1 pixel rounded the other way, %s" % (what, at))
                return
        print("%-34s %6d pixels differ%s" % (what, n, "" if not n else " in %s" % (d.getbbox(),)))
        bad += n > 0
        if out and n:
            o = Image.new("RGB", (a.width * 3, a.height))
            for i, im in enumerate((a, b, d.convert("RGB"))):
                o.paste(im, (i * a.width, 0))
            o.save(out / (what.replace(" ", "-") + ".png"))

    for board, glass in BOARDS.items():
        world = World(glass, library=library)
        world.lib.vg_colours((ctypes.c_uint32 * 6)(*COLOURS))
        size, over = world.w, (world.w - 466) // 2
        mask = rings(size)
        for i, case in enumerate(CASES):
            sims = engine.Engine(board)
            sim = sims.sims[0]
            sims.battery(60)
            sims.payload(tf=12, **case)
            for stale in (0, 1):
                name = "%s %d%s" % (glass, i, " stale" if stale else "")
                if stale:
                    sims.stale()
                    sims.step(95000)
                else:
                    sims.step(4000)    # the rings have come to rest, and he hasn't begun anything
                here = raw_frame(sim)
                clock = "%d:%02d AM" % (9 + (41 + sims.now // 60000) // 60, (41 + sims.now // 60000) % 60)
                if stale:              # the minutes left go on
                    aged = dict(case, **{k: max(0, case[k] - sims.now // 60000) if case[k] >= 0 else -1 for k in ("sr", "wr")})
                else:
                    aged = case
                now = told(aged, stale, clock, "Connected…")
                world.lib.vg_now(ctypes.byref(now))
                world.lib.vg_reset()
                there = world.picture(3000)
                compare(name + " rings", here, there, mask)
                if stale:
                    continue
                # The lettering inside of the rings, he and the floor under him.
                left = (aged["sr"], aged["wr"])
                resets = ["Resets in " + span(m) if m >= 0 else "Not started" for m in left]
                change = Change(glass, dict(clock=clock, used=(aged["s"], aged["w"]), left=left, fable=aged["wf"], resets=resets))
                change.lib.vg_change(change.meters, 0)
                change.lib.vg_change_turn(0)
                change.tap()
                change.frame(.01)
                m = size // 2
                round_ = Image.new("1", (size, size))
                round_.putdata([(x + .5 - m) ** 2 + (y + .5 - m) ** 2 < (183 + over) ** 2 and y < 366 + over for y in range(size) for x in range(size)])
                compare(name + " inside", here, change.image(), round_)
                change.lib.vg_change_end()
                # The word, at whatever step the star is.
                rows = (120 + over, 366 + over, 346 + over, 391 + over)
                mine = only(here.crop(rows), ORANGE)
                assert mine.getbbox(), "no word there"
                compare(name + " word", mine, min((only(world.picture(3000 + t).crop(rows), ORANGE) for t in range(0, 1560, 65)),
                                                  key=lambda p: different(mine, p).histogram()[255]))
                him = (ctypes.c_uint16 * (size * size))()
                library_ = world.lib
                library_.round_him(him, size, size, size // 2, 349 + over, 5)
                him = from_panel(bytes(him), size, size)
                box = him.getbbox()
                compare(name + " him", here.crop(box), him.crop(box), him.crop(box).convert("L").point(lambda v: 255 if v else 0))      # the floor is behind him
            for s in sims.sims:
                s.close()
    # After an alert has come and gone nothing of the word on its way may be left
    # beside it. A simulator hardly ever stops near enough to rest to show it.
    beyond = ctypes.c_int()
    World("round", library=library).lib.round_beside(300, 40, ctypes.byref(beyond))
    print("%-34s %6d pixels beyond what is painted again" % ("The word after an alert", beyond.value))
    bad += beyond.value > 0
    print("The same." if not bad else "%d comparisons differ." % bad)
    return bad > 0


if __name__ == "__main__":
    sys.exit(main())
