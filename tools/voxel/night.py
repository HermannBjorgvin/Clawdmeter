"""Goodnight (world_night.c): he goes to bed, is woken by work, by a call, by a tap and by the morning.

  python3 tools/voxel/night.py check [--glass square]
  python3 tools/voxel/night.py film goodnight.mp4 --glass round
  python3 tools/voxel/night.py sheet out.png --scene call

check goes through all of it at many moments: he may never turn round on the doorstep,
must be back in bed when nobody works, and out for a whole quarter of an hour when somebody has."""
import argparse
import ctypes as C
import sys

from change import Change
from preview import film, in_case, sheet

NONE, LOOKS, GOES_IN, INSIDE, COMES_OUT, MORNING = range(6)
STEP = 1000 / 30
GAMES = ("RACE", "BALL", "KICK")


class Night(Change):
    def __init__(self, glass, hour=23.8, town=1400, start=64.0, snow=0):
        super().__init__(glass)
        self["vg_seed"], self["vg_town"], self["vg_level"], self["vg_start"], self["vg_idle"] = 3, town, 0, start, 1e6
        self.lib.vg_snow(float(snow), float(snow) * .6)
        self.clock(hour)
        self.lib.vg_reset()
        self.in_world = True
        self.lib.player_deep.restype = self.lib.world_now.restype = C.c_float
        self.lib.player_deep.argtypes = [C.c_float]
        self.ms, self.seen = 0.0, []

    def clock(self, hour):
        self.hour = hour
        self.tell(dict(hour=hour, clock="%d:%02d" % (hour, hour % 1 * 60 + .001)))

    def stage(self):
        return C.c_int.in_dll(self.lib, "night").value

    def deep(self):
        return self.lib.player_deep(self.lib.world_now())

    def on(self, ms, each=None):
        for _ in range(int(ms / STEP + .5)):
            self.frame(STEP)
            self.settle()
            self.ms += STEP
            if each:
                each(self)

    def until(self, there, most=30000, each=None):
        begun = self.ms
        while not there():
            if self.ms - begun > most:
                raise AssertionError("still in stage %d, %s, %.0f deep" % (self.stage(), self.act(), self.deep()))
            self.on(STEP, each)
        return self.ms - begun

    def to_bed(self, each=None):
        self.until(lambda: self.stage() == INSIDE, 60000, each)

    def until_bed(self, each):
        self.until(lambda: self.stage() == INSIDE, 260000, each)

    def work(self, on):
        self["vg_level"] = on
        self["vg_idle"] = 0 if on else 1000.0


def scene(w, name, each):
    if name == "all":
        w.to_bed(each)
        w.on(12000, each)
        for h in (0.5, 3, 5, 6.5, 6.9, 7.01):
            w.clock(h)
            w.on(1500, each)
        w.until(lambda: w.stage() == NONE, each=each)
        w.on(3000, each)
        return
    w.to_bed()
    w.on(12000)
    if name == "work":
        w.work(1)
        w.on(7000, each)
    elif name == "call":
        w.lib.vg_call(60000.0)
        w.on(7000, each)
        w.lib.vg_calm()
        w.on(12000, each)
    elif name == "tap":
        w.tap()
        w.on(4000, each)
        w.tap()
        w.on(16000, each)
    elif name == "taps":
        w.tap()
        w.on(700, each)
        w.tap()
        w.on(16000, each)


def check(glass):
    bad = []

    def tries(name, does):
        try:
            does()
        except AssertionError as e:
            bad.append("%s: %s" % (name, e))

    def straight(w, stage, sign):
        """as long as he is at it he only goes one way"""
        last = [w.deep()]

        def each(w):
            d = w.deep()
            if w.stage() == stage:
                assert (d - last[0]) * sign > -.6, "turns round %.0f deep" % d
            last[0] = d
        return each

    def stays_out(w):                  # he has only just got up
        assert w.act() != "ROAM" or w.deep() < 40, "in at his door again, though there is work"

    def called(at, work):
        w = Night(glass)
        w.until(lambda: w.stage() == GOES_IN, 60000)
        w.on(at)
        if work:
            w.work(1)
        else:
            w.lib.vg_call(3000.0)
        if w.stage() == GOES_IN:
            w.until(lambda: w.stage() != GOES_IN, each=straight(w, GOES_IN, 1))
            assert w.stage() == INSIDE, "never got in"
        w.until(lambda: w.stage() == COMES_OUT, 1500)
        took = w.until(lambda: w.stage() != COMES_OUT, each=straight(w, COMES_OUT, -1))
        if not work:
            assert took < 3500, "%.0f ms to the lane though he is called" % took
            w.until(lambda: w.act().startswith("CALL"), 1500)
            w.until(lambda: w.stage() == INSIDE, 40000)
            return
        w.on(60000, stays_out)
        w.work(0)
        for idle in (3e5, 8.9e5):
            w["vg_idle"] = idle
            w.on(20000)
            assert w.stage() == NONE, "in again after %.0f minutes" % (idle / 6e4)
        w["vg_idle"] = 9.1e5
        w.until(lambda: w.stage() == INSIDE, 240000)

    def leaves(stage, at):               # work ends, or he isn't needed any more, while he is on his way out
        w = Night(glass)
        w.to_bed()
        w.on(3000)
        w.lib.vg_call(9000.0)
        w.until(lambda: w.stage() == stage, 2000)
        w.on(at)
        w.lib.vg_calm()
        w.until(lambda: w.stage() != stage, each=straight(w, stage, -1))
        w.until(lambda: w.stage() == INSIDE, 40000)

    def tapped(stage, at, back):
        w = Night(glass)
        w.until(lambda: w.stage() == (INSIDE if stage == COMES_OUT else stage), 60000)
        if stage == COMES_OUT:
            w.on(1000)
            w.work(1)
            w.until(lambda: w.stage() == COMES_OUT, 2000)
            w.work(0)
            w["vg_idle"] = 1e6
        w.on(at)
        w.tap()
        if back:
            w.on(back)
        else:
            w.until(lambda: w.lib.vg_changing() == 2, 9000)
            w.lib.vg_change_end()      # the meters have the panel
            w.in_world = False
        w.tap()
        w.until(lambda: w.in_world, 12000)
        w.until(lambda: w.stage() == INSIDE, 60000)

    def morning():
        w = Night(glass)
        w.to_bed()
        w.on(9000)
        w.lib.vg_cheer()
        w.on(3000)
        assert w.stage() == INSIDE, "up for a new session"
        w.clock(7.02)
        w.until(lambda: w.act() == "CHEER", 30000)       # the hour goes there, it doesn't leap
        w.on(60000)
        assert w.stage() == NONE, "in bed by day"

    for at in range(0, 5200, 400):
        tries("called %d ms after he set out for bed" % at, lambda: called(at, 0))
    for at in range(0, 6400, 1600):
        tries("work %d ms after he set out for bed" % at, lambda: called(at, 1))
    for at in range(0, 2400, 400):
        tries("not needed any more, %d ms on his way out" % at, lambda: leaves(COMES_OUT, at))
    for stage, ats in ((LOOKS, (300, 1500)), (GOES_IN, range(100, 5200, 600)), (INSIDE, (100, 2500, 11000)), (COMES_OUT, range(100, 4000, 600))):
        for at in ats:
            for back in (0, 250, 700):
                tries("tapped in stage %d after %d ms%s" % (stage, at, ", and back after %d" % back if back else ""), lambda: tapped(stage, at, back))
    def game(act):                     # one that he has begun he plays, and then he walks home to bed
        w = Night(glass, town=3400)
        w.work(1)
        w.play(act)
        w.until(lambda: w.act() == act, 200000)
        w.work(0)
        w["vg_idle"] = 1e6
        w.until(lambda: w.act() != act, 60000)
        w.until(lambda: w.stage() == INSIDE, 260000, no_game)

    def no_game(w):
        assert w.act() not in GAMES, "off to %s instead of to bed" % w.act()

    tries("the morning", morning)
    for act in GAMES:
        tries("late at %s" % act, lambda: game(act))
    for start in range(200, 1760, 520):                      # past every full stand
        tries("from %d home to bed" % start, lambda: Night(glass, town=3400, start=float(start)).until_bed(no_game))
    for b in bad:
        print("%s, %s" % (glass, b))
    print("goodnight, %s: %d problems" % (glass, len(bad)))
    return len(bad)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--glass", default="square")
    p.add_argument("--scene", default="all", choices=("all", "work", "call", "tap", "taps"))
    p.add_argument("--town", type=int, default=1400)
    p.add_argument("--snow", type=float, default=0)
    p.add_argument("--every", type=float, default=500)
    p.add_argument("what", choices=("check", "film", "sheet"))
    p.add_argument("out", nargs="?")
    a = p.parse_args()
    if a.what == "check":
        return check(a.glass) > 0
    w, pictures, labels = Night(a.glass, town=a.town, snow=a.snow), [], []
    every = STEP if a.what == "film" else a.every
    due = [None]

    def each(w):
        if due[0] is None or w.ms >= due[0]:
            due[0] = (w.ms if due[0] is None else due[0]) + every
            pictures.append(in_case(w.glass, w.image()))
            labels.append("%.1f s  %d %s %.0f" % (w.ms / 1000, w.stage(), w.act(), w.deep()))
    scene(w, a.scene, each)
    if a.what == "film":
        film(pictures, a.out, 30)
    else:
        sheet(pictures, labels, a.out, 10)


if __name__ == "__main__":
    sys.exit(main())
