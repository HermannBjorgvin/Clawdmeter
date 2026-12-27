"""Makes the two drawings of gen.py that come out of pictures, as text one can read:

  clock.txt      the clock's figures, out of Tiempos Text
  painter.txt    the official Micro Painter without his brush (town_kit.py), in the format of firmware/art/clawd/

  python3 tools/voxel/figures.py

Only this needs Pillow, and only when one of them is to change: both files are
checked in. The figures depend a little on the version of FreeType in it (made
with Pillow 13.0.0, FreeType 2.14.3)."""
import math
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
TIEMPOS = str(ROOT / "assets/TiemposText-400-Regular.otf")
PAINTER = "research/clawd-official/Clawd-Micro-Painter.gif"
SHADES = ".123456789abcdef"


def clock(characters, size):
    font = ImageFont.truetype(TIEMPOS, size * 4, layout_engine=ImageFont.Layout.BASIC)      # the same with and without raqm
    out = ["# The clock's figures, Tiempos Text at %d px, made by figures.py. A cell is a pixel, . to f: how much of" % size,
           "# it is covered. top: of the first row, from the line they stand on. advance: to the next one, in 1/16 px."]
    for ch in characters:
        w, h = math.ceil(font.getlength(ch) / 4) + 2, round(size * 1.35)
        im = Image.new("L", (w * 4, h * 4), 0)
        ImageDraw.Draw(im).text((4, size * 4), ch, font=font, fill=255, anchor="ls")
        im = im.reduce(4)
        _, top, _, bottom = im.getbbox() or (0, 0, 1, 1)
        out += ["", "figure %s top %d advance %d" % (ch, top - size, round(font.getlength(ch) / 4 * 16))]
        out += ["".join(SHADES[min(15, (im.getpixel((x, y)) * 15 + 127) // 255)] for x in range(w)) for y in range(top, bottom)]
    return out


def painter():
    im = Image.open(ROOT / PAINTER)
    out = ["# The official Micro Painter without his brush: %s, made by figures.py." % PAINTER,
           "# The format is that of firmware/art/clawd/README.md. Don't retouch him.",
           "name micro painter", "category core", "origin 0 0", "color o #d97757", "color x #141413"]
    for f in range(2):
        im.seek(f)
        now = im.convert("RGBA")
        out += ["", "frame %d ms" % (im.info.get("duration") or 100)]
        for y in range(3, 12):
            cells = [now.getpixel((x * 16 + 8, y * 16 + 8)) for x in range(10)]
            out.append("".join("." if a <= 128 or g >= 200 else "o" if r > 150 else "x" for r, g, _, a in cells))
    return out


if __name__ == "__main__":
    for name, lines in (("clock.txt", clock("0123456789:APM", 26)), ("painter.txt", painter())):      # own_glyph in world_words.c
        (HERE / name).write_bytes(("\n".join(lines) + "\n").encode())
