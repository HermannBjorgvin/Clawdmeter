"""Makes gaps.json: which near-black cells of Clawd's frames are see-through in
the official GIFs. tools/convert_official_clawd.js inks every enclosed gap,
which nobody sees on a black screen; here there is a world behind him.

  python3 tools/voxel/gaps.py        needed again only when the frames change
"""
import json

from PIL import Image

from clawd import ANIMATIONS, ROOT

INK = (16, 20, 16)
GIFS = {"sailing scene": "ac0fa108.gif", "cloud": "Clawd-Cloud-once.gif", "walking": "Clawd-Walking.gif", "racing car": "Clawd-RacingCar.gif",
        "skateboard": "Clawd-Skateboard.gif", "soccer": "Clawd-Soccer.gif", "magnifier": "Clawd-Magnifier.gif", "trumpet": "Clawd-Trumpet.gif"}
W, H = 55, 37


def official(path):
    """every frame of the GIF, one RGBA pixel for each cell"""
    gif, out = Image.open(path), []
    for f in range(gif.n_frames):
        gif.seek(f)
        im = gif.convert("RGBA")
        out.append([[im.getpixel((int((x + .5) * im.width / W), int((y + .5) * im.height / H))) for x in range(W)] for y in range(H)])
    return out


def differs(pixel, c):
    return pixel[3] == 0 or max(abs(p - q) for p, q in zip(pixel, c)) > 40


gaps = {}
for name, file in GIFS.items():
    a, gif, found = ANIMATIONS[name], official(ROOT / "research/clawd-official" / file), {}
    for f in range(a.count):
        cells = [(a.ox + i % a.w, a.oy + i // a.w, a.palette[c]) for i, c in enumerate(a.frame(f)) if c]
        cells = [c for c in cells if c[0] < W and c[1] < H]
        same = min(gif, key=lambda g: sum(differs(g[y][x], c) for x, y, c in cells if max(c) >= 48))     # the converter drops doubles, so the numbers don't match
        see_through = [[x, y] for x, y, c in cells if c == INK and same[y][x][3] == 0]
        if see_through:
            found[f] = see_through
    gaps[name] = found
    print("%-14s %4d cells in %d of %d frames" % (name, sum(map(len, found.values())), len(found), a.count))
(ROOT / "tools/voxel/gaps.json").write_text(json.dumps(gaps, separators=(",", ":")))
