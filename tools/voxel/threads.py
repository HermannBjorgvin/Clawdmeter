"""Do the two cores keep out of each other's way? For whoever moves work from one
to the other, or calls something of the renderer at another moment.

  python3 tools/voxel/threads.py               the round 466 and the square 480
  python3 tools/voxel/threads.py --glass 240x240

Runs threads.c under gcc's thread sanitizer: every act, and changes to the
meters and back, each picture divided as in voxel_panel.cpp. While the last
strips of one are painted, it calls what voxel.cpp may call between two pictures.
It names both places that reach for the same thing. First it proves
that it would: with a mistake the 1.75C crashed on. When voxel_panel.cpp divides
the work differently, or voxel.cpp calls more, threads.c has to follow. Some 8 minutes."""
import argparse
import re
import subprocess
import sys

from panels import GLASSES, chosen
from world import SRC, compile_

METERS = ["meters.cpp", SRC / "layout.cpp"] + [SRC / ("font_%s.c" % f) for f in ("styrene_32", "styrene_48")]


def run(program, g, *more):
    return subprocess.run([str(program), str(g.w), str(g.h), str(g.corner), *more], text=True, errors="replace", stdout=subprocess.PIPE, stderr=subprocess.PIPE)


def found(program, g):
    r = run(program, g)
    pictures = re.search(r"(\d+) pictures", r.stdout)
    if not pictures:
        sys.exit("it didn't get to the end:\n" + r.stderr[-2000:])
    pairs = set()
    for report in r.stderr.split("WARNING: ThreadSanitizer")[1:]:
        tops = re.findall(r"#0 (\S+) (\S+?:\d+)", report)[:2]
        pairs.add(" and ".join(sorted("%s (%s)" % (name, place.split("/")[-1]) for name, place in tops)))
    return int(pictures[1]), sorted(pairs)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--glass", action="append", help="a glass (panels.py), instead of these two")
    a = p.parse_args()
    program = compile_("threads", "-g", "-fsanitize=thread", "-pthread", sources=["threads.c", *METERS])
    glasses = chosen(a.glass) if a.glass else [GLASSES["466x466-round"], GLASSES["480x480-r72"]]
    if not re.search("vg_change_end|SEGV", run(program, glasses[0], "wrong").stderr):       # whoever comes second is named, or crashes
        sys.exit("it doesn't see the mistake it is shown")
    bad = 0
    for g in glasses:
        pictures, pairs = found(program, g)
        print("%-14s %d pictures, %s" % (g.name, pictures, "the cores met at:" if pairs else "fine"))
        for pair in pairs:
            print("    " + pair)
        bad += len(pairs)
    sys.exit(bool(bad))


if __name__ == "__main__":
    main()
