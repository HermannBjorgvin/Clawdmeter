"""Of an evening he sits at his abacus, before there are laptops: FINDS and DOZES (world_his_room.c).

FINDS: as he pulls it out from behind his back a bead comes off and rolls between his feet. He counts, one two three, one two
three, one two ... and pushes at nothing. He looks for it everywhere, hops up to look behind the frame, to the side, on the
ceiling. We have seen it all the time. Then he looks down.

DOZES: he counts, slower and slower, as one counts sheep, and falls asleep with one bead to go. His head sinks against the
frame, the last bead runs home by itself, and he starts up: it's done. In three parts, NODS_OFF, BREATH and WAKES: he can
sleep as long as he is let, and if that is long, one of the STIRS comes now and then.

AWAYS is how he gets away from it when he is needed in the middle of it.

What Anthropic drew is his evening at the laptop: how he feels for it behind his back, sets it down, crouches before it and
puts it away again. Those are their drawings, with an abacus in place of the laptop, and the crouch is the one of all others.

The abacus is no part of his drawings but a thing of its own beside him, and so is the bead: each has its few drawings
(THINGS), and a key says where they are. It is as deep as THICK says, and he is as deep as ever.

A key is Key(ticks, him, what happens, the abacus, the bead, the way out): ticks of 1/12 s. His feet stand from the moment he
crouches until he puts it away."""
from collections import namedtuple

from slip import HAPPY, OPEN, SHUT, WIDE, WIDER, WIDEST, eye, eyes, once
from stage import EYE, HIM, ORANGE, SHADE, moved, theirs

THUD = "THUD"

# ---- The abacus: three rods in a frame with a board behind, and three beads on each. They wait at the left, by his hand, and he
# pushes them over to the right one by one. On a rod there is room for one bead more
WOOD, WOOD_DARK, BOARD, ROD = (156, 108, 66), (112, 76, 46), (58, 42, 36), (176, 160, 132)
BEADS = [((230, 206, 158), (206, 178, 126), (166, 136, 88)), ((214, 160, 74), (186, 132, 54), (142, 98, 38)), ((150, 255, 236), (52, 224, 204), (18, 160, 152))]          # the last is the one it is about: nothing in his rooms is like it
THICK = 1                              # as his arm
AT, TOP, ACROSS, HIGH = 41, 24, 14, 13      # where it stands: its left post, its upper bar
IN0, IN1 = AT + 1, AT + ACROSS - 2     # between the posts
FULL, LESS = (3, 3, 3), (3, 3, 2)
NONE_YET = 0, 0, 0


def bead(x, y, rod):
    """three cells wide and high, lit from the upper left"""
    return {(x + u, y + v): BEADS[rod][0 if u + v < 2 else 1 if u + v == 2 else 2] for u in range(3) for v in range(3)}


def rod_y(rod):
    return TOP + 1 + 4 * rod


def waits(have, over):
    """x of the beads that are still at the left"""
    return [IN0 + 3 * i for i in range(have - over)]


def counted(over):
    return [IN1 - 2 - 3 * i for i in range(over)]


def abacus(over=NONE_YET, have=FULL, slides=None, jolt=0):
    """over: so many beads of each rod he has counted. slides: (rod, x) of one on its way. jolt: those that wait are so far from their end"""
    p = {(x, y): BOARD for x in range(AT, AT + ACROSS) for y in range(TOP, TOP + HIGH)}
    for rod in range(3):
        y, on_its_way = rod_y(rod), bool(slides) and slides[0] == rod
        p.update({(x, y + 1): ROD for x in range(IN0, IN1 + 1)})
        for x in [at + jolt for at in waits(have[rod] - on_its_way, over[rod])] + counted(over[rod]) + ([slides[1]] if on_its_way else []):
            p.update(bead(x, y, rod))
    p.update({(x, y): c for x in range(AT, AT + ACROSS) for y, c in ((TOP, WOOD), (TOP + HIGH - 1, WOOD_DARK))})
    p.update({(x, y): c for y in range(TOP, TOP + HIGH) for x, c in ((AT, WOOD), (AT + ACROSS - 1, WOOD_DARK))})
    return p


def leaning(p, by):
    """the frame out of the upright: its foot so many cells further to the left. Further to the right than this there is no room in a drawing"""
    return {(x - by + round(by * (TOP + HIGH - 1 - y) / (HIGH - 1)), y): c for (x, y), c in p.items()}


EDGE_ON = {(AT + u, TOP + v): WOOD if u == 0 or v in (0, HIGH - 1) else BEADS[(v - 1) // 4][u - 1] if v % 4 else BOARD for v in range(HIGH) for u in range(3)}      # so it comes from behind his back, and goes there
LOST = 27, 34                          # there the bead lies, between his feet
LOOSE = bead(*LOST, 2)
GLINTS = {**LOOSE, (LOST[0], LOST[1]): (255, 255, 255), (LOST[0] + 1, LOST[1]): (255, 255, 255), (LOST[0], LOST[1] + 1): (255, 255, 255)}


# ---- Anthropic's evening at the laptop, without it
def his(i):
    """a drawing of theirs, his own colours only"""
    letters = {ORANGE: "o", SHADE: "s", EYE: "#"}
    return {at: letters[c] for at, c in theirs("laptop", i).items() if c in letters}


IDLE, FEELS_IT, FEELS_MORE, HAS_IT, SHOWS, SWINGS, SETS, LOOKS, HOP, DOWN = [his(i) for i in (0, 1, 2, 5, 6, 7, 8, 9, 10, 11)]
TURNS_AWAY, TUCKS, TUCKED, TUCKED_MORE, STANDS = [his(i) for i in (17, 18, 19, 20, 21)]


HOPS_UP = eyes(HOP, WIDE)
OVER_IT = moved(eyes(HOP, WIDE, 2), up=4), moved(eyes(HOP, WIDE, 2), up=5)            # up in the air he looks down behind the frame

# ---- New: the same crouch with another arm, other eyes, turned to us or the other way. Its feet are those of Laptop 12
KNEES = {34: ((21, 22), (25, 26), (31, 32), (35, 36)), 35: ((20, 21, 22), (24, 25, 26), (30, 31, 32), (34, 35, 36)), 36: ((20, 21), (24, 25), (30, 31), (34, 35))}


def reach(rod, tip):
    """his right hand at this rod, and one finger along it as far as tip: at the top one on top of his hand (Pointing 14), at the lowest at the bottom of it"""
    y = rod_y(rod) + 1
    return {**{(x, v): "o" for x in range(37, 41) for v in range(y - rod - 1, y - rod + 3)}, **{(x, y): "o" for x in range(41, tip + 1)}}


def arm(top, x=37, wide=4):
    return {(u, v): "o" for u in range(x, x + wide) for v in range(top, top + 4)}


RAISED = {(x, y): "o" for x in range(31, 35) for y in range(19, 23)}                 # a hand on his head, as in Pointing 2
RAISED_BOTH = {**RAISED, **{(x - 8, y): "o" for x, y in RAISED}}
SPREAD = {**{(x, y): "o" for x in range(35, 39) for y in range(21, 25)}, **{(x, y): "o" for x in range(19, 23) for y in range(21, 25)}}      # out at his corners, as in Pointing 1


def crouch(side=4, look=2, down=0, kind=OPEN, hands=None, up=0, over=0, lean=0, left=None, flat=False):
    """side: 4, he has turned to it, 0 he faces us, -4 he looks the other way. look: his eyes, 0 in the middle of his face as he
    looks at us. hands: cells of his right arm. up: his body so much higher than in the crouch, over: so much to the right, over
    feet that stand. flat: so low that the leg he leaves behind lies on the floor. lean: 1 the right half of his head is a row higher, -1 the left. left: how far down his left arm is, when he shows it"""
    p, x0, top = {}, 21 + over, 23 - up
    for i in range(4):                 # from his feet, which stand, up to his body, wherever that is
        c = "s" if side > 0 and i == 0 or side < 0 and i == 3 else "o"
        hips = top + 11
        for v in range(hips, 37):
            leg = KNEES[max(v, 34)][i]
            here, below = (round(over * (37 - r) / (37 - hips)) if hips < 37 else 0 for r in (v, min(v + 1, 36)))
            if v == 36:
                here = 0
            xs = range(min(leg) + min(here, below), max(leg) + here + 1)
            if flat:
                foot = KNEES[36][i]
                xs = range(foot[0], foot[1] + 1 + (over if i == 0 else over == 3)) if v == 36 else range(foot[0] + over, foot[1] + over + 1)
            for x in xs:
                p[x, v] = c
    for v in range(top - (1 if lean else 0), top + 11):
        for u in range(16):
            if v < top and (u < 7 if lean > 0 else u > 8):
                continue
            p[x0 + u, v] = "s" if u < side or u >= 16 + side else "o"
    for i in range(2):
        raised = 1 if lean and (i == 1) == (lean > 0) else 0
        at = x0 + (2, 12)[i] + look
        p.update(eye(min(at, x0 + (13 if kind == SHUT else 14)), top + 2 + down - raised, kind, i))
    if left is not None:
        p.update({(x0 - 4 + u, top + 4 + left + v): "s" if side > 0 else "o" for u in range(4) for v in range(4)})
    if hands:
        p.update({(x + over, y - up): c for (x, y), c in hands.items()} if hands in (RAISED, RAISED_BOTH, SPREAD) else {(x + over if x < 41 else x, y): c for (x, y), c in hands.items()})
    return p


# ---- What he does
Key = namedtuple("Key", "ticks him what thing bead out")
BEHIND, BEFORE = 1, 2                  # him: where the bead is
AIR = "air"                            # there is no way out: something is in the air


def k(ticks, him, thing=None, dx=0, up=0, bead=None, what=None, out=None):
    """thing: a drawing of the abacus, so far from where it stands. bead: (x, y, BEHIND or BEFORE, its drawing). out: one of AWAYS, None: the one that goes with it"""
    if out is None:
        out = "scoops" if bead and bead[2] == BEHIND else "puts" if thing else AIR
    return Key(ticks, him, what, (thing, dx, up) if thing else None, bead, out)


LIES = *LOST, BEHIND, LOOSE
SHINES = *LOST, BEHIND, GLINTS


def there(ticks, him, thing, bead=LIES, **more):
    """the bead lies there meanwhile"""
    return k(ticks, him, thing, bead=bead, **more)


def takes_it_out(have, falls=()):
    """falls: where the bead is that comes off, drawing by drawing"""
    at = [(*xy, BEFORE, LOOSE) for xy in falls] + ([LIES] if falls else [None]) * 12
    stands, swung = abacus(have=have), leaning(abacus(have, have), 3)
    return [k(4, IDLE, out="stands"), k(1, FEELS_IT, out="stands"), k(1, FEELS_MORE, out="stands"), k(1, FEELS_IT, out="stands"), k(2, FEELS_MORE, out="stands"),
            k(1, HAS_IT, EDGE_ON, -5, 15, at[0], out=AIR), k(1, SHOWS, abacus(have=have, jolt=2), -7, 17, at[1], out=AIR), *(k(1, SHOWS, stands, -7, 17, at[i], out=AIR) for i in (2, 3, 4)),
            k(1, SWINGS, swung, -1, 6, at[5], out=AIR), k(1, SETS, abacus(have=have, jolt=1), bead=at[6], what=THUD, out=AIR), k(2, SETS, stands, bead=at[7], out=AIR), k(4, LOOKS, stands, bead=at[8]),
            k(1, HOP, stands, bead=at[9], out=AIR), k(1, DOWN, stands, bead=at[10], what=THUD)]


REST = arm(29)                         # his hand on the floor before it


def counts(rod, over, have, ticks, kinds=(OPEN,) * 3, upto=None, bead=None):
    """over: what is done already. ticks: for each bead before he pushes it and when it is there"""
    out, over = [], list(over)
    for i in range(have[rod] if upto is None else upto):
        begins, ends = waits(have[rod], i)[-1], counted(i + 1)[-1]
        half = (begins + ends) // 2
        t0, t1 = ticks[i] if isinstance(ticks, list) else ticks
        over[rod] = i
        out.append(k(t0, crouch(hands=reach(rod, begins - 1), kind=kinds[i]), abacus(over, have), bead=bead))
        out.append(k(1, crouch(hands=reach(rod, half - 1), kind=kinds[i]), abacus(over, have, (rod, half)), bead=bead))
        over[rod] = i + 1
        out.append(k(t1, crouch(hands=reach(rod, ends - 1), kind=kinds[i]), abacus(over, have), bead=bead))
    return out


def puts_it_away(have=FULL):
    """as he tips it all of the beads run to one side"""
    return [k(1, TURNS_AWAY, leaning(abacus(have, have), 3), -1, 3, out=AIR), k(1, TUCKS, EDGE_ON, -5, 2, out=AIR), k(2, TUCKED), k(1, TUCKED_MORE), k(1, STANDS)]


# ---- FINDS
_a, _after = abacus(LESS, LESS), abacus(FULL)
GAP = counted(3)[-1] + 2               # so far his finger goes in it, until it is at the next bead
_shut, _faces = crouch(0, 0, kind=SHUT, hands=REST, left=2), crouch(0, 0, hands=REST, left=2)
_pokes = [crouch(hands=reach(2, tip), kind=WIDE) for tip in (GAP - 3, GAP)]
FINDS = (
    takes_it_out(LESS, [(37, 21), (39, 26), (39, 31), (38, 34), (36, 31), (33, 34), (31, 34), (29, 34)])
    + [there(2, crouch(hands=REST), abacus(have=LESS))]
    + counts(0, NONE_YET, LESS, [(2, 1), (1, 1), (1, 2)], bead=LIES)
    + counts(1, (3, 0, 0), LESS, [(1, 1), (1, 1), (1, 2)], bead=LIES)
    + counts(2, (3, 3, 0), LESS, [(1, 1), (1, 2)], bead=LIES)
    # one more, and there is none: his finger is in the gap
    + [there(1, crouch(hands=reach(2, IN0 - 1)), _a), there(1, crouch(hands=reach(2, GAP - 3)), _a), there(2, crouch(hands=reach(2, GAP)), _a), there(6, _pokes[1], _a)]
    + [there(1, _pokes[0], _a), there(1, _pokes[1], _a), there(1, _pokes[0], _a), there(4, _pokes[1], _a)]
    + [there(1, _shut, _a), there(7, _faces, _a)]
    # behind the frame, to the other side, on the ceiling
    + [there(1, _shut, _a), there(1, DOWN, _a)]
    + [there(1, HOPS_UP, _a), there(3, OVER_IT[0], _a, out=AIR), there(1, HOPS_UP, _a), there(1, DOWN, _a, what=THUD),
       there(1, HOPS_UP, _a), there(3, OVER_IT[1], _a, out=AIR), there(1, HOPS_UP, _a), there(1, DOWN, _a, what=THUD)]
    + [there(1, _shut, _a), there(6, crouch(-4, -2, 0, WIDE, left=0), _a)]
    + [there(1, _shut, _a), there(4, crouch(0, 0, -1, hands=REST, left=1, up=1), _a), there(1, crouch(0, 0, -1, hands=REST, left=1, up=1), _a, SHINES), there(2, crouch(0, 0, -1, hands=REST, left=1, up=1), _a)]
    # he looks at you, and then down
    + [there(1, crouch(0, 0, 1, SHUT, hands=REST, left=2), _a), there(6, _faces, _a), there(4, crouch(0, 0, 4, hands=REST, left=2), _a),
       there(4, crouch(0, 0, 0, WIDER, hands=REST, left=1, up=1), _a), there(2, crouch(0, 0, 4, hands=REST, left=2), _a)]
    # there it is
    + [there(1, crouch(0, 0, 4, hands=arm(30), left=3, up=-1), _a, out="puts"), there(2, crouch(0, 0, 4, SHUT, hands=arm(31), left=4, up=-2), _a, out="puts"), k(8, moved(eyes(SHOWS, HAPPY), 1), _a, bead=(37, 20, BEFORE, LOOSE), out="pushes")]
    + [k(1, HOP, _a, bead=(34, 17, BEFORE, LOOSE), out=AIR), k(1, DOWN, _a, bead=(38, 30, BEFORE, LOOSE), what=THUD, out="puts")]
    + [k(2, crouch(hands=reach(2, IN0 - 1)), abacus(LESS, slides=(2, IN0))), k(1, crouch(hands=reach(2, IN0 + 1)), abacus(LESS, slides=(2, IN0 + 2))), k(5, crouch(hands=reach(2, IN0 + 2)), _after)]
    + [k(1, crouch(0, 0, kind=SHUT, hands=REST, left=1), _after), k(7, crouch(0, 0, 0, HAPPY, up=1, hands=RAISED_BOTH), _after)]
    + [k(2, crouch(hands=REST), _after)]
    + puts_it_away() + [k(4, IDLE, out=AIR)])

# ---- DOZES
_two, _b = abacus((3, 3, 0)), abacus((3, 3, 2))


def sleeps(ticks, over, down, frame=_b, tips=0):
    """he has sunk so far to the frame, and to the floor. tips: so far he pushes its top over"""
    return k(ticks, crouch(kind=SHUT, down=1, lean=-1, over=over, up=-down, hands=arm(27), flat=down > 0), leaning(frame, tips), tips, out="starts")


def starts(up, kind):
    """off the ground"""
    return moved(crouch(4, 2, 0, kind, up=1, hands=SPREAD), up=up)


def runs_home(x):
    return abacus((3, 3, 2), slides=(2, x))


COMES_DOWN = crouch(4, 2, 0, WIDER, up=-1, hands=arm(28))
_glad = crouch(0, 0, 0, SHUT, hands=REST, left=1)
NODS_OFF = (
    takes_it_out(FULL)
    + [k(2, crouch(hands=REST), abacus())]
    + counts(0, NONE_YET, FULL, (1, 1))
    + counts(1, (3, 0, 0), FULL, [(1, 1), (1, 2), (2, 3)])
    + [k(2, crouch(hands=REST), _two), k(1, _glad, _two), k(1, crouch(0, 0, 0, SHUT, up=1, hands=SPREAD), _two), k(6, crouch(0, 0, -1, SHUT, up=3, hands=SPREAD), _two), k(1, _glad, _two), k(3, crouch(0, 0, hands=REST, left=1), _two)]
    + counts(2, (3, 3, 0), FULL, [(3, 3), (5, 3)], kinds=(OPEN, SHUT), upto=2)
    + [k(4, crouch(hands=REST, kind=SHUT, down=1), _b), k(2, crouch(hands=REST), _b), k(5, crouch(hands=REST, kind=SHUT, down=1), _b, out="starts")]
    + [sleeps(2, 1, 0), sleeps(2, 2, 1), sleeps(1, 3, 1), sleeps(1, 4, 2)])
BREATH = [sleeps(9, 4, 2), sleeps(8, 4, 1)]                # as many of them as he is left to sleep, and the later the slower (abacus_sleeps in world_his_room.c)


def one_eye(p):
    """the one on our side is open, the other sleeps on"""
    mine = sorted(at for at, c in p.items() if c == "#")[:3]
    return {**{at: "o" if at in mine else c for at, c in p.items()}, **eye(mine[0][0], mine[0][1] - 1, OPEN, 0)}


def hand(ticks, top, down=1):
    """it isn't on the frame, or not where it was: at 27"""
    return sleeps(ticks, 4, down)._replace(him=crouch(kind=SHUT, down=1, lean=-1, over=4, up=-down, hands=arm(top), flat=True))


def peeks(ticks, down):
    key = sleeps(ticks, 4, down)
    return key._replace(him=one_eye(key.him))


# Now and then he stirs, between two breaths: he lifts his head and finds a better place for it, he opens one eye, or his hand
# slips off the frame, and he feels for it and pats it
SHIFTS = [sleeps(2, 3, 1), sleeps(2, 2, 1), sleeps(7, 1, 0), sleeps(2, 2, 1), sleeps(5, 3, 1), sleeps(2, 4, 1)]
PEEKS = [peeks(9, 1), sleeps(2, 4, 1), peeks(6, 1), sleeps(4, 4, 1), peeks(3, 2)]
SLIPS = [hand(3, 28), hand(1, 30), hand(9, 32, 2), hand(2, 30), hand(2, 27), hand(2, 25), hand(4, 27), hand(1, 26), hand(3, 27)]
STIRS = [SHIFTS, PEEKS, SLIPS]
WAKES = (
    [sleeps(7, 4, 2)]
    + [sleeps(3, 5, 2, _b, 1), sleeps(2, 5, 2, runs_home(IN0 + 1), 1), sleeps(2, 5, 2, runs_home(IN0 + 2), 1), sleeps(1, 5, 2, _after, 1)]
    + [k(1, starts(2, WIDER), _after, out=AIR), k(2, starts(4, WIDEST), _after, out=AIR), k(1, starts(1, WIDEST), _after, out=AIR), k(1, COMES_DOWN, _after, what=THUD)]
    + [k(6, crouch(4, 2, 0, WIDE, hands=REST), _after), k(1, crouch(4, 2, 0, SHUT, hands=REST), _after), k(5, crouch(4, 2, 1, hands=REST, over=1), _after)]
    + [k(1, _glad, _after), k(8, crouch(0, 0, hands=REST, left=1), _after), k(1, _glad, _after), k(8, crouch(0, 0, 0, HAPPY, up=1, hands=arm(26), left=0), _after)]
    + [k(2, crouch(hands=REST), _after)]
    + puts_it_away() + [k(4, IDLE, out=AIR)])

DOZES = NODS_OFF + BREATH * 2 + WAKES

# ---- He is needed. Each way ends with him on his feet, and with nothing in his hands
_sinks = crouch(0, 0, 4, SHUT, hands=arm(31), left=4, up=-2)
AWAYS = dict(
    stands=[k(1, IDLE)],
    puts=puts_it_away(),
    pushes=[k(1, DOWN, _a, bead=(38, 30, BEFORE, LOOSE))] + puts_it_away(),        # with the bead in his hand
    scoops=[there(1, _sinks, _a)] + puts_it_away(),                       # the bead with it: he has seen it, too
    starts=[k(1, starts(3, WIDEST), abacus(FULL)), k(1, starts(1, WIDEST), _after), k(1, COMES_DOWN, _after, what=THUD)] + puts_it_away())       # it has woken him

_all = FINDS + DOZES + [key for part in (*STIRS, *AWAYS.values()) for key in part]
POSES = once(key.him for key in _all)
THINGS = once([key.thing[0] for key in _all if key.thing] + [key.bead[3] for key in _all if key.bead])


def scene(key, _):
    """for look.py: all of it"""
    out = {}
    if key.thing:
        out.update(moved(*key.thing))
    loose = key.bead and moved(key.bead[3], key.bead[0] - LOST[0], LOST[1] - key.bead[1])
    if loose and key.bead[2] == BEHIND:
        out.update(loose)
    out.update({at: HIM[c] for at, c in key.him.items()})
    if loose and key.bead[2] == BEFORE:
        out.update(loose)
    return out


SCENES = {"finds": (FINDS, 0), "dozes": (DOZES, 0), "stirs": (sum(STIRS, []), 0), "aways": (sum(AWAYS.values(), []), 0)}
