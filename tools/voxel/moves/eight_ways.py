"""He walks in eight directions: towards us, away from us, to the right and the left, and the four between them.

Three of these are drawings of ours: towards us, away from us, and the low ones he turns through. To the right he has his
official walk, and towards us to the right too, for he shows us three quarters of himself in it. Away to the right it is the
same walk without its eyes, mirrored and played backwards (clawd.py): his legs then go as those of somebody who leaves.
Everything to the left is mirrored by the renderer.

There is nothing on his back. It is the official body without its eyes, 16 wide and 12 high, and his arms and legs do the
rest. A step is three drawings of the twelve a second, as high as in the official walk: up one cell, up two, down. Two of his
legs stand where they stood, two are in the air, and his body goes over the ones that stand.

Which drawing is used when: WAYS in acts.py. Who walks him: firmware/src/voxel/world_walk.c."""

LEFT, TOP, LEGS, FEET = 15, 21, (4, 8, 14, 18), 36         # as in Walking 0, on the stage of 54 x 54


def him(rise=0, sway=0, lifted=(), arms=(0, 0), eyes=None, side=0, high=2, body=12):
    """{(x, y): letter}. rise: of his body; sway: of it over his feet; lifted: these legs are in the air; arms: how much
    lower each hangs than in Walking 0, None: he has it before him; side: so many columns are his side, on the left
    below 0; eyes: how far to the right he looks, None: we see his back"""
    p = {}
    top = TOP - rise + 12 - body

    def box(x0, y0, x1, y1, c="o"):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                p[LEFT + x, y] = c

    for i, x in enumerate(LEGS):
        if i in lifted:
            box(x + sway, top + body, x + sway + 1, FEET - high)
        else:
            box(x, top + body, x + 1, FEET)
    for x, low in ((sway, arms[0]), (20 + sway, arms[1])):
        if low is not None:
            box(x, top + 4 + low, x + 3, top + 7 + low)
    box(4 + sway, top, 19 + sway, top + body - 1)
    if side:
        x0, x1 = (4, 3 - side) if side < 0 else (20 - side, 19)
        box(x0 + sway, top, x1 + sway, top + body - 1, "s")
    if eyes is not None:
        for x in (6, 16):
            box(x + eyes + sway, top + 2, x + eyes + sway + 1, top + 3, "#")
    return p


def steps(eyes=None, narrow=False):
    """two of them, six drawings. narrow: his arms are before him, or he wouldn't go through a door"""
    out = []
    for lifted, s, arms in (((0, 2), 1, ((0, 1), (-1, 1), (0, 0))), ((1, 3), -1, ((1, 0), (1, -1), (0, 0)))):        # the arm on the side that goes up is ahead of him
        a, b, c = ((None, None),) * 3 if narrow else arms
        out += [him(1, s, lifted, a, eyes), him(2, s, lifted, b, eyes), him(0, 0, (), c, eyes)]
    return out


def low(eyes=None, side=0):
    return him(-1, 0, (), (1, 1), eyes, side, body=11)


SETS = dict(                           # name: drawings. clawd.py numbers them in this order
    back=[him()],
    away=steps(),
    towards=steps(eyes=0),
    away_narrow=steps(narrow=True),
    towards_narrow=steps(eyes=0, narrow=True),
    low=[low(0), low(1), low(2, -3), low(None, 3), low()],                                # towards us, to the right of that, right, away to the right, away
    push=[him(-1, arms=(None, None)), him(1, arms=(None, None))])                         # a door
FRAMES = [f for drawings in SETS.values() for f in drawings]


def numbers(name):
    """the frames of a set"""
    names = list(SETS)
    first = sum(len(SETS[n]) for n in names[:names.index(name)])
    return list(range(first, first + len(SETS[name])))
