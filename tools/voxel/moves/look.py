"""Looks at a movement: every frame on one sheet, or a film. MOVE is a file of this folder: aboard, slip, abacus, bench.

  python3 tools/voxel/moves/look.py MOVE sheet out.png [scene] [first last]
  python3 tools/voxel/moves/look.py MOVE film out.mp4 [scene]
  python3 tools/voxel/moves/look.py MOVE beside out.mp4            official ones on the left, ours on the right (aboard)

A move has SCENES {name: (keys, where)}, scene(key, where): its cells, the ticks first in every key, and BESIDE: which
official film stands beside which scene. Needs ffmpeg."""
import importlib
import subprocess
import sys

from PIL import ImageDraw

from flat import *  # noqa: F403


def frames(name):
    keys, at = move.SCENES[name]
    return [(move.scene(k, at), k[0]) for k in keys]


def sheet(lists, path, s=5, columns=8, first=0, last=None):
    cw, ch = W * s + 6, H * s + 18
    rows, all_ = 0, []
    for name, fs in lists:
        fs = list(enumerate(fs))[first:last]
        all_.append((name, fs, rows))
        rows += (len(fs) + columns - 1) // columns
    o = Image.new("RGB", (columns * cw + 6, rows * ch + 6), (40, 44, 52))
    d = ImageDraw.Draw(o)
    for name, fs, r0 in all_:
        for k, (i, (cells, ticks)) in enumerate(fs):
            x, y = 6 + k % columns * cw, 6 + (r0 + k // columns) * ch
            o.paste(picture(cells, s), (x, y))
            d.text((x + 2, y + H * s + 2), "%s %d   %d ms" % (name, i, round(ticks * 25 / 3) * 10), fill=(220, 220, 215))
    o.save(path)


def theirs(name):
    return [(cells, round(ms * 12 / 1000)) for cells, ms in gif(name)]


def beside(pairs, s=16):
    """each pair at the same time; whoever is done first waits in his last frame"""
    for official_, ours in pairs:
        two = [[c for c, ticks in fs for _ in range(ticks)] for fs in (official_, frames(ours))]
        for t in range(max(map(len, two)) + 8):
            im = Image.new("RGB", (2 * W * s + s, H * s), (40, 44, 52))
            for i, cells in enumerate(two):
                im.paste(picture(cells[min(t, len(cells) - 1)], s), (i * (W + 1) * s, 0))
            yield im


def film(pictures, path):
    p = None
    for im in pictures:
        p = p or subprocess.Popen(["ffmpeg", "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", "%dx%d" % im.size, "-r", "12", "-i", "-",
                                   "-c:v", "libx264", "-crf", "14", "-pix_fmt", "yuv420p", "-r", "24", path], stdin=subprocess.PIPE)
        p.stdin.write(im.tobytes())
    p.stdin.close()
    if p.wait():
        sys.exit("ffmpeg ended with %d" % p.returncode)


if __name__ == "__main__":
    move = importlib.import_module(sys.argv[1])
    what, path, more = sys.argv[2], sys.argv[3], sys.argv[4:]
    names, numbers = [a for a in more if a in move.SCENES] or list(move.SCENES), [int(a) for a in more if a.isdigit()]
    if what == "sheet":
        sheet([(n, frames(n)) for n in names], path, first=numbers[0] if numbers else 0, last=numbers[1] if numbers else None)
    elif what == "film":
        film((picture(cells, 16) for n in names for cells, ticks in frames(n) for _ in range(ticks)), path)
    else:
        film(beside([(theirs(a), b) for a, b in move.BESIDE]), path)
