"""How a drawing is kept on the board: small, and read from its top left to its
bottom right (next_run and next_top in world_props.c are the other side of it).

A row is one byte, how many pieces it has, and then the pieces: a high nibble,
how long less one, and a low one, 0 for a gap, 1 to 14 for one of the drawing's
own inks, 15 for the colour that is in the next byte. A piece of more than 16 is
several. Every row there is, is there once, whoever has it: frames mostly differ
in a few. What of it is open to the sky is worked out from the row above.

  python3 tools/voxel/rows.py        reads every drawing as the board does, and compares it cell for cell"""

LONG, ANY = 16, 15


class Rows:
    def __init__(self):
        self.bytes, self.rows, self.inks = bytearray(), [], []
        self._row, self._drawing, self._sets = {}, {}, []

    def _choose(self, colors, scope):
        """the set of inks that costs least: one there is, with room for what it lacks, or a new one"""
        often = sorted(colors, key=lambda c: -colors[c])
        best, cost = None, len(often[:ANY - 1]) + sum(colors[c] for c in often[ANY - 1:])
        for s in self._sets:
            if s["scope"] != scope:
                continue
            lacks = [c for c in often if c not in s["inks"]]
            room = ANY - 1 - len(s["inks"])
            its = len(lacks[:room]) + sum(colors[c] for c in lacks[room:])
            if its < cost:
                best, cost = s, its
        if best is None:
            best = dict(scope=scope, inks=[])
            self._sets.append(best)
        best["inks"] += [c for c in often if c not in best["inks"]][:ANY - 1 - len(best["inks"])]
        return best

    def add(self, w, h, runs, scope=0):
        """runs: (row, from, to, colour). scope: whose colours they are. Gives a handle for place()"""
        key = (w, h, scope, tuple(runs))
        if key not in self._drawing:
            colors = {}
            for _, _, _, c in runs:
                colors[c] = colors.get(c, 0) + 1
            self._drawing[key] = [w, h, runs, self._choose(colors, scope)]
        return self._drawing[key]

    def finish(self):
        """now that every set of inks is complete"""
        for s in self._sets:
            s["at"] = len(self.inks)
            self.inks += s["inks"]
        lists = {}
        for d in self._drawing.values():
            w, h, runs, s = d
            rows = [bytearray() for _ in range(h)]
            pieces, end = [0] * h, [0] * h

            def piece(y, n, low, more=b""):
                while n > 0:
                    rows[y] += bytes([(min(n, LONG) - 1) << 4 | low]) + more
                    pieces[y] += 1
                    n -= LONG
            for y, x0, x1, c in runs:
                piece(y, x0 - end[y], 0)
                if c in s["inks"]:
                    piece(y, x1 - x0, s["inks"].index(c) + 1)
                else:
                    piece(y, x1 - x0, ANY, bytes([c]))
                end[y] = x1
            at = []
            for y in range(h):
                row = bytes([pieces[y]]) + bytes(rows[y])
                if row not in self._row:
                    self._row[row] = len(self.bytes)
                    self.bytes += row
                at.append(self._row[row])
            if tuple(at) not in lists:
                lists[tuple(at)] = len(self.rows)
                self.rows += at
            d.append((lists[tuple(at)], s["at"], len(runs)))
        assert len(self.bytes) < 65536 and len(self.rows) < 65536 and len(self.inks) < 65536
        for d in self._drawing.values():
            assert self.read(d[0], d[1], *d[4][:2]) == list(d[2])

    @staticmethod
    def place(handle):
        """(its first row in rows, its inks, how many runs)"""
        return handle[4]

    def read(self, w, h, first, inks):
        out = []
        for y in range(h):
            at, x = self.rows[first + y], 0
            n, at = self.bytes[at], at + 1
            for _ in range(n):
                b, at = self.bytes[at], at + 1
                color = None if not b & 15 else self.inks[inks + (b & 15) - 1] if b & 15 < ANY else self.bytes[at]
                at += b & 15 == ANY
                end = x + (b >> 4) + 1
                if color is not None:
                    if out and out[-1][0] == y and out[-1][2] == x and out[-1][3] == color:
                        out[-1] = (y, out[-1][1], end, color)
                    else:
                        out.append((y, x, end, color))
                x = end
        return out


CHECK = r"""
#include <stdio.h>
#include "world_internal.h"
int main(void) {
    static const int n_town = %d, n_props = sizeof(PROPS) / sizeof(PROPS[0]);
    for (int id = 0; id < n_props + n_town; id++)
        for (int tops = 0; tops < 2; tops++) {
            const Art a = art_of(id < n_props ? id : TOWN_PROP + id - n_props);
            int n = 0;
            for (Reading q = reading(&a); tops ? next_top(&q) : next_run(&q); n++)
                printf("%%d %%d %%d %%d %%d %%d %%d %%d\n", id, tops, q.run.row, q.run.from, q.run.to, a.rgb[q.run.color][0], a.rgb[q.run.color][1], a.rgb[q.run.color][2]);
            if (!tops && n != a.runs) printf("%%d has %%d runs, not %%d\n", id, n, a.runs);
        }
    return 0;
}
"""


def spans(d, only_open):
    def there(x, y):
        return d.cells[y][x] is not None and (not only_open or y == 0 or d.cells[y - 1][x] is None)
    for y, row in enumerate(d.cells):
        x = 0
        while x < d.w:
            end = x + 1
            if there(x, y):
                while end < d.w and row[end] == row[x] and there(end, y):
                    end += 1
                yield (y, x, end, *row[x][:3])
            x = end


if __name__ == "__main__":
    import subprocess
    import sys
    import tempfile
    from pathlib import Path

    import props
    import town_kit
    import world
    town_kit.load(True)
    drawings, seen = list(props.DRAWINGS.values()), []
    for _, ages in town_kit.THINGS.values():
        keys = set()
        for age in town_kit.ALL:
            its = ages[age][0]
            if tuple(map(id, its)) not in keys:
                keys.add(tuple(map(id, its)))
                seen += its
    with tempfile.TemporaryDirectory() as folder:
        c = Path(folder) / "check.c"
        c.write_text(CHECK % len(seen))
        said = subprocess.run([world.compile_("rows", "-w", sources=[c])], check=True, text=True, stdout=subprocess.PIPE).stdout.splitlines()
    want = [" ".join(map(str, (i, tops, *s))) for i, d in enumerate(drawings + seen) for tops in (0, 1) for s in spans(d, tops)]
    if said != want:
        at = next((i for i, (a, b) in enumerate(zip(said, want)) if a != b), min(len(said), len(want)))
        sys.exit("not the same from line %d on: %s, and it should be %s" % (at, said[at:at + 3], want[at:at + 3]))
    print("%d drawings, %d runs and tops: all the same" % (len(drawings + seen), len(want)))
