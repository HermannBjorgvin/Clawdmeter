"""Every glass Clawdmeter runs on, in every state that matters: pictures to look
at, and checks for what is easy to miss by eye.

  python3 tools/voxel/matrix.py                       everything
  python3 tools/voxel/matrix.py 480x480-r72 206       only these glasses, boards or shapes (round, wide ...)
  python3 tools/voxel/matrix.py --quick               pictures and what they show, without the minutes of watching
  python3 tools/voxel/matrix.py --state needs-you     only pictures of these states; may be named more than once

In build/matrix/: <glass>/<state>.png at full size, glasses/<glass>.png all
states of one glass, states/<state>.png one state on every glass. Look at them
at full size: a sheet that is shown smaller hides problems.

The checks of matrix.c, on the pictures, in every act and through calls at the
worst moment: words outside the window, on each other or under a corner; bars
and rings under a corner; how much of Clawd is cut off, and of the words behind
him; holes in the ground; props that pop; jumps; full arrays, and how full the
store of the shapes gets; whoever flies or walks behind a letter, with an
alert at every moment of the scenes at home. frames.c, with
random input under the address and undefined-behaviour sanitizers: pieces of the
background outside the panel or at odd pixels, and pictures the panel never got
all of. crossing.c, on the way between the meters and the world and back, with
every kind of numbers: words on each other, on a bar or off the glass, a clock
that isn't the one of the meters, anything that pops, whether it ends as it began, and whether the first pictures have the
bars as the meters had them. taps.cpp, taps, numbers, alerts and cuts at
random on that way, under the sanitizers, and a glass turned on its side while the picture wanders. places.c, on trips to every place with
changes and taps in between: each place whole, never twice, and he where he
belongs. doors.c, whether anything of a room is seen beside its door. waits.c, how long a tap takes out of every act and into the busiest
world, with an alert, a cheer or a change of mind in between: 3 s at most, and
the camera is with him then. twin.c, whether a time is forgotten when the clocks
go back (on Linux only): the same world twice, once with its clocks far ahead and turned back
before each look, and nothing may differ. hours.c, an hour of his at every level of
how hard Claude works: flat out every place has its turn. snow.c, what can go wrong only where it snows:
flakes on or beside a letter, also while somebody is
needed; a land that looks different when his x starts again; sand instead of
snow in the evening; no prints after a lap; a setting that isn't followed;
all blocks worked out again in one picture; and no puddle under him, in some
age, where he jumps into it or slips on its ice. leaving.c, whether every place leaves as
the rule says (above stage_over() in world_internal.h), from each to each: the old one is down
before the sky turns, the sun and the moon stay where they are if it is the same
sky, nothing stands on in the next place, and the land falls from its far end when
he flies off.

And on the layout itself (world_layouts.c says why):
  the last row of the bars loses at most half a pixel to a corner that is 6 larger;
  the sun and the moon are whole and 2 pixels from every text at any hour, in 31
    steps of a day, and never appear, go or jump in sight in a day in fast motion;
  a line is in its own font, never ends in "...", and keeps its form from its
    shortest value to its widest, in both clocks and all three ways of telling;
  there is only sky behind it, once round his home, and no star, and some rows of
    air under it, whatever stands or flies there; and behind the clock on his
    trips and on the way back from them, on a round glass only behind the lines;
  one meter has one bar, in the first place, or one ring, the outer;
  what a large C6 draws at half the size has even numbers.
Exits with 1 if there is a problem. A note is no problem, but worth
knowing. panels.py says which panels there are."""
import argparse
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor

from PIL import Image

from panels import chosen, disagreements
from preview import in_case, sheet
from world import BUILD, SRC, compile_, from_panel

OUT = BUILD / "matrix"
STATES = ("day", "noon", "sunset", "night", "midnight", "busy-race", "busy-city", "needs-you-close", "needs-you", "no-data", "stale", "limit", "week-only",
          "longest", "concert", "ducks", "bug", "bug-lands", "snow", "snow-night", "snow-settles", "snow-concert", "snow-ducks")


def one_glass(glass, a, look, fuzz, crossing, taps, places, waits, twin, hours, snow, leaving, rhythm, limbs, doors):
    folder = OUT / glass.name
    folder.mkdir(parents=True, exist_ok=True)
    for old in folder.iterdir():
        old.unlink()
    size = [str(v) for v in (glass.w, glass.h, glass.corner)]
    r = subprocess.run([look, *size, folder, "pictures" if a.quick else "all"] + ["half"] * glass.half, text=True, stdout=subprocess.PIPE)
    said = [line.split("\t") for line in r.stdout.splitlines()]
    if r.returncode:
        said.append(["problem", "crash", "", "matrix.c ended with %d" % r.returncode])
    if glass.even and (glass.w | glass.h) & 1:
        said.append(["problem", "odd pixels", "", "a panel that takes only even windows has an odd side: turned, they would be odd"])
    r = subprocess.run([crossing, *size], text=True, stdout=subprocess.PIPE)
    said += [line.split("\t") for line in r.stdout.splitlines()]
    if r.returncode:
        said.append(["problem", "crash", "", "crossing.c ended with %d" % r.returncode])
    r = subprocess.run([doors, *size], text=True, stdout=subprocess.PIPE)
    said += [line.split("\t") for line in r.stdout.splitlines()]
    if r.returncode:
        said.append(["problem", "crash", "", "doors.c ended with %d" % r.returncode])
    if not a.quick:
        r = subprocess.run([snow, *size], text=True, stdout=subprocess.PIPE)
        said += [line.split("\t") for line in r.stdout.splitlines()]
        if r.returncode:
            said.append(["problem", "crash", "", "snow.c ended with %d" % r.returncode])
        r = subprocess.run([leaving, *size], text=True, stdout=subprocess.PIPE)
        said += [line.split("\t") for line in r.stdout.splitlines()]
        if r.returncode:
            said.append(["problem", "crash", "", "leaving.c ended with %d" % r.returncode])
        r = subprocess.run([waits, *size, "700"], text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        said.append(["problem" if r.returncode else "note", "how long a tap takes", "", r.stdout[-1500:] if r.returncode else "fine, " + r.stdout.splitlines()[-1]])
        r = subprocess.run([twin, *size], text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        said.append(["problem" if r.returncode else "note", "clocks going back", "", r.stdout[-1500:] if r.returncode else r.stdout.splitlines()[-1]])
        r = subprocess.run([hours, *size, "1", str(a.seed)], text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        said.append(["problem" if r.returncode else "note", "an hour of his", "", r.stdout[-1500:] if r.returncode else "fine, " + r.stdout.splitlines()[-2]])
        r = subprocess.run([rhythm, *size, str(a.seed)], text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        said.append(["problem" if r.returncode else "note", "his laps", "", r.stdout[-1500:] if r.returncode else "fine, " + r.stdout.splitlines()[-1]])
        r = subprocess.run([limbs, *size], text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        said.append(["problem" if r.returncode else "note", "all of him", "", r.stdout[-1500:] if r.returncode else "fine, " + r.stdout.splitlines()[-1]])
        r = subprocess.run([places, *size, "12", str(a.seed)], text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        said.append(["problem" if r.returncode else "note", "random trips", "", r.stdout[-1500:] if r.returncode else "fine, " + r.stdout.splitlines()[-1]])
        r = subprocess.run([taps, *size, "400", str(a.seed)], text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        said.append(["problem" if r.returncode else "note", "random taps", "", r.stdout[-1500:] if r.returncode else "fine, " + r.stdout.splitlines()[-1]])
        r = subprocess.run([fuzz, *size, "fuzz", str(a.seed), "1500"], text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        last = r.stdout.splitlines()[-1] if r.stdout else ""
        if r.returncode:
            said.append(["problem", "random input", "", last if "pieces of the background" in last else r.stdout[-1500:]])
        else:
            said.append(["note", "random input", "", "fine, " + last])
    pictures = {}
    for state in STATES:
        raw = folder / (state + ".565")
        if not raw.exists():
            continue
        if not a.state or state in a.state:
            im = from_panel(raw.read_bytes(), glass.w, glass.h)
            pictures[state] = in_case(glass, im)
            pictures[state].save(folder / (state + ".png"), compress_level=1)
        raw.unlink()
    if pictures:
        sheet(list(pictures.values()), list(pictures), OUT / "glasses" / (glass.name + ".png"), 7)
    return said, pictures


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("glass", nargs="*")
    p.add_argument("--quick", action="store_true")
    p.add_argument("--state", action="append", choices=STATES)
    p.add_argument("--jobs", type=int, default=4, help="at once")
    p.add_argument("--seed", type=int, default=1, help="of the random input")
    a = p.parse_args()
    start = time.time()
    glasses = chosen(a.glass)
    for folder in ("glasses", "states"):
        (OUT / folder).mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(a.jobs) as pool:
        meters = ["meters.cpp", SRC / "layout.cpp"] + [SRC / ("font_%s.c" % f) for f in ("styrene_32", "styrene_48")]
        checked = dict(flags=("-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined"))
        crossing = pool.submit(compile_, "matrix-crossing", sources=["crossing.c", *meters])
        doors = pool.submit(compile_, "matrix-doors", "-DFIND_HOLES", sources=["doors.c", *meters])
        taps = None if a.quick else pool.submit(compile_, "matrix-taps", "-g", sources=["taps.cpp", SRC / "reset_time.cpp", *meters], **checked)
        places = None if a.quick else pool.submit(compile_, "matrix-places", sources=["places.c", *meters])
        waits = None if a.quick else pool.submit(compile_, "matrix-waits", sources=["waits.c", *meters])
        twin = None if a.quick else pool.submit(compile_, "matrix-twin", sources=["twin.c", *meters])
        hours = None if a.quick else pool.submit(compile_, "hours", sources=["hours.c"])
        snow = None if a.quick else pool.submit(compile_, "matrix-snow", sources=["snow.c"])
        leaving = None if a.quick else pool.submit(compile_, "matrix-leaving", sources=["leaving.c"])
        rhythm = None if a.quick else pool.submit(compile_, "matrix-rhythm", sources=["rhythm.c"])
        limbs = None if a.quick else pool.submit(compile_, "matrix-limbs", sources=["limbs.c"])
        look = pool.submit(compile_, "matrix-look", "-DFIND_HOLES", sources=["matrix.c"])
        fuzz = None if a.quick else pool.submit(compile_, "matrix-fuzz", "-g", sources=["frames.c", *meters], **checked)
        tools = look.result(), fuzz and fuzz.result(), crossing.result(), taps and taps.result(), places and places.result(), waits and waits.result(), twin and twin.result(), hours and hours.result(), snow and snow.result(), leaving and leaving.result(), rhythm and rhythm.result(), limbs and limbs.result(), doors.result()
        results = list(pool.map(lambda g: one_glass(g, a, *tools), glasses))
    problems = 0
    for line in disagreements():
        problems += 1
        print("PROBLEM  panels.py: " + line)
    for glass, (said, _) in zip(glasses, results):
        bad = [s for s in said if s[0] == "problem"]
        problems += len(bad)
        print("\n%-14s %s\n               %s" % (glass.name, "%d problems" % len(bad) if bad else "fine", ", ".join(glass.boards)))
        for kind, what, where, text in sorted(said, key=lambda s: s[0] != "problem"):
            print("    %s %-16s %-16s %s" % ("PROBLEM" if kind == "problem" else "note   ", what, where, text))
    if len(glasses) > 1:
        for state in a.state or STATES:
            have = [(g.name, r[1][state]) for g, r in zip(glasses, results) if state in r[1]]
            if have:
                sheet([im for _, im in have], [name for name, _ in have], OUT / "states" / (state + ".png"), 6)
    print("\n%d glasses, %d problems, %.0f s. Pictures: %s" % (len(glasses), problems, time.time() - start, OUT))
    return problems > 0


if __name__ == "__main__":
    sys.exit(main())
