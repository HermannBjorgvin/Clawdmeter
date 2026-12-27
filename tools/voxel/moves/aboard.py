"""He goes aboard his ship and ashore again: ABOARD and ASHORE.

The sea goes ashore with him. That is the whole story: he hops into his boat, it rocks, and he sways with it. On the way
back he hops onto the jetty, which stands as firm as a jetty stands, and goes on swaying in time with the boat behind
him, until it lies still.

The boat has no sail when he isn't there: he has that behind his back, as Anthropic drew it. He gets it out, plants the
mast, and from the next drawing on it is the official sailing scene (ac0fa108.gif, 14 to 24: his loop at sea). After
that he puts it away again.

The jetty is that of the film. In the world he leaves from the right end of one quay and comes ashore at the left end of
another (world_port.c).

A Key says where everything is, in cells as in the official drawing 13. him: his pose, at: cells he is right of the
boat's middle, up: over the ground; boat: (cells right, cells lower, how far its bow is up); sea: whose water it is;
jetty: (from, to), its deck; view: cells the picture is moved to the right; theirs: an official drawing, as it is."""
from collections import Counter, namedtuple

from stage import GROUND, HIM, H, W, mirrored, moved, official, pose, theirs as drawn_by_them

SCENE = "sailing scene"
WOOD, WOOD_DARK, WOOD_LIGHT, WATER = (148, 93, 24), (98, 56, 8), (189, 133, 49), (115, 165, 222)
IDLE = official("walking", 0)
WALK = [official("walking", i) for i in range(7)]
STRIDE = (1, 2, 1, 1, 2)               # so many cells he is further when each of the drawings 2 to 6 of his walk appears: his front foot stands still
LAND, LAND2, LAND3 = [official("jumping", i) for i in (9, 10, 11)]
BLINK = official("dancing", 1)
DECK, FLOOR = 7, 4                     # so high he stands on the jetty, and in the boat
FAR = 200


# ---- What Anthropic has drawn: the boat, its water, his sail

def theirs(i):
    return drawn_by_them(SCENE, i)


def rim(cells):
    """row and first column of the long light board along the boat"""
    return next((y, xs[0]) for y in range(H) for xs in [[x for x in range(W) if cells.get((x, y)) == WOOD_LIGHT]] if len(xs) >= 20)


def boat():
    """all of it, as it lies in drawing 13: what the water hides in one drawing another one shows"""
    y0, x0 = rim(theirs(13))
    seen = {}
    for i in range(12, 28):
        y1, x1 = rim(theirs(i))
        for (x, y), c in theirs(i).items():
            at = x - x1 + x0, y - y1 + y0
            if c in (WOOD, WOOD_DARK, WOOD_LIGHT) and at[1] >= y0 - 3 and not (at[1] < y0 - 1 and 38 <= at[0] <= 41):      # without the mast
                seen.setdefault(at, Counter())[c] += 1
    return {at: c.most_common(1)[0][0] for at, c in seen.items() if sum(c.values()) > 2}


BOAT = boat()


def rocked(right, lower, bow):
    """the boat moved, and its bow up (1, 2) or its stern (-1, -2): one half of it is a row higher, as his head when he
    leans, and at 2 the end of that half another one. Nothing goes down, or the water would run in"""
    def up(x):
        out = (x - 28) * ((bow > 0) - (bow < 0))
        return (out > 0) + (out > 11 and abs(bow) == 2)
    return {(x + right, y + lower - up(x)): c for (x, y), c in BOAT.items()}


def water(i):
    return {at: c for at, c in theirs(i).items() if c == WATER}


def with_sail(i):
    """him and what he has in his hand"""
    him = official(SCENE, i)
    return {at: him[at] if c in HIM.values() else c for at, c in theirs(i).items()}


def both_sides(p):
    """he is the same on both sides: the left one, twice"""
    return {at: c for (x, y), c in p.items() if x <= 26 for at in ((x, y), (53 - x, y))}


def feet_down(p):
    return moved(p, up=max(y for _, y in p) - GROUND)


SAIL = [with_sail(i) for i in range(8)]


def slides_out(i, by):
    """he as in drawing i, and from behind him comes the sail of drawing 3: so many cells of it are still to come"""
    him, lower = SAIL[i], min(y for _, y in SAIL[i]) - min(y for _, y in SAIL[0])
    sail = {(x - by, y + lower): c for (x, y), c in SAIL[3].items() if c not in HIM}
    return {**sail, **him}


PEEPS, HALF_OUT = slides_out(2, 6), slides_out(1, 3)
UP, OUT, HIGH, DOWN = [feet_down(both_sides({at: c for at, c in official(SCENE, i).items() if theirs(i)[at] in HIM.values()})) for i in (27, 28, 29, 32)]

# ---- Him, new

DUCK = pose("""
........oooooooooooooooo........
........oooooooooooooooo........
........oooooooooooooooo........
........oooooooooooooooo........
........oooooooooooooooo........
........oo##oooooooo##oo........
....oooooo##oooooooo##oooooo....
....oooooooooooooooooooooooo....
....oooooooooooooooooooooooo....
....oooooooooooooooooooooooo....
........oooooooooooooooo........
........oooooooooooooooo........
........oo..oo....oo..oo........
........oo..oo....oo..oo........
""")
SWAY = pose("""
..............oooooooo..........
......oooooooooooooooo..........
......oooooooooooo##oo..........
......oo##oooooooo##oo..........
......oo##oooooooooooooooo......
......oooooooooooooooooooo......
......oooooooooooooooooooo......
..oooooooooooooooooooooooo......
..oooooooooooooooooooo..........
..oooooooooooooooooooo..........
..oooooooooooooooooooo..........
......oooooooooooooooo..........
......oooooooooooooooo..........
......oo..oo....oo..oo..........
.......oo..oo....oo..oo.........
........oo..oo....oo..oo........
........oo..oo....oo..oo........
""")                                   # to the left, over feet that stand still: his legs as in the official drawing 6
SWAY_BACK = mirrored(SWAY)
LEAN = pose("""
...............oooooooo.........
.......oooooooooooooooo.........
.......oooooooooooo##oo.........
.......oo##oooooooo##oo.........
.......oo##oooooooooooooooo.....
.......oooooooooooooooooooo.....
...oooooooooooooooooooooooo.....
...oooooooooooooooooooooooo.....
...oooooooooooooooooooo.........
...oooooooooooooooooooo.........
........oooooooooooooooo........
........oooooooooooooooo........
........oooooooooooooooo........
........oo..oo....oo..oo........
........oo..oo....oo..oo........
........oo..oo....oo..oo........
........oo..oo....oo..oo........
""")                                   # his right side of the picture is up. As he leans in the official drawing 5
LEAN_BACK = mirrored(LEAN)

# ---- The jetty


def jetty(from_, to):
    c = {}
    for x in range(max(from_, -FAR), min(to, FAR) + 1):
        k = (x - (to if from_ < -FAR // 2 else from_)) % 12
        c[x, GROUND - DECK + 1] = WOOD_LIGHT
        c[x, GROUND - DECK + 2] = WOOD_DARK
        if k in (9, 10) if from_ < -FAR // 2 else k in (1, 2):
            for y in range(GROUND - DECK + 3, GROUND):
                c[x, y] = WOOD if k in (1, 9) else WOOD_DARK
    for x in range(max(from_, -FAR) - 5, min(to, FAR) + 6):
        c[x, GROUND] = WATER
    return c


# ---- What he does

Key = namedtuple("Key", "ticks him at up boat sea jetty view theirs", defaults=(None, 0, 0, (0, -1, 0), 14, None, 0, None))


def scene(key, _=0):
    cells = {}

    def put(part, dx=0, up=0):
        for (x, y), c in part.items():
            cells[x + dx + key.view, y - up] = HIM.get(c, c) if isinstance(c, str) else c

    if key.jetty:
        put(jetty(*key.jetty))
    if key.theirs is not None:
        put(theirs(key.theirs))
        return cells
    if key.him:
        put(key.him, key.at, key.up)
    put(rocked(*key.boat))
    put(water(key.sea), key.boat[0])
    return {at: c for at, c in cells.items() if at[1] <= GROUND}


LEFT_END = 11                          # the boat lies against the jetty with its stern: he leaves from here
RIGHT_END = 45                         # and with its bow when he comes back
FROM, TO = LEFT_END - 37, RIGHT_END - 16      # he, in the middle of a jetty that is 20 wide
HERE, THERE = (-FAR, LEFT_END), (RIGHT_END, FAR)
ASIDE = 11                             # the picture shows him and the boat


def comes():
    keys, at = [Key(4, jetty=HERE, view=ASIDE)], FROM - 28
    for _ in range(4):
        for f, far in enumerate(STRIDE, 2):
            at += far
            keys.append(Key(1, WALK[f], at, DECK, jetty=HERE, view=ASIDE))
    return keys


def on_jetty(ticks, him, **more):
    return Key(ticks, him, FROM, DECK, jetty=HERE, view=ASIDE, **more)


def in_boat(ticks, him, lower=-1, bow=0, sea=14):
    return Key(ticks, him, 0, FLOOR - lower, (0, lower, bow), sea, HERE)


COMES = comes()
HOPS_IN = [on_jetty(4, IDLE), on_jetty(2, DUCK)] + [
    Key(1, p, at, up, jetty=HERE, view=view) for p, at, up, view in (
        (UP, -21, 10, 10), (OUT, -16, 14, 8), (OUT, -11, 16, 6), (HIGH, -7, 16, 4), (HIGH, -3, 13, 2), (HIGH, 0, 9, 0))]
ROCKS = [in_boat(1, LAND, 0, 0, 22), in_boat(1, LAND2, 0, -1, 22), in_boat(1, LAND3, -1, 0, 23),
         in_boat(3, SWAY, -1, 2, 23), in_boat(1, IDLE, -1, 0, 24), in_boat(3, SWAY_BACK, -1, -2, 24), in_boat(1, IDLE, -1, 0, 25), in_boat(2, LEAN, -1, 1, 25)]
SETS_SAIL = [in_boat(t, p) for p, t in ((SAIL[0], 3), (SAIL[1], 1), (SAIL[2], 2), (PEEPS, 1), (HALF_OUT, 1), (SAIL[3], 2), (SAIL[4], 2), (SAIL[5], 5), (SAIL[6], 2), (SAIL[7], 2))]
SAILS = [Key(t, jetty=(-FAR, LEFT_END - far), theirs=i) for i, t, far in ((14, 2, 1), (15, 2, 4), (16, 2, 9), (17, 2, 16), (18, 2, 24), (19, 2, 32), (20, 2, 40))]
ABOARD = COMES + HOPS_IN + ROCKS + SETS_SAIL + SAILS


def in_port(ticks, him, lower=-1, bow=0, sea=24):
    return Key(ticks, him, 0, FLOOR - lower, (0, lower, bow), sea, THERE)


def ashore(ticks, him, bow=0, sea=24, lower=-1):
    return Key(ticks, him, TO, DECK, (0, lower, bow), sea, THERE, -12)


LANDS = [Key(2, jetty=(RIGHT_END + far, FAR), theirs=i) for i, far in ((19, 34), (20, 24), (21, 15), (22, 8), (23, 3), (24, 0))]
STOWS_IT = [in_port(t, p) for p, t in ((SAIL[7], 2), (SAIL[5], 2), (SAIL[4], 2), (SAIL[3], 2), (HALF_OUT, 1), (PEEPS, 1), (SAIL[2], 2), (SAIL[0], 2))]
HOPS_OUT = [in_port(2, DUCK, 0)] + [
    Key(1, p, at, up, (0, lower, bow), sea, THERE, view) for p, at, up, lower, bow, sea, view in (
        (UP, 4, 9, 0, 0, 22, -1), (OUT, 10, 14, 0, -1, 22, -3), (OUT, 15, 17, -1, 0, 23, -5), (HIGH, 20, 17, -1, 1, 23, -8), (HIGH, 25, 14, -1, 2, 24, -10), (HIGH, 28, 10, -1, 1, 24, -12))]
SWAYS = [ashore(1, LAND), ashore(1, LAND2, -1), ashore(1, LAND3, -1),
         ashore(3, SWAY, 2, 22), ashore(1, IDLE, 0, 22), ashore(3, SWAY_BACK, -2, 23), ashore(1, IDLE, 0, 23), ashore(3, SWAY, 2, 22),
         ashore(1, IDLE, 0, 22), ashore(3, LEAN_BACK, -1, 23), ashore(1, IDLE, 0, 24), ashore(2, LEAN, 1, 24)]
STANDS = [ashore(3, IDLE), ashore(1, BLINK), ashore(6, IDLE)]
ASHORE = LANDS + STOWS_IT + HOPS_OUT + SWAYS + STANDS
SCENES = {"aboard": (ABOARD, 0), "ashore": (ASHORE, 0)}
BESIDE = (("ac0fa108", "aboard"), ("Clawd-Skateboard", "ashore"))

# ---- The same in the world (acts.py, world_voyage.c). There the jetty, the water and the boat are the world's, the boat
# with a drawing of its own for each way it can lie. Him it has as he is here, so high over the row his boat's keel is on.

BOATS = [0, 1, 2, -1, -2]              # how far its bow is up, in the order of its drawings
BOAT_DRAWINGS = [moved(rocked(0, -1, bow), 0) for bow in BOATS]
# He is needed before he has put to sea: he puts his sail away, and back onto the jetty.
HOPS_BACK = [in_boat(2, DUCK, 0)] + [
    Key(1, p, at, up, (0, lower, bow), sea, HERE) for p, at, up, lower, bow, sea in (
        (UP, -3, 9, 0, 0, 22), (OUT, -8, 14, 0, 1, 22), (OUT, -13, 17, -1, 0, 23), (HIGH, -17, 17, -1, -1, 23), (HIGH, -21, 14, -1, -2, 24), (HIGH, -25, 10, -1, -1, 24))] + [
    Key(1, LAND, FROM, DECK, (0, -1, 0), 24, HERE), Key(1, LAND2, FROM, DECK, (0, -1, 1), 24, HERE), Key(1, LAND3, FROM, DECK, (0, -1, 0), 24, HERE)]
PUTS_IT_AWAY = [in_boat(1, p) for p in (SAIL[5], SAIL[4], SAIL[3], HALF_OUT, PEEPS, SAIL[2], SAIL[0])]
# He is needed out at sea: he puts his sail away while the boat still runs on, and when that is done he gets it out again.
HEAVES_TO = [in_boat(2, SAIL[7])] + PUTS_IT_AWAY
POSES = []
# He is needed: from each of his drawings in the boat he goes on with this one of the way back, PUTS_IT_AWAY + HOPS_BACK.
WAYS_BACK = [(SAIL[7], 0), (SAIL[6], 0), (SAIL[5], 0), (SAIL[4], 1), (SAIL[3], 2), (HALF_OUT, 3), (PEEPS, 4), (SAIL[2], 5), (SAIL[1], 5)] + [
    (p, len(PUTS_IT_AWAY)) for p in (SAIL[0], IDLE, LAND3, LEAN)]


def poses_of(keys):
    """(ticks, number of his drawing, cells on to the next one, (how far the bow is up, how much lower the boat lies), the
    way back from there: which of its drawings, 1 the first, 0 none) for each key"""
    out = []
    for i, k in enumerate(keys):
        p = moved(k.him, up=k.up)
        if p not in POSES:
            POSES.append(p)
        back = next((n + 1 for him, n in WAYS_BACK if him is k.him), 0) if k.at in (0, TO) else 0
        out.append((k.ticks, POSES.index(p), (keys[i + 1].at if i + 1 < len(keys) else k.at) - k.at, (k.boat[2], k.boat[1] + 1), back))
    return out


IN, BACK, OUT_OF_IT, ON_IT, HEAVES, SETS = [poses_of(k) for k in (HOPS_IN[1:] + ROCKS + SETS_SAIL, PUTS_IT_AWAY + HOPS_BACK, STOWS_IT + HOPS_OUT + SWAYS[:3], SWAYS[3:] + STANDS, HEAVES_TO, SETS_SAIL)]
