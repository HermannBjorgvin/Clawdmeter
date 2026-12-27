"""Does the picture wander so that nobody sees it (world_wander.c)?

  python3 tools/voxel/wander.py [glass...]

A day, minute by minute: it goes on by one pixel at most, and the panel, which is
sent only what is new, shows what the background and the world have, down to the last
pixel. The bars touch both edges and lose no more to round corners than where they
belong. A change to the meters begins with it going back, a pixel at a time."""
import ctypes as C
import sys

from change import Change

ROWS = 16
THROUGH = 26                            # so many pictures until the background is where the window is


def offset(w):
    return w.lib.probe_wandered(0), w.lib.probe_wandered(1)


class Panel:
    """what voxel_panel.cpp does, with a panel that remembers"""

    def __init__(self, w):
        self.w, self.lib = w, w.lib
        self.shows = bytearray(w.w * w.h * 2)
        self.window = None

    def put(self, x, y, wide, high, pixels, stride, at=0):
        n = self.w.w
        for j in range(high):
            a, b = ((y + j) * n + x) * 2, (at + j * stride) * 2
            self.shows[a:a + wide * 2] = pixels[b:b + wide * 2]

    def picture(self, ms):
        lib, w = self.lib, self.w
        box = [C.c_int() for _ in range(4)]
        refs = [C.byref(v) for v in box]
        lib.vg_step(C.c_float(ms))
        lib.vg_window(*refs)
        now = tuple(v.value for v in box)
        if now != self.window:
            self.window = now
            lib.vg_strips(now[1], ROWS)
        lib.vg_blocks_share()
        lib.vg_prep()
        lib.vg_shapes(0), lib.vg_shapes(1)
        lib.vg_sending(0)
        ground = bytes(w.background)
        while lib.vg_dirty(*refs):
            x, y, wide, high = (v.value for v in box)
            assert not (x | y | wide | high) & 1, "a piece at an odd pixel"
            self.put(x, y, wide, high, ground, w.w, y * w.w + x)
        x, y, wide, high = self.window
        strip = (C.c_uint16 * (wide * ROWS))()
        for i, y0 in enumerate(range(y, y + high, ROWS)):
            n = min(ROWS, y + high - y0)
            lib.vg_rows(y0, y0 + n, strip, x, wide)
            if lib.vg_strip_due(i, strip, wide * n):
                self.put(x, y0, wide, n, bytes(strip), wide)
        lib.vg_rows(0, w.h, w.pixels, 0, w.w)
        return bytes(w.pixels)


def inside(glass, x, y):
    if glass.round:
        r = glass.w / 2
        return (x + .5 - r) ** 2 + (y + .5 - r) ** 2 <= r * r
    r = glass.corner
    dx, dy = max(r - x - .5, x + .5 - glass.w + r, 0), max(r - y - .5, y + .5 - glass.h + r, 0)
    return dx * dx + dy * dy <= r * r


def lost(w, picture, dy):
    """of the bars at the edges, or of the outer ring, beyond the glass"""
    n, gone, side = w.w, 0, w.w // 6 if w.glass.round else w.w // 4       # on a round glass the sky goes over the edge, between the ends of the rings
    rows = range(w.h) if w.glass.round else [y for y in range(w.h * 2 // 3, w.h) if picture[(y * n + 1) * 2:(y * n + 2) * 2] != b"\0\0"]
    for y in rows:
        for x in list(range(0, side)) + list(range(n - side, n)):
            if picture[(y * n + x) * 2:(y * n + x + 1) * 2] != b"\0\0" and not inside(w.glass, x, y):
                gone += 1
    return gone


def main():
    bad = 0

    def say(text):
        nonlocal bad
        bad += 1
        print("%s: %s" % (name, text))
    for name in sys.argv[1:] or ("square", "466x466-round"):
        w = Change(name, data=dict(hour=0, clock="0:00", used=(60, 97), fable=80))
        w["vg_seed"], w["vg_level"], w["vg_town"] = 3, 1, 2300
        w.lib.vg_snow(0.0, 0.0)
        epoch = w["vg_epoch"]

        def minute(m):
            w.now.hour, w.now.epoch, w.now.clock = m / 60 % 24, epoch + m * 60, b"%d:%02d" % (m // 60 % 24, m % 60)
            w.lib.vg_now(C.byref(w.now))
        minute(0)
        w.lib.vg_reset()
        panel, was, been, at_home = Panel(w), (0, 0), {}, None
        for m in range(0, 1440):
            minute(m)
            checked = m % 5 == 0
            for i in range(THROUGH if checked else 1):          # in between the next minute comes before it is through
                picture = panel.picture(33)
                if (checked or m % 7 == 0) and picture != bytes(panel.shows):
                    old = [k // 2 for k in range(0, len(picture), 2) if picture[k:k + 2] != panel.shows[k:k + 2]]
                    say("%d pixels are still the old ones in picture %d after %d minutes, the first at %d, %d" % (len(old), i, m, old[0] % w.w, old[0] // w.w))
                    panel.shows[:] = picture
            now = offset(w)
            if abs(now[0] - was[0]) + abs(now[1] - was[1]) > 1:
                say("from %s to %s at once" % (was, now))
            moved, was = now != was, now
            been[now] = been.get(now, 0) + 1
            if checked and (moved or m % 60 == 0):
                moved_there = bytes(w.background)
                C.memset(w.background, 0, len(moved_there))
                w.lib.words_init(), w.lib.bars_again()
                panel.picture(0)
                if bytes(w.background) != moved_there:
                    say("after %d minutes the background isn't what it would be painted there" % m)
            if m == 0:
                at_home = lost(w, picture, 0)
            elif m % 45 == 0:
                gone = lost(w, picture, now[1])
                if gone > at_home:
                    say("%d pixels of the bars are beyond the glass at %s, %d where they belong" % (gone, now, at_home))
        if len(been) < 12:
            say("it has only been in %d places" % len(been))
        w.in_world = True
        w.tap()
        for _ in range(20):
            w.frame(33)
            now = offset(w)
            if abs(now[0] - was[0]) + abs(now[1] - was[1]) > 1:
                say("back from %s to %s at once" % (was, now))
            was = now
        if was != (0, 0):
            say("on the way to the meters it isn't back yet")
        print("%s wanders: %d places in a day, never more than %d minutes of it in one" % (name, len(been), max(been.values())))
    print("wander: %d problems" % bad)
    return bad > 0


if __name__ == "__main__":
    sys.exit(main())
