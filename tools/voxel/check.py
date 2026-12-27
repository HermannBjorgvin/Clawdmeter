"""Two things that go wrong over time, on one glass. For everything else, on
every glass, there is matrix.py.

  python3 tools/voxel/check.py [--glass round] [hull] [calls]

hull     the underside of his ship above the water
calls    how long it takes until he is at the glass, from anywhere in his day
Both if none is named."""
import argparse
import ctypes

from world import World

FRAME = 1000 / 48


def hull(glass):
    w = World(glass, probe=True)
    w["vg_level"] = 0
    w.lib.vg_reset()
    w.lib.vg_begin(900)
    w.play("SAIL")
    seen, high, worst, t = 0, 0, -99, 900.0
    while t < 30000:
        t += FRAME
        w.lib.vg_begin(t)
        w.lib.vg_blocks_share()
        w.lib.vg_prep()
        gap = w.lib.probe_hull() if w.lib.vg_seg() == 1 else -99       # not while it comes and goes
        seen += gap > -99
        high += gap > 0
        worst = max(worst, gap)
    print("hull: %d pictures with the ship, its underside to be seen in %d; at worst %.1f cells from the water" % (seen, high, worst))


def calls(glass):
    w = World(glass, probe=True)
    w.lib.probe_near.restype = ctypes.c_float
    results = {}
    for level in (0, 2):
        w["vg_level"] = level
        for start in range(1000, 90000, 3700):
            w.lib.vg_reset()
            t = 0
            while t < start:
                t += 20
                w.lib.vg_begin(t)
            name = w.act()
            if name.startswith("CALL"):
                continue
            w.lib.vg_call(3000)
            at_glass = None
            while at_glass is None and t < start + 40000:
                t += 20
                w.lib.vg_begin(t)
                if w.lib.probe_near() > 11.3:
                    at_glass = t - start
            results.setdefault(name, []).append(at_glass or 99999)
    for name in sorted(results):
        v = results[name]
        print("calls: %-9s %2d times  at the glass after %.1f s, at worst %.1f" % (name, len(v), sum(v) / len(v) / 1000, max(v) / 1000))


def main():
    checks = dict(hull=hull, calls=calls)
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--glass", default="round")
    p.add_argument("which", nargs="*")
    a = p.parse_args()
    for name in a.which or checks:
        checks[name](a.glass)


if __name__ == "__main__":
    main()
