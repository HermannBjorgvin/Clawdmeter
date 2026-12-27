"""How long will a board take for it? Without a board.

  python3 tools/voxel/cost.py                       every act and once around home, on the round and the square glass
  python3 tools/voxel/cost.py square --hour 22      one glass (panels.py), at night
  python3 tools/voxel/cost.py --against HEAD        beside what it was at that commit
  python3 tools/voxel/cost.py --weather 2           while it snows
  python3 tools/voxel/cost.py --change              the change between the meters and the world, picture by picture

Counts the instructions of every step on this laptop (cost.c, Linux) and turns
them into milliseconds of an ESP32-S3 at 240 MHz and the wire of the panel. The
factors come from the AMOLED 2.16 and its 40 MHz QSPI. In the eight scenes they were checked with
the painting is within 1 ms of what the board says (`voxel` over serial), on the
dance floor 1.4 ms too long. What makes the chip itself slow, such as a
table that moves to PSRAM, does not show here. Before something ships, a board has
the last word."""
import argparse
import subprocess
from collections import defaultdict

from panels import GLASSES, chosen
from same_pixels import checkout, lines_of
from world import SRC, compile_

# ms for a thousand instructions
BLOCKS, SHAPES, PAINT = 0.0041, 0.0108, 0.0064
STRIP = 0.1                            # and for every strip
OUTSIDE = 2.4                          # touch, power, sensors, the rest of the loop
# A pixel, 16 bits, and the window before every strip. Four lines at 40 MHz is
# measured; the others are counted in clock cycles, with ESP-IDF's 5 to 10 us
# between two queued transfers, and no board has confirmed them.
WIRES = {"qspi": (1 / 10000, 0.016), "spi80": (1 / 5000, 0.03), "spi40": (1 / 2500, 0.03), "i80": (1 / 10000, 0.02)}
BUS = {"waveshare_lcd_154": "spi80", "waveshare_lcd_35_c": "spi80", "lilygo_t_display_s3": "i80",
       **dict.fromkeys(("waveshare_lcd_147", "waveshare_lcd_183", "waveshare_lcd_2", "xingzhi_cube_183", "spotpear_s3_154", "m5sticks3"), "spi40")}
WIRE, WINDOW = WIRES["qspi"]
rgb = 0                                # 1: such a panel, 2: at worst
CHECKSUM = 0.0000136                   # a pixel, to see whether the panel has the strip already
# An RGB panel has no wire: one core copies the strips into the frame buffer, and
# the panel reads that out of the same PSRAM (psram.py, whose model all of this is).
RGB_COPY = 0.000056                    # a pixel: its line is fetched and written back, and its bytes are swapped
RGB_TAKES = 0.065                      # of a core, the interrupt that copies ten lines ahead of the glass
RGB_BLOCKS = 0.23                      # of the time the preload for it is on the bus. At worst nobody else gets at it then
RGB_MORE = 1.0                         # ms a picture: our own lines that were pushed out of the cache, and waiting for the bus
RGB_SPARE = 0.000045, 0.000040         # a pixel that can't go yet: into the second picture, and out of it again, lines of 64 bytes three times over the bus
RGB_ROUND = 23.4                       # ms the panel's reading takes
RGB_ROWS = 12                          # of a strip 480 wide: two of them, and what is left on such a board (wires.py, has)
RGB = ("waveshare_lcd_21", "waveshare_lcd_28c", "waveshare_lcd_4", "esp32_s3_4848s040", "sensecap_indicator_d1l")


def wire_to(glass, wanted=None):
    """from now on for this glass: the wire asked for, else the slowest among its boards"""
    global WIRE, WINDOW, rgb
    rgb = int(wanted == "rgb" or not wanted and all(b.split()[0] in RGB for b in glass.boards))
    if rgb:
        WIRE, WINDOW = RGB_COPY * 2, 0  # what is around the world is copied twice (--change)
        return "rgb"
    name = wanted or max((BUS.get(b.split()[0], "qspi") for b in glass.boards), key=lambda n: WIRES[n])
    WIRE, WINDOW = WIRES[name]
    return name


def painted(strips, pixels, sums):
    """as voxel_panel.cpp does it: two strips at a time, one on each core, while the two before are on their way.
    What the panel has already is only painted (cost.c: below 0)"""
    now = bus = 0.0
    free, pair = [0.0, 0.0], 0
    for i in range(0, len(strips), 2):
        now = max(now, free[pair])
        two = strips[i:i + 2]
        times = [now + abs(s) * PAINT + STRIP + sums * pixels * CHECKSUM for s in two]
        for t, s in zip(times, two):
            if s > 0:
                bus = max(bus, t) + pixels * WIRE + WINDOW
        now = max(times)
        if max(two) > 0:
            free[pair] = bus
            pair ^= 1
    return now


class Rgb:
    """the same without a wire, as class Rgb in voxel_wire.cpp: behind the panel's reading, and what it hasn't passed yet through a second picture"""
    def __init__(self, high):
        self.high, self.now, self.painting = high, 0.0, None

    def earliest(self, y):
        return RGB_ROUND * y / self.high - .5

    def passed(self, y):
        return self.base + RGB_ROUND - RGB_ROUND * .9 * (self.high - 9 - y) / self.high + .5

    def room(self, base, y0, y1, copy, top, rows, painted, waiting):
        t = self.now - base + (y1 - y0) * copy - RGB_ROUND
        least = self.earliest(y0) - t
        first = self.high if painted else max(y0, top)
        end = max(first, top + rows)
        t += (first - y0) * copy
        least = min(least, self.earliest(max(first, 1) - 1) - t)
        if end > first:
            t += self.painting * 1.1 * (end - first) / rows + 2.5
        least = min(least, self.earliest(max(end, 1) - 1) - t)
        return min(least, self.earliest(self.high - 1) - t - (self.high - end) * copy) if waiting and end < self.high else least

    def set_out(self, *about):
        last = self.now // RGB_ROUND * RGB_ROUND
        best = None
        for self.base in (last - RGB_ROUND, last, last + RGB_ROUND):
            room = self.room(self.base, *about)
            if room >= 0:
                return True
            best = max(best or (room, self.base), (room, self.base))
        self.base = best[1]
        return False

    def paint(self, strips, pixels, top, high, sums, slower):
        """ms for all of it, and of that waiting"""
        began, waited = self.now, 0.0
        rows, copy = len(strips) * high, pixels / high * RGB_COPY * slower
        self.base, whole, waiting = None, self.painting is None, []
        for i in range(0, len(strips), 2):
            two = strips[i:i + 2]
            self.now += max(abs(s) * PAINT + STRIP + sums * pixels * CHECKSUM for s in two) * slower
            for n, s in enumerate(two, i):
                if s <= 0:
                    continue
                y0, y1 = top + n * high, top + (n + 1) * high
                if not whole and self.base is None:
                    whole = not self.set_out(y0, y1, copy, top, rows, False, False)
                while not whole and waiting and self.now >= self.passed(waiting[0]):
                    waiting.pop(0)
                    self.now += high * (copy + pixels / high * RGB_SPARE[1] * slower)
                if whole or waiting or self.now < self.passed(y1):
                    waiting.append(y1)
                    self.now += pixels * RGB_SPARE[0] * slower
                else:
                    self.now += high * copy
        if waiting:
            if whole:
                self.set_out(waiting[0] - high, waiting[0], copy, top, rows, True, True)
            for y in waiting:
                waited += max(0, self.passed(y) - self.now)
                self.now = max(self.now, self.passed(y)) + high * (copy + pixels / high * RGB_SPARE[1] * slower)
        took = self.now - began - waited
        self.painting = took if self.painting is None or took > self.painting else self.painting + (took - self.painting) / 16
        return self.now - began


reading = Rgb(480)


def picture(numbers):
    _, blocks, prep, far, near, pixels, top, high, *strips = numbers
    sums = min(strips) < 0             # an older renderer sends them all and doesn't look
    first = blocks * BLOCKS, (prep + max(far, near)) * SHAPES
    if not rgb:
        return *first, painted(strips, pixels, sums)
    slower = 1 / (1 - RGB_TAKES - (rgb == 2) * RGB_BLOCKS)
    first = [n * slower for n in first]
    reading.now += OUTSIDE + sum(first) + RGB_MORE * slower
    return *first, reading.paint(strips, pixels, int(top), int(high), sums, slower) + RGB_MORE * slower


def measured(program, glass, hour, weather, only=()):
    """scene: the three steps of every picture"""
    found = defaultdict(list)
    for what in [w for o in only or ("acts", "home", "busy", "doors", "voyage", "track", "court", "pitch") for w in (("house", "room", "club") if o == "doors" else (o,))]:
        out = subprocess.check_output([program, str(glass.w), str(glass.h), str(glass.corner), str(RGB_ROWS if rgb else 10), str(hour), what, str(weather)], text=True)
        for line in out.splitlines():
            act, kind, *numbers = line.split()
            if what in ("house", "room", "club", "voyage", "track", "court", "pitch"):
                act = act.replace("-", " ")
            if what == "busy":
                act = "straight on" if kind == "straight" else "flat out"
            found["home, " + act if what == "home" else act].append(picture([float(n) for n in numbers]))
    return found


def change(program, glass):
    """the way there, the first time and later, and the way back: what comes before the first picture, that one, and those after it"""
    out = subprocess.check_output([program, str(glass.w), str(glass.h), str(glass.corner), str(RGB_ROWS if rgb else 10), "0", "change"], text=True)
    found = defaultdict(list)
    for line in out.splitlines():
        name, *numbers = line.split()
        numbers = [float(n) for n in numbers]
        if name.endswith("_pieces"):
            found[name[:-7]][-1] += numbers[0] * WINDOW * 2 + numbers[1] * WIRE
        elif len(numbers) == 1:
            found[name].append(numbers[0] * PAINT)
        else:
            found[name].append(numbers[0] * PAINT + sum(picture(numbers)) + OUTSIDE)
    for way in ("first", "in", "back"):
        first, *rest = found[way]
        print("%-14s %-5s  before it %5.1f   first picture %5.1f   then %3d: mean %5.1f, slowest %5.1f (number %d)" % (
            glass.name, way, found[way + "_begins"][0], first, len(rest), sum(rest) / len(rest), max(rest), rest.index(max(rest)) + 2))


def say(pictures):
    n = len(pictures)
    total = sorted(sum(p) + OUTSIDE for p in pictures)
    return sum(total) / n, total[int(n * .95)], [sum(p[i] for p in pictures) / n for i in range(3)]


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("glass", nargs="*")
    p.add_argument("--hour", type=float, default=14)
    p.add_argument("--against", metavar="COMMIT")
    p.add_argument("--weather", type=int, default=0)
    p.add_argument("--change", action="store_true")
    p.add_argument("--wire", choices=[*WIRES, "rgb"], help="this one instead of the slowest among the boards with such a glass")
    p.add_argument("--only", choices=["acts", "home", "busy", "doors", "voyage", "track", "court", "pitch"], action="append", help="nothing but these")
    p.add_argument("--worst", action="store_true", help="of an RGB panel: its preload shuts everybody else out of the PSRAM")
    a = p.parse_args()
    sources = ["cost.c", "meters.cpp", SRC / "layout.cpp"] + [SRC / ("font_%s.c" % f) for f in ("styrene_32", "styrene_48")]
    now = compile_("cost", "-w", sources=sources)
    theirs = checkout(a.against) if a.against else None
    before = compile_("cost-before", "-w", voxel=theirs, sources=sources + lines_of(theirs)) if a.against else None
    if a.change:
        for glass in chosen(a.glass) if a.glass else (GLASSES["round"], GLASSES["square"]):
            wire_to(glass, a.wire)
            for program in [now] + ([before] if before else []):
                change(program, glass)
        return
    for glass in chosen(a.glass) if a.glass else (GLASSES["round"], GLASSES["square"]):
        wire = wire_to(glass, a.wire)
        global rgb
        rgb *= 1 + a.worst
        found = measured(now, glass, a.hour, a.weather, a.only)
        new = {k: say(v) for k, v in found.items()}
        old = {k: say(v) for k, v in measured(before, glass, a.hour, a.weather, a.only).items()} if before else {}
        print("\n%s over %s, %g o'clock: ms a picture\n%-16s %6s %6s %6s   %6s %6s %6s%s" % (glass.name, wire, a.hour, "", "mean", "slow", "a s", "blocks", "shapes", "paint", "   before" if old else ""))
        for name, (mean, slow, steps) in sorted(new.items(), key=lambda x: -x[1][1]):
            was = "   %6.1f %6.1f  %+.1f" % (*old[name][:2], mean - old[name][0]) if name in old else ""
            print("%-16s %6.1f %6.1f %6.0f   %6.1f %6.1f %6.1f%s" % (name, mean, slow, 1000 / mean, *steps, was))
        if rgb:
            mean = say([p for v in found.values() for p in v])[0]
            print("%-16s %6.1f %6s %6.0f" % ("all he does", mean, "", 1000 / mean))
    print("\nslow: one picture in twenty takes longer. a s: pictures a second.")


if __name__ == "__main__":
    main()
