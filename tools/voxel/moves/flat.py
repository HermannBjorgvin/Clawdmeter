"""New movements against the official GIFs (research/clawd-official), and as pictures: for looking at them, with Pillow.
The stage itself is in stage.py."""
from functools import cache

from PIL import Image, ImageSequence

from stage import *  # noqa: F403

OFFICIAL = ROOT / "research/clawd-official"
ORANGE, SHADE, EYE = (217, 119, 87), (191, 105, 77), (0, 0, 0)
HIM = {"o": ORANGE, "s": SHADE, "#": EYE}
PAGE = (240, 238, 230)


@cache
def gif(name):
    """[[cells {(x, y): rgb}, ms]] of a GIF, equal neighbours as one"""
    im, out = Image.open(OFFICIAL / (name + ".gif")), []
    for f in ImageSequence.Iterator(im):
        ms, p = f.info.get("duration", 0), f.convert("RGBA")
        w, h = p.size
        px, cells = p.load(), {}
        for y in range(H):
            for x in range(W):
                r, g, b, a = px[int((x + .5) * w / W), int((y + .5) * h / H)]
                if a > 128:
                    cells[x, y] = (r, g, b)
        if out and out[-1][0] == cells:
            out[-1][1] += ms
        else:
            out.append([cells, ms])
    return out


def picture(cells, s, back=PAGE):
    """cells {(x, y): rgb} as an image, s pixels a cell"""
    im = Image.new("RGB", (W, H), back)
    for (x, y), c in cells.items():
        if 0 <= x < W and 0 <= y < H:
            im.putpixel((x, y), c)
    return im.resize((W * s, H * s), Image.NEAREST)
