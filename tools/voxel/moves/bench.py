"""Late at night he sits on the bench by the stone for minutes: SIT.

He hops up as ever, but he comes down sitting: on the edge, his legs fly up and then hang before the seat, his hands lie
beside him on it. There he is for minutes. So he breathes, he swings his feet, he looks at what is in the sky and at the robin on
his head, he stretches, and his eyes fall shut: he starts up, and looks whether anybody has seen it.

SEATED is a box of drawings. What he does of it, when and for how long is picked in world_rhythm.c, and there it is never the same
evening twice. IN and OUT are his way up and down, in ticks of 1/12 s.

What he sits on is not in here: it is another one in every age, and its seat is always SEAT high."""
from slip import CORNER, HAPPY, LEGS, OPEN, SHUT, WIDE, WIDER, him
from stage import GROUND, moved

SEAT, LEG = 6, 4                       # so high the seat is (tools/voxel/props.py), and so long his legs are: his feet don't reach the ground
HANG, FLY = (0, 0, 0, 0), (3, 3, 3, 3)


def seated(low=0, feet=HANG, kind=OPEN, hands=(0, 0), lean=0, **more):
    """on the edge. low: he has sunk so far into himself. feet: how far each of them has swung up. hands: rows over the seat, or CORNER. If his head leans they stay there"""
    body = him(LEG - low, legs=[], kind=kind, arms=[h if h == CORNER else LEG - low - h + (lean == side) for h, side in zip(hands, (-1, 1))], lean=lean, **more)
    legs = him(LEG, legs=[(x, up, x + 1, LEG) for x, up in zip(LEGS, feet)])
    return moved({**{at: c for at, c in body.items() if at[1] <= GROUND - LEG}, **{at: c for at, c in legs.items() if at[1] > GROUND - LEG}}, up=SEAT - LEG)


def turned(low=0, **more):
    return seated(low, side=4, look=2, **more)


SEATED = dict(
    SITS=seated(), LOW=seated(1), SHUT=seated(kind=SHUT), SHUT_LOW=seated(1, kind=SHUT),
    TURNS=seated(side=2, look=1), ASIDE=turned(), ASIDE_LOW=turned(1), ASIDE_UP=turned(down=-1, lean=1),
    SKY=seated(down=-1), GLAD=seated(kind=HAPPY),
    SWING=seated(feet=(2, 0, 2, 0)), SWUNG=seated(feet=(0, 2, 0, 2)),
    NODS=seated(1, kind=SHUT, down=1, lean=1), SINKS=seated(2, kind=SHUT, down=2, lean=1),
    STARTS=seated(0, (1, 1, 1, 1), WIDER, (2, 2)),
    STRETCHES=seated(0, (1, 1, 1, 1), SHUT, (1, 1)), STRETCHED=seated(0, (3, 2, 2, 3), SHUT, (CORNER, CORNER), down=-1))
MIRRORED = "TURNS", "ASIDE", "ASIDE_LOW", "ASIDE_UP"        # these are there to the left as well: TURNS_LEFT

IN = [(1, seated(1, FLY, WIDER, (CORNER, CORNER))), (1, seated(2, FLY, WIDE, (1, 1))), (1, seated(1, (2, 1, 1, 2), SHUT)), (1, SEATED["LOW"])]
_off = him(LEG, kind=WIDE, arms=(CORNER, CORNER))
OUT = [(1, seated(2, down=1)), (1, moved(_off, up=5)), (1, moved(_off, up=3))]

_keys = IN + [(6, p) for p in SEATED.values()] + OUT
POSES = [p for i, (_, p) in enumerate(_keys) if p not in [q for _, q in _keys[:i]]]

SCENES = {"bench": (_keys, 0)}


def scene(key, _):
    return key[1]
