"""Does the renderer still draw exactly what it drew before, and as fast?

  python3 tools/voxel/same_pixels.py [commit]           this working tree against a commit (HEAD)
  python3 tools/voxel/same_pixels.py [commit] --time    how long each step takes in both, in ms
  python3 tools/voxel/same_pixels.py [commit] --time --snow     this one while it snows and all is white
  python3 tools/voxel/same_pixels.py [commit] --still   only pictures in which the ground doesn't turn into another place
  python3 tools/voxel/same_pixels.py [commit] --town 4000     in another age than the first: century * 1000 + how far the next one is built
  python3 tools/voxel/same_pixels.py --show "day 1511" out.png    that picture before, now, and where they differ

Compares some 4000 pictures (frames.c) of each of the glasses it was made on.
Both sides are compiled without -ffast-math: with it, the compiler may round
differently after any change, and a pixel here and there moves by one."""
import argparse
import os
import subprocess
import tempfile

from PIL import Image, ImageChops

from panels import GLASSES, chosen
from world import BUILD, FAST, ROOT, SRC, compile_, from_panel, pack_data

STRICT = ("-O2", "-ffp-contract=off")
METERS = ["meters.cpp", SRC / "layout.cpp"] + [SRC / ("font_%s.c" % f) for f in ("styrene_32", "styrene_48")]

def checkout(commit):
    """the renderer as it was, in a folder of its own"""
    folder = BUILD / "before"
    folder.mkdir(parents=True, exist_ok=True)
    for old in folder.iterdir():
        old.unlink()

    def git(*args):
        return subprocess.check_output(["git", "-C", str(SRC), *args])

    for path in git("ls-tree", "--name-only", commit, "voxel/").decode().split():
        if path.startswith(("voxel/world", "voxel/voxel_lines")):
            (folder / path.split("/")[-1]).write_bytes(git("show", "%s:./%s" % (commit, path)))
    (folder.parent / "reset_time.h").write_bytes(git("show", commit + ":./reset_time.h"))      # of voxel_lines.cpp
    if git("ls-tree", commit, "../pack_voxel.py"):         # before it the tables were checked in
        with tempfile.TemporaryDirectory() as root:
            tar = subprocess.check_output(["git", "-C", str(ROOT), "archive", commit, "tools/voxel", "firmware/art", "firmware/pack_clawd.py", "firmware/pack_voxel.py"])
            subprocess.run(["tar", "-x", "-C", root], input=tar, check=True)
            pack_data(root, folder)
    return folder


def lines_of(folder):
    """what wrote two lines under the clock, if it is from the time when there were any"""
    return [folder / "voxel_lines.cpp", SRC / "reset_time.cpp"] if (folder / "voxel_lines.cpp").exists() else []


def pixels(line):
    """an act may get another name, and may take fewer shapes"""
    words = line.split(" ")
    return line if len(words) != 6 else words[-1]


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("commit", nargs="?", default="HEAD")
    p.add_argument("--time", action="store_true")
    p.add_argument("--snow", action="store_true")
    p.add_argument("--still", action="store_true")
    p.add_argument("--town", type=int)
    p.add_argument("--show", nargs=2, metavar=("SCENE", "OUT"))
    p.add_argument("--glass", action="append", help="a glass (panels.py), instead of the two it was made on")
    a = p.parse_args()
    if a.town is not None:
        os.environ["TOWN"] = str(a.town)
    before = checkout(a.commit)
    flags = FAST if a.time else STRICT
    header = (before / "world.h").read_text()
    old = ["-DSQUARES_ONLY"] * ("int square" in header) + ["-DSAY_IN_TWO"] * ("say[2]" in header) + ["-DSAYS"] * ("say[64]" in header) + ["-DCLOCK_UNDER_RINGS"] * ("VgLine clock, word" in header) + ["-DNO_FLOOR"] * ("VgBox ground" in header)
    programs = [compile_("frames-before", "-w", *old, flags=flags, voxel=before, sources=["frames.c", *METERS, *lines_of(before)]), compile_("frames-now", "-w", flags=flags, sources=["frames.c", *METERS])]
    todo = {g.name: [str(v) for v in (g.w, g.h, g.corner)] for g in (chosen(a.glass) if a.glass else (GLASSES["round"], GLASSES["480x480-round"], GLASSES["square"]))}
    if a.time:
        for glass, args in todo.items():
            best = [None, None]
            for _ in range(6):         # in turns, the best of each: a laptop has other things to do
                for i, program in enumerate(programs):
                    v = [float(x) for x in subprocess.check_output([program, *args, "time"], text=True, env=dict(os.environ, SNOW="1") if a.snow else None).splitlines()[-1].split()[1::2]]
                    best[i] = v if best[i] is None else [min(p, q) for p, q in zip(best[i], v)]
            for name, v in zip(("before", "now"), best):
                print("%-14s %-7s" % (glass, name), "  ".join("%s %.3f" % x for x in zip(("blocks", "prep", "shapes", "rows"), v)))
        return 0
    if a.show:
        for glass, args in todo.items():
            pictures = []
            for program in programs:
                raw = subprocess.run([program, *args], stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, env=dict(os.environ, SHOW=a.show[0])).stderr
                pictures.append(from_panel(bytes(raw), int(args[0]), int(args[1])))
            differs = ImageChops.difference(*pictures).convert("L").point(lambda v: 255 if v else 0)
            print(glass, "differs in", differs.getbbox(), "-", differs.histogram()[255], "pixels")
            o = Image.new("RGB", (pictures[0].width * 3, pictures[0].height))
            for i, im in enumerate(pictures + [differs.convert("RGB")]):
                o.paste(im, (i * im.width, 0))
            o.save(a.show[1].replace(".png", "-%s.png" % glass))
        return 0
    bad = 0
    for glass, args in todo.items():
        old, new = (r.communicate()[0].splitlines() for r in [subprocess.Popen([program, *args], stdout=subprocess.PIPE, text=True, env=dict(os.environ, STILL="1") if a.still else None) for program in programs])
        differ = [n for o, n in zip(old, new) if pixels(o) != pixels(n)]
        bad += len(differ) + abs(len(old) - len(new))
        print("%-14s %d lines%s, %d differ%s" % (glass, len(new), ", %d without the ground turning" % sum(n != "the ground turns" for n in new) if a.still else "", len(differ), "".join("\n    " + n for n in differ[:8])))
        more = sum(int(n.split(" ")[4]) - int(o.split(" ")[4]) for o, n in zip(old, new) if len(o.split(" ")) == 6 == len(n.split(" ")))
        if more:
            print("    %+d shapes in all of them" % more)
    return bad > 0


if __name__ == "__main__":
    raise SystemExit(main())
