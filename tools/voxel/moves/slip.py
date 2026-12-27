"""The puddle on his path is frozen, and he learns to walk on it: SLIP, SPLITS and CREEP (world_ice.c).

SLIP, on new ice: he takes a run-up, hops on, lands well, and shows off as a skater does. Then his feet go. He slides on
sitting, turns once round without being asked, and stops facing you. Did you see that? Then he is glad.

SPLITS, the next time round: he knows better by now. He feels the ice with a toe, creeps on with his arms out, wobbles,
and catches himself. One step before the end he throws up his arms. His feet leave him slowly, two to each side, and he
is still beaming when he sits. Only then he opens his eyes.

CREEP, from then on: he can do it.

UP is how he gets to his feet when he is needed in the middle of it.

A key is (ticks, pose, cells the ground passes under him, what happens): ticks of 1/12 s. On the ice his feet may slide,
off it they stand."""
from stage import GROUND, LEFT, mirrored, moved, official

OPEN, SHUT, HAPPY, SET, WIDE, WIDER, WIDEST = "open", "shut", "happy", "set", 3, 4, 5
CORNER, HEAD, GONE = "corner", "head", None
LEGS = 0, 4, 10, 14                    # as in Walking 0, from the left of his body


# ---- Drawing him. x from the left of his body, which is 16 wide and 12 high; rows of the legs from the ground up

def eyes(p, kind, rows=0):
    """p with other eyes in the same places. The shapes are Anthropic's: Jumping 9, 10, Dancing 1, 3, Pointing 11"""
    black = [at for at, c in p.items() if c == "#"]
    split = (min(x for x, _ in black) + max(x for x, _ in black)) / 2
    out = {at: "o" if c == "#" else c for at, c in p.items()}
    for i in range(2):
        mine = [at for at in black if (at[0] > split) == bool(i)]
        out.update(eye(min(x for x, _ in mine), min(y for _, y in mine) + rows, kind, i))
    return out


def eye(x, y, kind, right):
    """x, y: where the open eye begins"""
    if kind == OPEN:
        cells = [(0, 0), (1, 0), (0, 1), (1, 1)]
    elif kind == SHUT:
        cells = [(0, 1), (1, 1), (2, 1)]
    elif kind == HAPPY:
        cells = [(c - (2 if right else 0), r) for c, r in ((1, 0), (2, 0), (0, 1), (3, 1))]
    elif kind == SET:
        cells = [(1 - right, 0), (0, 1), (1, 1)]
    else:
        cells = [(c, r) for c in (0, 1) for r in range(kind)]
    return {(x + c, y + r): "#" for c, r in cells}


def him(high=4, side=0, look=0, kind=OPEN, down=0, arms=(0, 0), lean=0, legs=None, seen=True, over=0, up=0):
    """high: his body over the ground, 0: he sits. side: so many columns of it are his side, on the left, or below 0 on the
    right. look, down: his eyes, from where they are when he looks at you. arms: rows lower than in Walking 0, CORNER, HEAD
    or GONE. lean: 1, the right half of his head is a row higher, -1 the left. legs: boxes (x0, y0, x1, y1) or these with a
    letter, None: they stand. seen: his eyes. over: his body over his feet to the right. up: all of him off the ground"""
    p, top = {}, GROUND - high - 11
    x_ = LEFT + 8 + over

    def box(x0, y0, x1, y1, c="o", x=x_):
        for v in range(min(y0, y1), max(y0, y1) + 1):
            for u in range(x0, x1 + 1):
                p[x + u, v] = c

    for x0, y0, x1, y1, *c in legs if legs is not None else [(x, 0, x + 1, high) for x in LEGS]:
        box(x0, GROUND - y0, x1, GROUND - y1, *c, x=LEFT + 8)
    left, right = "s" if side > 0 else "o", "s" if side < 0 else "o"
    raised = (-1 if lean < 0 else 0, -1 if lean > 0 else 0)
    box(0, top, 15, top + 11)
    if lean:
        box(0 if lean < 0 else 7, top - 1, 8 if lean < 0 else 15, top - 1)
    for i, (a, c) in enumerate(zip(arms, (left, right))):
        if a == HEAD:
            x0 = 10 if i else 2
            box(x0, top - 4, x0 + 3, top - 1)
        elif a == CORNER:
            x0 = 14 if i else -2
            box(x0, top - 2 + raised[i], x0 + 3, top + 1 + raised[i])
            if c == "s":
                box(x0 if not i else x0 + 1, top - 2 + raised[i], x0 + 2 + i, top + 1 + raised[i], "s")
        elif a is not GONE:
            x0 = 16 if i else -4
            box(x0, top + 4 + a + raised[i], x0 + 3, top + 7 + a + raised[i])
            if c == "s":
                box(x0 if not i else x0 + 1, top + 4 + a + raised[i], x0 + 2 + i, top + 7 + a + raised[i], "s")
    if side:
        x0, x1 = (0, side - 1) if side > 0 else (16 + side, 15)
        box(x0, top - (1 if (lean < 0) == (side > 0) and lean else 0), x1, top + 11, "s")
    if seen:
        for i, x0 in enumerate((2, 12)):
            p.update(eye(x_ + min(x0 + look, 13 if kind == SHUT else 14), top + 2 + down + raised[i], kind, i))
    return moved(p, up=up)


def on(legs, row, upper):
    """the legs of one drawing, from this row down, under the body of another one"""
    return {**{at: c for at, c in legs.items() if at[1] >= row}, **{at: c for at, c in upper.items() if at[1] < row}}


# ---- What Anthropic has drawn, as it is
IDLE = official("walking", 0)
WALK = [official("walking", i) for i in range(7)]
STRIDE = 1, 2, 1, 1, 2                 # cells for each of the drawings 2 to 6 of it: his front foot stands still
DUCK, STRETCH, RISE, UP = [official("jumping happy", i) for i in (1, 2, 3, 4)]
OVER, FALL, LAND, LOW, STANDS = [official("jumping happy", i) for i in (8, 9, 10, 11, 12)]
BLINK = official("dancing", 1)
SKATER, OTHER_LEG = official("dancing", 5), official("dancing", 7)
READY = official("pointing", 11)       # knees out, his mind made up
CRAB = [official("crab walking", i) for i in range(9)]

# ---- New: he runs. On two of his legs he lands, with all of them in the air he flies, and the faster he is the further he leans
# over his feet and the longer he flies. His arms go against each other, as in Dancing 5 and 7
X = None                               # in the air
FEET = dict(                           # for each leg where it is in each row, from the ground up to his body
    push=((-4, -3, -2, -1, 0), (X, 2, 2, 3, 4), (7, 8, 9, 9, 10), (X, 17, 16, 15, 14)),
    lands=((X, X, -2, -1, 0), (5, 5, 5, 4, 4), (X, 8, 9, 9, 10), (17, 16, 16, 15, 14)),
    tucks=((X, X, 0, -1, 0), (X, X, 5, 4, 4), (X, X, 9, 9, 10), (X, X, 14, 13, 14)),
    stretches=((X, -5, -4, -2, 0), (X, X, 1, 2, 4), (X, X, 13, 12, 10), (X, 19, 18, 16, 14)))


def legs(rows, lean=0, flies=False):
    """boxes of legs, for him(): 2 wide, and where one goes far aside from row to row it still hangs together. The hips are over the feet by lean"""
    out = []
    for i, leg in enumerate(rows):
        at = [x if x is X else x + (lean if flies else round(lean * r / 4)) for r, x in enumerate(leg)]
        for r, x in enumerate(at):
            if x is not X:
                over = at[r + 1] if r < 4 and abs(at[r + 1] - x) > 1 else x
                out.append((min(x, over), r, max(x, over) + 1, r, "s" if i == 0 else "o"))
    return out


def runs(feet, lean, arm, up=0):
    """arm: 1 his right arm is ahead, -1 his left one"""
    return him(4, 3, 3, SET, 0, (-arm, arm), -1 if lean > 1 else 0, legs(FEET[feet], lean, up > 0), over=lean, up=up)


def over(p, by):
    """his body so many cells further than his feet, which stand where they stood"""
    return {(x + round(by * min(1, (GROUND - y) / 4)), y): c for (x, y), c in p.items()}


RUN = [(runs("push", 0, 1), 1), (runs("lands", 1, 0), 1.5), (runs("push", 1, -1), 1.8), (runs("tucks", 1, -1, 1), 2.4), (runs("lands", 2, 0), 2.2), (runs("push", 2, 1), 2.4), (runs("stretches", 2, 1, 2), 3.2),
       (runs("lands", 2, 0), 2.6), (runs("push", 3, -1), 2.8), (runs("stretches", 3, -1, 3), 4), (runs("lands", 3, 0), 3)]        # and how far each takes him

# ---- New: his feet go
RUNS_ON_THE_SPOT = [eyes(on(WALK[2], 32, SKATER), WIDE), eyes(on(WALK[3], 31, OTHER_LEG), WIDE), eyes(on(WALK[4], 32, SKATER), WIDE), eyes(on(WALK[6], 32, OTHER_LEG), WIDE)]
AHEAD = [(17, 0, 20, 1), (17, 3, 20, 4)]                                                                    # both his near legs straight out to the right
TIPS = him(4, 3, 3, WIDER, 0, (0, -2), 1, legs(((2, 1, 0, -1, 0), (6, 5, 4, 3, 4)), -2) + [(8, 3, 12, 4), (12, 2, 16, 3), (16, 1, 20, 2)], over=-2)
KICKS = {at: c for at, c in moved(official("skateboard", 29), up=-13).items() if at[1] >= 34 and at[1] <= 36}        # his legs in the air, without the board
FLIES = {**him(3, 3, 3, WIDEST, 0, (CORNER, CORNER), 1, legs=[]), **KICKS}
SITS_DOWN = him(0, 3, 3, SHUT, 1, (CORNER, CORNER), legs=[(-3, 0, -1, 1, "s"), (16, 0, 22, 1)])


def sits(way, kind=WIDE, down=0, arms=(-1, -1)):
    """on his seat, his legs before him. way: 0 to us, 2 right, 4 away, 6 left, and between them"""
    if way in (5, 6, 7):
        return mirrored(sits(8 - way, kind, down, arms[::-1]))
    side, look, left, right = ((0, 0, 6, 6), (1, 1, 5, 7), (3, 3, 3, 7), (-3, 0, 5, 3), (0, 0, 5, 5))[way]
    boxes = [(-left, 0, -1, 1, "s" if side > 1 else "o"), (16, 0, 15 + right, 1, "s" if side < 0 else "o")]
    return him(0, side, look, kind, down, arms, legs=boxes, seen=way < 3)


GLAD = him(0, 0, 0, HAPPY, 0, (HEAD, HEAD), legs=[(-6, 0, -1, 1), (16, 0, 21, 1)])

# ---- New: he feels his way
PEERS = him(4, 1, 2, OPEN, 2, (0, 1), -1)
TOE = him(4, 1, 2, OPEN, 2, (-1, 0), -1, legs=[(0, 0, 1, 4), (4, 0, 5, 4), (10, 0, 11, 4), (14, 3, 16, 4), (16, 1, 17, 3)])
TAP = him(4, 1, 2, OPEN, 2, (-1, 0), -1, legs=[(0, 0, 1, 4), (4, 0, 5, 4), (10, 0, 11, 4), (14, 3, 16, 4), (16, 2, 17, 3), (17, 0, 18, 1)])
SHUFFLE = [eyes(CRAB[i], OPEN, 1) for i in (1, 2, 4, 6)]
WOBBLE = [eyes(SKATER, WIDE), eyes(OTHER_LEG, WIDE)]
PLEASED = eyes(IDLE, HAPPY)
CHEERS = moved(official("jumping happy", 4), up=-10)
SINKS = [
    him(4, kind=HAPPY, arms=(HEAD, HEAD), legs=[(0, 3, 1, 4), (-1, 0, 0, 2), (4, 2, 5, 4), (3, 0, 4, 1), (10, 2, 11, 4), (11, 0, 12, 1), (14, 3, 15, 4), (15, 0, 16, 2)]),
    him(3, kind=HAPPY, arms=(HEAD, HEAD), legs=[(-1, 2, 1, 3), (-3, 0, -1, 1), (3, 2, 5, 3), (2, 0, 3, 1), (10, 2, 12, 3), (12, 0, 13, 1), (14, 2, 16, 3), (16, 0, 18, 1)]),
    him(2, kind=HAPPY, arms=(HEAD, HEAD), legs=[(-3, 1, 1, 2), (-5, 0, -2, 1), (2, 1, 5, 2), (0, 0, 3, 0), (10, 1, 13, 2), (12, 0, 15, 0), (14, 1, 18, 2), (17, 0, 20, 1)]),
    him(1, kind=HAPPY, arms=(HEAD, HEAD), legs=[(-6, 0, 0, 1), (15, 0, 21, 1)]),
    him(0, kind=HAPPY, arms=(HEAD, HEAD), legs=[(-6, 0, 0, 1), (15, 0, 21, 1)]),
]
SPLIT = him(0, kind=OPEN, arms=(HEAD, HEAD), legs=[(-6, 0, 0, 1), (15, 0, 21, 1)])
ARMS_DOWN = him(0, kind=OPEN, arms=(1, 1), legs=[(-6, 0, 0, 1), (15, 0, 21, 1)])
ARMS_DOWN_BLINK = eyes(ARMS_DOWN, SHUT)
PULLS_IN = him(2, kind=OPEN, down=3, arms=(1, 1), legs=[(-2, 0, 0, 1), (4, 0, 5, 2), (10, 0, 11, 2), (15, 0, 17, 1)])

# ---- What he does
SPLASH, THUD = "SPLASH", "THUD"


def walk(cycles):
    return [(1, WALK[f], far, None) for _ in range(cycles) for f, far in enumerate(STRIDE, 2)]


def still(*moves):
    return [(ticks, p, 0, None) for ticks, p in moves]


def glides(v0, v1, *moves):
    """the ice carries him: from v0 to v1 cells a tick over these drawings"""
    n, t, out = sum(m[0] for m in moves), 0, []
    for ticks, p, *what in moves:
        v = v0 + (v1 - v0) * (t + ticks / 2) / n
        out.append((ticks, p, v * ticks, *(what or [None])))
        t += ticks
    return out


def creeps(steps):
    """a push with one foot, and the ice does the rest"""
    return [k for i in range(steps) for k in ((1, SHUFFLE[i % 2 * 2], 1.5, None), (3, SHUFFLE[i % 2 * 2 + 1], 5.5, None))]


def hops(ahead, lands, lean=(0, 0, 0)):
    """up and down again, and so many cells further. The last drawing: just down. lean: out of a run his body is still ahead"""
    share = ahead / 7
    return [(1, moved(STRETCH, lean[0]), share, None), (1, moved(RISE, lean[1]), share, None), (1, moved(UP, lean[2]), share, None), (2, UP, 2 * share, None), (1, FALL, share, None), (1, LAND, share, lands)]


FEELS = still((1, TOE), (1, TAP), (1, TOE), (3, TAP), (1, PEERS))
CAUGHT = eyes(LOW, WIDE)               # and he stands there, knees out
SLIP = (
    still((1, IDLE), (6, PEERS), (5, IDLE), (1, BLINK), (2, IDLE), (4, READY))
    + [(1, p, far, None) for p, far in RUN] + hops(23, SPLASH, (3, 2, 1))
    + glides(2.5, 2, (1, LOW), (1, STANDS), (5, SKATER))
    + glides(1.3, 1.2, *[(1, RUNS_ON_THE_SPOT[i % 4]) for i in range(6)])
    + glides(1.3, 1.2, (1, TIPS), (1, moved(FLIES, -2, 3)), (3, moved(FLIES, -2, 5)), (1, moved(FLIES, -1, 2)), (1, SITS_DOWN, SPLASH), (1, moved(sits(2, WIDER, 0, (-2, -2)), up=1)), (2, sits(2)))
    + glides(1.2, .1, *[(t, sits(w)) for w, t in zip((1, 0, 7, 6, 5, 4, 3, 2, 1), (1, 1, 1, 1, 1, 1, 2, 2, 2))])
    + still((10, sits(0, OPEN)), (1, sits(0, SHUT)), (4, sits(0, OPEN)), (7, GLAD), (1, DUCK))
    + hops(22, THUD) + still((1, LOW), (1, STANDS), (4, IDLE)))
SPLITS = (
    still((3, IDLE), (5, PEERS)) + FEELS + still((5, IDLE), (1, BLINK), (2, IDLE))
    + creeps(4) + glides(2, .6, (2, WOBBLE[0]), (2, WOBBLE[1]), (1, WOBBLE[0]), (1, WOBBLE[1]), (1, LOW)) + still((5, CAUGHT))
    + creeps(3) + still((3, IDLE), (1, DUCK))
    + still((5, CHEERS), (2, SINKS[0]), (2, SINKS[1]), (1, SINKS[2]), (1, SINKS[3])) + [(5, SINKS[4], 0, SPLASH)]
    + still((7, SPLIT), (1, eyes(SPLIT, SHUT)), (3, SPLIT), (7, ARMS_DOWN), (1, ARMS_DOWN_BLINK), (3, ARMS_DOWN), (1, PULLS_IN), (2, DUCK), (1, STANDS), (4, CAUGHT))
    + creeps(2) + walk(2) + still((5, IDLE), (1, BLINK), (2, IDLE)))
CREEP_ON = still((2, IDLE), (4, PEERS)) + FEELS[2:] + still((3, IDLE)) + creeps(3) + glides(1.6, .6, (2, WOBBLE[0]), (1, WOBBLE[1]), (1, LOW)) + still((2, CAUGHT))
CREEP_ALONG = creeps(2)                   # as long as there is ice
CREEP_OFF = still((2, IDLE), (5, PLEASED), (1, IDLE))

# ---- Up again, because he is needed. Each way ends with him on his feet
UPS = dict(
    behind=still((1, sits(4)), (1, sits(3)), (1, sits(2)), (1, sits(1)), (1, PULLS_IN), (1, DUCK), (1, STANDS)),
    left=still((1, sits(7)), (1, PULLS_IN), (1, DUCK), (1, STANDS)),
    catches=glides(1.2, .2, (1, CAUGHT), (1, STANDS)),
    stops=[(1, over(LAND, 3), 4, THUD)] + still((1, over(LOW, 2)), (1, over(STANDS, 1)), (1, STANDS)),       # in his run: down on both feet, and his body comes after,
    halts=[(1, over(LAND, 1), 2, THUD)] + still((1, LOW), (1, STANDS)),         # and in its first steps
    stands=still((1, IDLE)))

RUNS = [p for p, _ in RUN]


def way_up(pose, on_snow=False):
    """from this drawing: (the way, the key of it he begins with), or None: he can't stop in it, his feet are off the ground. on_snow: nothing carries him there"""
    for way in range(8):
        if pose in (sits(way), sits(way, OPEN), sits(way, SHUT)):
            return {5: ("behind", 0), 4: ("behind", 1), 3: ("behind", 2), 2: ("behind", 3), 6: ("left", 0), 7: ("left", 1)}.get(way, ("behind", 4))
    if pose in (GLAD, SPLIT, ARMS_DOWN, ARMS_DOWN_BLINK, eyes(SPLIT, SHUT), *SINKS[2:]):
        return "behind", 4
    if pose == SITS_DOWN:
        return "behind", 2
    if pose == PULLS_IN:
        return "behind", 5
    if pose in RUNS:
        return "stops" if RUNS.index(pose) > 3 else "halts", 0
    if on_snow and pose == LOW:
        return "halts", 1
    if pose in (SKATER, LOW, *SINKS[:2], *WOBBLE, *RUNS_ON_THE_SPOT):
        return "catches", 0
    if pose in (IDLE, BLINK, PEERS, TOE, TAP, READY, CAUGHT, CHEERS, STANDS, DUCK, PLEASED, *SHUFFLE, *WALK):
        return "stands", 0
    return None


def once(poses):
    out = []
    for p in poses:
        if p not in out:
            out.append(p)
    return out


POSES = once(k[1] for k in SLIP + SPLITS + CREEP_ON + CREEP_ALONG + CREEP_OFF + [k for way in UPS.values() for k in way])


def scene(key, _):
    """for look.py"""
    from flat import HIM
    return {at: HIM[c] for at, c in key[1].items()}


SCENES = {"slip": (SLIP, 0), "splits": (SPLITS, 0), "creep": (CREEP_ON + CREEP_ALONG * 3 + CREEP_OFF, 0), "ups": ([k for way in UPS.values() for k in way], 0)}
