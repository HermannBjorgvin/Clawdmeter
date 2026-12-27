"""The drawings the desktop app's Voxel World switch is built from, taken from
this renderer's own: Clawd's official jump (clawd.py) and a few things from
round his home (town/, props.py).

  python3 tools/voxel/switch_art.py          writes the app's art.txt
  python3 tools/voxel/switch_art.py --check  only says whether it is up to date
"""
import sys

import clawd
import props
import town_kit

OUT = clawd.ROOT / "desktop/crates/clawdmeter-app/src/ui/voxel_world/art.txt"
LETTERS = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!$%&()*+,-/:;<=>?@[]^_{|}~"


def drawings():
    a = clawd.ANIMATIONS["jumping happy"]
    for f in range(a.count):
        cells = a.frame(f)
        yield "clawd %d" % a.holds[f], [[a.palette[c] if c else None for c in cells[y * a.w:(y + 1) * a.w]] for y in range(a.h)]
    town_kit.load()
    for name in ("HOUSE", "YARD"):
        for d in town_kit.THINGS[name][1][0][0]:
            yield name.lower(), d.cells
    yield "tree", props.DRAWINGS["LIME"].cells


def text():
    colors, out = {}, []
    for name, rows in drawings():
        out.append("# " + name)
        for row in rows:
            line = ""
            for c in row:
                if c is None:
                    line += "."
                else:
                    line += colors.setdefault(tuple(int(v) for v in c[:3]), LETTERS[len(colors)])
            out.append(line.rstrip(".") or ".")
    head = ["Made by tools/voxel/switch_art.py from the renderer's drawings. Not by hand."]
    head += ["%s %02x%02x%02x" % ((l,) + c) for c, l in colors.items()]
    return "\n".join(head + out) + "\n"


if __name__ == "__main__":
    new = text()
    if "--check" in sys.argv:
        sys.exit(0 if OUT.read_text() == new else "art.txt is not what the drawings give: run switch_art.py")
    OUT.write_text(new)
    print("%s: %d bytes" % (OUT.name, len(new)))
