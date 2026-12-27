"""What an hour of his looks like, counted: where he goes and how often, and how
long he is home. Draws nothing, so an hour takes a second.

  python3 tools/voxel/hours.py                     round and square, an hour at every level of how hard Claude works
  python3 tools/voxel/hours.py square --hours 10 --seed 7
  python3 tools/voxel/hours.py square --trips      and every trip, with the second it began

Exits with 1 if flat out one of his places never came."""
import argparse
import subprocess
import sys

from panels import GLASSES, chosen
from world import compile_


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("glass", nargs="*")
    p.add_argument("--hours", type=float, default=1)
    p.add_argument("--seed", type=int, default=1, help="another order of everything (vg_seed)")
    p.add_argument("--trips", action="store_true")
    a = p.parse_args()
    program, bad = compile_("hours", sources=["hours.c"]), 0
    for glass in chosen(a.glass) if a.glass else (GLASSES["round"], GLASSES["square"]):
        print("\n" + glass.name, flush=True)
        bad |= subprocess.run([program, *map(str, (glass.w, glass.h, glass.corner, a.hours, a.seed)), *(["trips"] if a.trips else [])]).returncode
    return bad


if __name__ == "__main__":
    sys.exit(main())
