"""How his laps differ. No two are the same: chance picks where he stops and for how long (world_rhythm.c).

  python3 tools/voxel/laps.py plan                     ten laps as lines: what he does, and how many seconds
  python3 tools/voxel/laps.py strips out.png           the same as pictures: every lap a strip, four seconds from one picture to the next
  python3 tools/voxel/laps.py film out.mp4 --hour 1 --hours 1 --fast 60      an hour of his, so many times faster

--glass, --town 1000, --seed 3, --level 0|1|2, --hour 13 as preview.py has them; --laps 10; --stays: the clock stands still"""
import argparse
import ctypes

from PIL import Image, ImageDraw

from preview import film, in_case
from world import Now, World, from_panel

STEP = 100                             # ms
COLOURS = {"WALK": (70, 92, 80), "PAUSE": (250, 250, 250), "SIT": (150, 170, 255), "CAMP": (240, 140, 60), "TUNE": (240, 210, 80), "REST": (110, 140, 230), "PUDDLE": (80, 180, 230),
           "CHASE": (230, 150, 210), "CRAB": (220, 90, 80), "PEER": (150, 110, 80), "GREET": (120, 230, 120), "ROAM": (100, 120, 110)}
ROOM = (200, 80, 160)


class Life(World):
    def __init__(self, a):
        super().__init__(a.glass)
        lib = self.lib
        lib.world_run.argtypes = [ctypes.c_float]
        lib.world_cam.restype = lib.world_now.restype = ctypes.c_float
        self.a, self.t = a, 0
        self["vg_seed"], self["vg_town"], self["vg_level"], self["vg_gap"] = a.seed, a.town, a.level, a.gap
        self.tell()
        lib.vg_reset()

    def tell(self):
        h = (self.a.hour + (0 if self.a.stays else self.t / 3600e3)) % 24
        self.now = Now(hour=h, used=(42, 60), fable=31, pace=(55, 48), level=(1, 2), clock=b"%d:%02d" % (h, h % 1 * 60), epoch=int(self["vg_epoch"] + h * 3600))
        self.lib.vg_now(ctypes.byref(self.now))

    def on(self, ms):
        while ms > 0:
            if self.t % 1000 == 0:
                self.tell()
            self.lib.world_run(float(STEP))
            self.t += STEP
            ms -= STEP

    def lap(self):
        out = ctypes.create_string_buffer(200)
        self.lib.rhythm_say(out, 200)
        return int(out.value.split()[1]), out.value.decode()

    def inside(self):
        out = ctypes.create_string_buffer(100)
        self.lib.vg_where(out, 100)
        return not out.value.split()[-1].startswith(b"1+") and not out.value.split()[-1].startswith(b"1-")

    def picture_now(self):
        """as it is, without the clocks going on"""
        self.lib.vg_step(ctypes.c_float(0.01))
        for _ in range(400):           # the bars are painted a few pieces a picture, and this may be the first one for a while
            if not self.lib.bars_due():
                break
            self.lib.vg_step(ctypes.c_float(0.01))
        self.lib.vg_blocks_share()
        self.lib.vg_prep()
        self.lib.vg_shapes(0)
        self.lib.vg_shapes(1)
        self.lib.vg_rows(0, self.h, self.pixels, 0, self.w)
        return from_panel(bytes(self.pixels), self.w, self.h)


def laps(w, many, seen=lambda w: None):
    """[(lap, what was said of it, [[act, ms, in a room]])], each from where he makes up his mind; the first one is left out"""
    found, n, was = [], w.lap()[0], w.lap()
    while True:
        w.on(STEP)
        now = w.lap()
        if now[0] != n and len(found) == many + 1:
            return found[1:]
        if now[0] != n or not found:
            n = now[0]
            found.append((n, now[1], []))
        acts = found[-1][2]
        act, inside = w.act(), w.inside()
        if not acts or acts[-1][0] != act or acts[-1][2] != inside:
            acts.append([act, 0, inside])
        acts[-1][1] += STEP
        if len(found) > 1:
            seen(w, len(found) - 2, sum(a[1] for a in acts))


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--glass", default="square")
    p.add_argument("--town", type=int, default=1000)
    p.add_argument("--seed", type=int, default=1)
    p.add_argument("--level", type=int, default=0)
    p.add_argument("--gap", type=float, default=240000)
    p.add_argument("--hour", type=float, default=13)
    p.add_argument("--hours", type=float, default=1)
    p.add_argument("--fast", type=float, default=60)
    p.add_argument("--laps", type=int, default=10)
    p.add_argument("--stays", action="store_true")
    p.add_argument("what", choices=("plan", "strips", "film"))
    p.add_argument("out", nargs="?")
    a = p.parse_args()
    w = Life(a)
    if a.what == "film":
        def pictures():
            for _ in range(int(a.hours * 3600 * 30 / a.fast)):
                w.on(1000 * a.fast / 30)
                yield in_case(w.glass, w.picture_now())
        film(pictures(), a.out)
        return
    each, wide, high = 4000, 48, 60
    shots = {}

    def look(w, lap, ms):
        if a.what == "strips" and (ms - STEP) % each == 0:
            im = w.picture_now()
            shots[lap, ms // each] = im.crop((w.w // 2 - 120, int(w.h * .26), w.w // 2 + 120, int(w.h * .26) + 240 * high // wide)).resize((wide, high), Image.LANCZOS)

    found = laps(w, a.laps, look)
    for n, said, acts in found:
        print("%3d  %5.0f s  " % (n, sum(x[1] for x in acts) / 1000) + " ".join("%s%s %.0f" % ("in:" if x[2] else "", x[0], x[1] / 1000) for x in acts if x[0] not in ("WALK", "ROAM")))
        print("      ", said)
    if a.what == "strips":
        left, row = 60, high + 26
        columns = max(k[1] for k in shots) + 1
        o = Image.new("RGB", (left + columns * wide + 8, len(found) * row + 40), (24, 26, 28))
        d = ImageDraw.Draw(o)
        for lap, (n, _, acts) in enumerate(found):
            y = lap * row + 6
            d.text((8, y + high // 2), "lap %d" % n, fill=(220, 220, 215), anchor="lm")
            for (k, at), im in shots.items():
                if k == lap:
                    o.paste(im, (left + at * wide, y))
            t = 0
            for act, ms, inside in acts:
                x0, x1 = (left + v * wide / each for v in (t, t + ms))
                d.rectangle((x0, y + high, x1 - 1, y + high + 5), fill=ROOM if inside else COLOURS.get(act, (180, 180, 60)))
                if act not in ("WALK", "ROAM"):
                    d.text((x0, y + high + 13), "looks" if act == "PAUSE" else act.lower(), fill=ROOM if inside else COLOURS.get(act, (180, 180, 60)), anchor="lm")
                t += ms
        x = left
        for name, c in [*COLOURS.items(), ("his room", ROOM)]:
            if name != "ROAM":
                d.rectangle((x, o.height - 22, x + 14, o.height - 12), fill=c)
                d.text((x + 20, o.height - 17), name.lower(), fill=(220, 220, 215), anchor="lm")
                x += 110
        o.save(a.out)


if __name__ == "__main__":
    main()
