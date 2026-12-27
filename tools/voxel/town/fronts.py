"""FRONT: the front of his house where he walks up to it and in, once for each age, one cell of it to one of his.
YARD_FRONT: that of the builders' house, which is the Blue Node inside, with 0 to 4 hats on its pegs as YARD_HOUSE has them;
in the 17th and 18th there is none, they have the tent and the hut.

Where the ivy climbs and hangs is measured off these drawings: IVY_ON in world_ages.c. Who changes a wall or a window looks there.

The door is shut in the drawing. Its opening is 18 wide and 20 high and goes down to the ground: the cells x - 9 to x + 8 of
the mark door, in the lowest 20 rows. LEAF and YARD_LEAF are the doors alone, 18 x 20, hinges on the right.

Who looks for them finds two things in each of his: the cat (CAT_OUT), and four shoes by the door, for he has four feet."""
from town_kit import *  # noqa: F403

BLUE_DOOR, BLUE_DARK, BLUE_LIGHT = (44, 100, 128), (30, 74, 98), (74, 138, 164)            # far from his orange on every wall there is
GILT = (214, 170, 80)
CAT, CAT_DARK, CAT_EYE = (62, 58, 68), (44, 42, 52), (206, 226, 120)
WHITE_WOOD = (244, 242, 234)


def lies(color, shade=False):
    """the same colour to the eye, but it turns white in winter: what is flat enough and open to the sky"""
    r, g, b = color
    return snowy((r, g, b + 1 if b < 255 else 254), shade)


def under(color):
    """the same colour again, under a roof: no snow"""
    r, g, b = color
    return dry((r, g, b + 2 if b < 254 else 253))


def glass(a, x, y, w, h, frame, across=(), down=()):
    """a window: the frame goes around x, y, w, h"""
    a.rect(x - 1, y - 1, x + w, y + h, frame).rect(x, y, x + w - 1, y + h - 1, LAMPLIGHT)
    for i in across:
        a.rect(x + i, y, x + i, y + h - 1, frame)
    for j in down:
        a.rect(x, y + j, x + w - 1, y + j, frame)
    return a


def line(a, x0, y0, x1, y1, c, thick=1):
    n = max(abs(x1 - x0), abs(y1 - y0))
    for i in range(n + 1):
        x, y = round(x0 + (x1 - x0) * i / n), round(y0 + (y1 - y0) * i / n)
        a.rect(x, y, x, y + thick - 1, c)
    return a


def canopy(w, h, parts, light, mid, dark):
    """a crown in three clean shapes, lit from the upper left. parts: (x, y, rx, ry). Each speckle less is a rectangle less for the chip"""
    a = Drawing(w, h)
    for dx, dy, k, c in ((0, 0, 1, dark), (-1, -1.6, .94, mid), (-2, -2.6, .72, light)):
        for y in range(h):
            for x in range(w):
                if any(((x - cx - dx) / (rx * k)) ** 2 + ((y - cy - dy) / (ry * k)) ** 2 <= 1 for cx, cy, rx, ry in parts) and (k == 1 or a.cells[y][x]):
                    a.rect(x, y, x, y, c)
    return a


def leaf(name, age, a):
    piece(name, age, a)
    return a


def hang(a, x, door):
    """the door, shut, with the middle of its foot at x"""
    a.put(door, x - 9, a.h - 20)
    return a.mark(door=(x, a.h - 1))


# ---- The two who are there in every age

SITS = ("k..k....",
        "kkkk....",
        "ekek....",
        "kkkk....",
        ".kkkk...",
        ".kkkkk..",
        ".kkkkk.k",
        ".kkkkkkk")
SLEEPS = (".k.k......",
          ".kkkkkkk..",
          "kkkkkkkkk.",
          "kkkkkkkkkd",
          ".ddddddddd")
SITS_KEY = {"k": CAT, "d": CAT_DARK, "e": CAT_EYE}
SHOE = ("bb.", "bb.", "bbB", "sss")


def her(age, a, x, y, rows, key=SITS_KEY):
    """the cat, on a sheet as large as the front: she is in one place at a time, and that may be inside (rooms.py)"""
    piece('CAT_OUT', age, Drawing(a.w, a.h).rows(x, y, rows, key))


def shoes(a, x, y, colors, sole, rows=SHOE):
    """four, with the soles on row y. colors: (light, dark) of each"""
    for i in range(4):
        b, dark = colors[i % len(colors)]
        a.rows(x + i * 4, y - len(rows) + 1, rows, {"b": b, "B": b, "d": dark, "s": sole, "w": WHITE_WOOD})
    return a


# ---- A, 1650. Mostly roof

DAUB, DAUB_DARK = (176, 140, 92), (140, 108, 70)
HOLE = (52, 36, 28)
CLOG, CLOG_DARK = (224, 184, 112), (182, 140, 78)
MOSS = (132, 142, 66)


def along(points, x):
    """the height at x of a line through these points"""
    for (x0, y0), (x1, y1) in zip(points, points[1:]):
        if x0 <= x <= x1:
            return y0 + (y1 - y0) * (x - x0) / (x1 - x0)
    return points[0][1] if x < points[0][0] else points[-1][1]


door_a = Drawing(18, 20).rect(0, 0, 17, 19, BLUE_DOOR)     # the only paint there is, and it has been there for a while
for x in (5, 11):
    door_a.rect(x, 0, x, 19, BLUE_DARK)
door_a.rect(17, 0, 17, 19, BLUE_DARK).rect(5, 18, 8, 19, WOOD).rect(10, 17, 12, 19, WOOD).rect(0, 19, 3, 19, WOOD)
for y in (4, 14):
    door_a.rect(6, y, 17, y + 1, IRON).rect(5, y, 5, y, IRON)
door_a.rect(2, 9, 2, 12, IRON).rect(3, 9, 3, 9, IRON).rect(3, 12, 3, 12, IRON)
leaf('LEAF', 0, door_a)

a = Drawing(96, 42)
over = ((8, 41), (12, 33), (19, 24), (27, 16), (32, 11), (52, 11), (55, 7), (60, 4), (71, 4), (80, 6), (87, 12), (92, 19), (94, 26))
below = ((46, 42), (47, 34), (50, 24), (56, 17), (64, 15), (82, 15), (88, 18), (91, 24), (94, 29))
a.rect(47, 15, 90, 41, DAUB).rect(86, 15, 90, 41, DAUB_DARK).rect(52, 13, 90, 18, DAUB_DARK)
a.rect(49, 26, 58, 34, HOLE).rect(48, 25, 59, 25, GRANITE).rect(48, 26, 48, 34, GRANITE).rect(59, 26, 59, 34, GRANITE_DARK)       # the fire: it is oven and lamp in one
a.rows(50, 28, (
    "...f....",
    "...ff.f.",
    ".f.fhff.",
    ".ffhhhf.",
    "ffhhhhff",
    "ffhhhhff",
    "bbbkbbkb"), {"f": FLAME, "h": FLAME_HOT, "b": BARK, "k": BARK_DARK})
a.rect(46, 35, 60, 41, WOOD_DARK)      # his wood, the ends of it
for x, y in ((47, 36), (51, 36), (55, 36), (49, 39), (53, 39), (57, 39)):
    a.rect(x, y, x + 2, y + 1, SAND if y == 36 else SAND_DARK).rect(x + 1, y, x + 1, y, BARK_LIGHT)
for x in range(8, 95):
    y0, y1 = round(along(over, x)), min(41, round(along(below, x)) - (x % 5 == 2 and 46 < x < 92) - (x % 3 == 0 and x > 46))
    for y in range(y0, y1 + 1):
        deep = y - y0
        band = y == y1 and x > 46
        c = STRAW_DARK if x > 88 or band else STRAW
        thick = (9 if 28 < x < 88 else 5) + (0, 2, 1, 3, 0, 2)[x // 5 % 6]
        a.rect(x, y, x, y, lies(c, x > 88 or band) if deep < min(thick, y1 - y0) else c)
for x, y, w in ((20, 28, 6), (30, 23, 5), (16, 36, 5), (40, 20, 6), (34, 32, 7), (24, 39, 6), (60, 9, 5), (74, 11, 9), (22, 33, 7), (38, 26, 5), (30, 36, 6)):
    a.rect(x, y, x + w, y, STRAW_DARK)
a.rect(36, 11, 52, 11, STRAW_DARK).rect(40, 12, 46, 12, STRAW_DARK).rect(49, 12, 51, 12, STRAW_DARK)       # here it has been eating
a.rect(26, 27, 33, 30, MOSS).rect(28, 26, 32, 26, MOSS).rect(25, 28, 25, 29, MOSS).rows(27, 24, ("w...", "gw.w", ".gg.", ), {"w": WHITE_WOOD, "g": MOSS})
a.rect(62, 4, 67, 6, HOLE)             # the hole for the smoke, and what holds the ridge down
for x in (59, 70, 77):
    y = round(along(over, x))
    a.rect(x, y - 2, x + 1, y + 3, WOOD).rect(x - 2, y - 4, x - 1, y - 3, WOOD).rect(x + 2, y - 4, x + 3, y - 3, WOOD)
# the door, between two trunks
a.rect(58, 18, 83, 21, WOOD).rect(58, 21, 83, 21, WOOD_DARK).rect(59, 18, 61, 41, WOOD).rect(80, 18, 82, 41, WOOD).rect(82, 22, 82, 41, WOOD_DARK)
a.rows(84, 22, ("c.c.c..", "c.c.c.c", "ccccccc", "c.c.c.c", "c.c.c..", ".......", "c.c....", "c.c....", "c.c...."), {"c": (244, 232, 206)})       # how much he has used this week
her(0, a, 34, 37, SLEEPS)                          # she has found the warm place
shoes(a, 81, 41, ((CLOG, CLOG_DARK),), CLOG_DARK, ("b..", "bbb", "sss"))
a.rect(18, 16, 19, 27, WOOD).rows(13, 8, (                 # it goes round, and what it is for he will think of yet
    "...cc......",
    "...ccw.....",
    "...ccw..ccc",
    "....cw.cccc",
    "....wwwwww.",
    ".....kk....",
    ".wwwwww....",
    "cccc.wc....",
    "ccc..wcc...",
    ".....wcc...",
    "......cc..."), {"c": (236, 226, 202), "w": WOOD_DARK, "k": IRON})
hang(a, 71, door_a)
piece('FRONT', 0, a.mark(smoke=(64, 4), top=(42, 11), eaves=(60, 17), eaves_end=(90, 20), window=(49, 26), window_end=(59, 41)).snow(1))


# ---- B, 1750. The cottage

OAK, OAK_DARK, OAK_LIGHT = (122, 82, 52), (92, 60, 38), (150, 106, 70)
ROSE = (238, 130, 152)
door_b = Drawing(18, 20).rect(0, 0, 17, 19, BLUE_DOOR).rect(17, 0, 17, 19, BLUE_DARK)
for x0, x1 in ((2, 7), (10, 15)):                          # six panels
    for y0, y1 in ((2, 5), (8, 11), (13, 17)):
        door_b.rect(x0, y0, x1, y1, BLUE_DARK).rect(x0, y1, x1, y1, BLUE_LIGHT)
door_b.rect(1, 10, 1, 11, BRASS).rect(8, 5, 9, 5, BRASS).rect(8, 6, 8, 7, BRASS).rect(9, 6, 9, 7, BRASS_DARK).rect(0, 19, 17, 19, BLUE_DARK)
leaf('LEAF', 1, door_b)

a = Drawing(96, 54)            # its uppermost four rows stay empty, and go at the end
RIDGE, EAVES = 15, 28
for y in range(RIDGE, EAVES + 1):
    k = (y - RIDGE) / (EAVES - RIDGE)
    x0, x1 = round(13 - 11 * k), round(82 + 11 * k)
    for x in range(x0, x1 + 1):
        joint = (y - RIDGE) % 4 == 3 and (x + (y - RIDGE) // 4 * 5) % 16 < 13
        c = SLATE[0] if joint or x > x1 - 4 or y == EAVES else SLATE[2] if y == RIDGE else SLATE[1]
        white = y < RIDGE + 8 + (0, 2, 3, 1, 0, 2, 4, 1)[x // 6 % 8]
        a.rect(x, y, x, y, lies(c, x > x1 - 4 or joint) if white else c)
a.rect(7, 29, 88, 49, PLASTER).rect(84, 29, 88, 49, PLASTER_DARK).rect(7, 29, 88, 30, PLASTER_DARK)
for x in (7, 87):
    a.rect(x, 29, x + 1, 49, OAK if x < 50 else OAK_DARK)
a.rect(6, 50, 89, 53, GRANITE_LIGHT).rect(84, 50, 89, 53, GRANITE)                 # what it stands on
for x, y, w in ((9, 51, 5), (18, 52, 4), (26, 51, 5), (61, 52, 5), (72, 51, 4), (79, 52, 4)):
    a.rect(x, y, x + w, y, GRANITE)
a.rect(35, 31, 60, 33, OAK).rect(35, 31, 60, 31, OAK_LIGHT).rect(35, 33, 60, 33, OAK_DARK)
a.rect(36, 34, 38, 53, OAK).rect(57, 34, 59, 53, OAK_DARK)
for x in (15, 67):                     # the windows, with shutters now, and what grows before them
    a.rect(x - 2, 32, x + 15, 46, WHITE_WOOD).rect(x, 33, x + 13, 45, LAMPLIGHT)
    a.rect(x + 6, 33, x + 7, 37, WHITE_WOOD).rect(x, 37, x + 13, 37, WHITE_WOOD)
    for s in (x - 6, x + 16):
        a.rect(s, 32, s + 3, 47, BLUE_DOOR)
        for y in range(34, 47, 3):
            a.rect(s, y, s + 3, y, BLUE_DARK)
    a.rect(x - 2, 48, x + 15, 49, OAK).rect(x - 2, 49, x + 15, 49, OAK_DARK)
    a.rows(x - 2, 45, (".rr..pp...ww...rr.", "grrggppgggwwgggrrg", "gggggggggggggggggg"), {"g": lies(GRASS[1]), "r": RED, "p": ROSE, "w": WHITE_WOOD})
a.rows(69, 39, (                       # his sums
    "oooooooooo",
    "ob..bb..bo",
    "oooooooooo",
    "orr....rro",
    "oooooooooo",
    "o.yyyy...o",
    "oooooooooo"), {"o": OAK_DARK, "b": BLUE_DOOR, "r": RED_DARK, "y": GRASS[0]})
a.rows(16, 39, (                       # what he means to finish: rolls of it
    "..ss..",
    ".sdds.",
    ".sdds.",
    "ssssss",
    "ddsdds",
    "ddsdds",
    "ssssss"), {"s": (250, 240, 212), "d": (196, 168, 120)})
for y in range(14, 27):                # the attic
    r = min(10, (y - 13) * 2)
    a.rect(48 - r, y, 47 + r, y, lies(SLATE[2])) if y < 19 else a.rect(40, y, 55, y, PLASTER)
    if 15 < y < 19:
        a.rect(48 - r + 4, y, 47 + r - 4, y, PLASTER)
a.rect(54, 19, 55, 26, PLASTER_DARK).rect(38, 27, 57, 27, SLATE[0])
glass(a, 43, 20, 9, 6, WHITE_WOOD, (4,))
line(a, 49, 22, 60, 17, GILT, 2)
line(a, 58, 17, 61, 16, (244, 210, 130), 3)
a.rect(61, 15, 62, 18, BRASS_DARK).rect(50, 23, 51, 25, OAK_DARK)
a.rect(69, 9, 79, 19, GRANITE_LIGHT).rect(77, 9, 79, 19, GRANITE).rect(68, 9, 80, 10, MILL_STONE)           # the chimney
for x, y in ((71, 13), (74, 16), (70, 18)):
    a.rect(x, y, x + 3, y, GRANITE)
for x in (70, 75):
    a.rect(x, 6, x + 2, 8, (176, 112, 78)).rect(x + 2, 6, x + 2, 8, (138, 84, 60))
a.rows(29, 28, (                       # a rose. It has been let
    "........gg..ggg.......",
    ".....gppggggggppgg....",
    "...gggpp.ggg..ppggggg.",
    "..ggggg...........pggg",
    "..pggg.............pp.",
    ".ppggg................",
    ".ggggg................",
    "..gggg................",
    "..ggpp................",
    "...gpp................",
    "...ggg................",
    "...gggg...............",
    "....ggg...............",
    "....pp................",
    "....ppg...............",
    "....ggg...............",
    ".....gg...............",
    ".....gg...............",
    ".....gg...............",
    ".....gg..............."), {"g": GRASS[0], "p": ROSE})
a.rect(61, 34, 61, 34, IRON).rect(60, 33, 61, 33, IRON).rect(60, 35, 62, 35, IRON).rect(60, 36, 62, 39, LAMPLIGHT).rect(60, 40, 62, 40, IRON)
shoes(a, 62, 53, ((BLACK, GILT),), (120, 82, 56), ("bb.", "bdb", "sss"))
a.rect(87, 43, 94, 53, OAK).rect(93, 43, 94, 53, OAK_DARK).rect(87, 45, 94, 45, IRON).rect(87, 51, 94, 51, IRON).rect(88, 43, 93, 43, (96, 140, 170))        # the rain
cock = Drawing(14, 11).rows(0, 0, (
    ".iii.....gg...",
    "iiiii...iigg..",
    "ii.ii...iiiyy.",
    "i..iii..iii...",
    "...iiiiiiii...",
    "...iiiiiiii...",
    "....iiiiii....",
    "......ii......",
    "......i.......",
    "..iiiiiiiii...",
    "......i......."), {"i": IRON, "g": RED, "y": GILT})
hang(a, 48, door_b).mark(smoke=(74, 6), eaves=(8, 29), eaves_end=(87, 29), window=(42, 19), window_end=(53, 27))
both = []
for c, x in ((cock, 20), (cock.flipped(), 19)):            # it turns on its rod
    w = a.copy().put(c, x, 4)
    both.append(Drawing(96, 50).put(w, 0, -4).mark(**{k: (v[0], v[1] - 4) for k, v in a.marks.items()}).snow(1))
piece('FRONT', 1, *both, every=3400)
her(1, both[0], 22, 34, ("..k..k.", "..kkkk.", "..ekek.", "..kkkk.", "..kkkkk", "..kkkkk", "k.kkkkk", ".kkkkk."))          # beside his rolls


# ---- C, 1850. Tall and narrow, and everything has a finial

BRICK, BRICK_DARK, SOOT, SOOT_LIGHT = (150, 70, 56), (112, 50, 44), (62, 62, 72), (86, 88, 100)
STONE, POT, POT_DARK = IVORY_DARK, (176, 112, 78), (138, 84, 60)
GAS = glow((214, 255, 190))
BRASS_LIGHT, BRASS_LOW = (236, 200, 112), (160, 118, 52)
door_c = Drawing(18, 20).rect(0, 0, 17, 19, BLUE_DOOR).rect(17, 0, 17, 19, BLUE_DARK)
for x0, x1 in ((2, 7), (10, 15)):                          # four panels and a slot for letters
    door_c.rect(x0, 2, x1, 9, BLUE_DARK).rect(x0, 9, x1, 9, BLUE_LIGHT).rect(x0, 14, x1, 17, BLUE_DARK).rect(x0, 17, x1, 17, BLUE_LIGHT)
door_c.rect(6, 11, 11, 12, BRASS_LIGHT).rect(7, 12, 10, 12, BRASS_LOW).rect(1, 11, 2, 12, BRASS_LIGHT)
leaf('LEAF', 2, door_c)


def gear(a, cx, cy, r, c, dark, turn=0):
    for y in range(cy - r - 1, cy + r + 2):
        for x in range(cx - r - 1, cx + r + 2):
            d = math.hypot(x - cx, y - cy)
            if d <= r or (d <= r + 1.3 and math.cos((math.atan2(y - cy, x - cx) + turn) * 8) > .2):
                a.rect(x, y, x, y, dark if d < 1.2 else c)
    return a


a = Drawing(96, 55)
a.rect(20, 19, 94, 54, BRICK).rect(90, 17, 94, 54, BRICK_DARK)
for x, y in ((59, 22), (82, 19), (84, 27), (58, 32), (22, 21), (36, 26), (52, 20), (84, 45), (87, 51), (57, 47), (85, 38)):
    a.rect(x, y, x + 3, y, BRICK_DARK)
for y in range(7, 17):                 # the roof, and the iron on its ridge
    end = 91 + (y - 7) // 2
    joint = (y - 7) % 4 == 3
    for x in range(44, end + 1):
        c = SOOT_LIGHT if joint and x % 16 else SOOT
        a.rect(x, y, x, y, lies(c, joint) if y < 13 + (0, 2, 1, 3)[x // 8 % 4] else c)
for x in range(54, 78, 4):
    a.rect(x, 6, x + 2, 6, IRON).rect(x + 1, 5, x + 1, 5, IRON)
a.rect(79, 4, 91, 13, BRICK).rect(89, 4, 91, 13, BRICK_DARK).rect(78, 4, 92, 5, STONE).rect(79, 9, 91, 9, STONE)
for x in (80, 84, 88):
    a.rect(x, 0, x + 2, 3, POT).rect(x + 2, 0, x + 2, 3, POT_DARK)
a.rect(44, 17, 95, 18, STONE)
for y in range(2, 19):                 # the gable, with a round window in it
    r = round((y - 2) * 1.12)
    a.rect(38 - r, y, 38 + r, y, STONE)
    if r > 3:
        a.rect(38 - r + 3, y, 38 + r - 3, y, BRICK)
a.rect(37, 0, 38, 3, IRON).rect(37, 1, 38, 1, GILT).rect(19, 18, 57, 18, STONE)
a.disc(38, 13, 4.4, STONE).disc(38, 13, 3.4, LAMPLIGHT).rect(35, 13, 41, 13, STONE)
for x, w in ((25, 9), (43, 9), (66, 10)):                  # sashes, with a stone over and a stone under
    a.rect(x - 1, 20, x + w, 20, STONE).rect(x, 21, x + w - 1, 28, LAMPLIGHT).rect(x, 24, x + w - 1, 24, IVORY).rect(x - 1, 29, x + w, 29, STONE)
    a.rect(x + w // 2, 21, x + w // 2, 24, IVORY)
a.rect(25, 21, 26, 28, (150, 44, 52)).rect(32, 21, 33, 28, (150, 44, 52)).rect(43, 21, 44, 28, (150, 44, 52)).rect(50, 21, 51, 28, (150, 44, 52))
a.rect(65, 27, 76, 27, IRON).rect(65, 30, 76, 30, STONE)                       # her window, and a rail so that she stays in it
her(2, a, 68, 21, (*SITS[:6], "", "..k..k.."))
for x in range(65, 77, 3):
    a.rect(x, 28, x + 1, 29, IRON)
# the bay, where the engine stands. It can already add
a.rect(21, 31, 55, 32, SOOT).rect(21, 31, 55, 31, lies(SOOT)).rect(22, 33, 54, 49, IVORY).rect(21, 50, 55, 50, STONE).rect(22, 51, 54, 54, BRICK).rect(22, 53, 54, 53, BRICK_DARK)
for x, w in ((23, 5), (30, 17), (49, 5)):
    a.rect(x, 34, x + w - 1, 49, LAMPLIGHT).rect(x, 37, x + w - 1, 37, IVORY)
gear(a, 35, 44, 4, GILT, HOLE)
gear(a, 42, 41, 2, BRASS_LIGHT, HOLE, .4)
a.rect(40, 45, 46, 48, BRASS_LOW)
for x in (40, 42, 44, 46):             # its wheels of figures
    a.rect(x, 45, x, 48, WHITE_WOOD).rect(x, 46, x, 46, BLACK)
a.rect(30, 49, 46, 49, WOOD_DARK)
a.rows(23, 43, ("g.g.g", ".ggg.", "g.g.g", "..g..", ".ppp.", ".ppp.", "..p.."), {"g": GRASS[0], "p": POT})
a.rows(49, 40, (".ss..", "sddss", ".ss..", "ssss.", "sddss", "ssss.", "wwwww", ".w.w.", ".w.w."), {"s": (250, 240, 212), "d": (196, 168, 120), "w": WOOD_DARK})
# the winter garden
for x in range(0, 21):
    u = (x - 10) / 11.0
    y0 = 27 + round(10 * (1 - math.sqrt(max(0, 1 - u * u))))
    a.rect(x, y0, x, 49, IRON if x in (0, 6, 14, 20) else LAMPLIGHT).rect(x, y0, x, y0 + (0 if 3 < x < 17 else 1), IRON)
a.rect(0, 38, 20, 38, IRON).rect(0, 50, 20, 54, BRICK).rect(0, 50, 20, 50, STONE).rect(9, 24, 11, 26, IRON).rect(10, 22, 10, 23, GILT)
a.rows(1, 33, (
    "....gggg.gggg.....",
    "..gggg.ggg.gggg...",
    ".ggg..ggtgg...gg..",
    ".gg...g.t.gg......",
    "........t....pp...",
    ".gg.....t....ppg..",
    "gggg....t...ggggg.",
    "gggg....t...gppgg.",
    ".gggg...tt..gppgg.",
    "gggg....tt..ggggg.",
    "ggggg...tt...ggg..",
    ".ggg...ttt...ggg..",
    "..gg...ttt....g...",
    "..gg...ttt....g...",
    ".bbbb.bbbbb.bbbbb.",
    ".bbbb.bbbbb.bbbbb.",
    ".bbbb.bbbbb.bbbbb."), {"g": GRASS[0], "t": BARK, "p": PINK, "b": POT})
# the way in
a.rect(57, 30, 84, 31, STONE).rect(59, 32, 82, 54, STONE).rect(80, 32, 82, 54, (182, 170, 148))
a.rect(62, 32, 79, 34, STONE).rect(64, 32, 77, 33, GAS).rect(66, 32, 66, 33, STONE).rect(70, 32, 71, 33, STONE).rect(75, 32, 75, 33, STONE)
a.rect(86, 33, 90, 33, IRON).rect(88, 32, 88, 32, GILT).rect(86, 34, 90, 38, GAS).rect(88, 34, 88, 35, (255, 255, 240)).rect(87, 39, 89, 39, IRON).rect(88, 40, 88, 42, IRON).rect(88, 42, 92, 42, IRON)
shoes(a, 81, 54, (((40, 38, 44), (120, 122, 136)),), (24, 22, 26), ("bb.", "bd.", "bbb", "sss"))
hang(a, 71, door_c)
piece('FRONT', 2, a.mark(smoke=(85, 0), eaves=(58, 19), eaves_end=(94, 19), window=(66, 20), window_end=(76, 30)).snow(1))


PANE, PANE_DARK = (150, 190, 214), (96, 140, 170)
# ---- D, 1950. Long and low

MINT, MINT_DARK, CREAM, CREAM_DARK = (168, 220, 200), (124, 180, 164), (244, 236, 208), (212, 202, 174)
TAR, CHROME, CHROME_DARK = (60, 62, 70), (176, 180, 188), (128, 134, 146)
NEON_PINK, TV, TV_DARK = glow((255, 96, 150)), glow((170, 214, 255)), glow((92, 132, 190))
PINK_CAR, PINK_CAR_DARK = (244, 186, 192), (206, 142, 156)
door_d = Drawing(18, 20).rect(0, 0, 17, 19, BLUE_DOOR).rect(17, 0, 17, 19, BLUE_DARK)
for i in range(3):                     # three lights in steps
    door_d.rect(3 + i * 4, 3 + i * 4, 6 + i * 4, 5 + i * 4, LAMPLIGHT).rect(3 + i * 4, 6 + i * 4, 6 + i * 4, 6 + i * 4, BLUE_DARK)
door_d.rect(1, 11, 2, 12, CHROME).rect(0, 18, 16, 19, CHROME)
leaf('LEAF', 3, door_d)

a = Drawing(96, 45)
a.rect(29, 14, 93, 43, MINT).rect(89, 14, 93, 43, MINT_DARK).rect(29, 14, 93, 15, MINT_DARK).rect(29, 44, 92, 44, CREAM_DARK)
for y in (36, 39):                     # fast, for a house
    a.rect(82, y, 93, y, CREAM)
# the roof with the neon under it, and what stands on it
a.rect(3, 9, 91, 9, lies(TAR)).rect(1, 10, 94, 12, CREAM).rect(0, 11, 95, 12, CREAM).rect(0, 12, 95, 12, CREAM_DARK).rect(1, 13, 94, 13, NEON_PINK)
a.rect(41, 0, 41, 8, STEEL).rect(34, 0, 48, 0, STEEL).rect(36, 3, 46, 3, STEEL).rect(38, 6, 44, 6, STEEL)
a.rows(9, 0, (                         # it is not going anywhere before Sunday
    "...rr.....l.l",
    "...rr.....lll",
    "..rrrr....l.l",
    "..cccc....lll",
    ".ccvvcc...l.l",
    ".ccvvcc...lll",
    ".cccccc...l.l",
    "rrccccrr..lll",
    "rr.kk.rr..l.l"), {"r": RED, "c": WHITE_WOOD, "v": PANE_DARK, "k": STEEL_DARK, "l": CHROME_DARK})
# the chimney goes through all of it
a.rect(54, 3, 60, 44, CREAM).rect(59, 3, 60, 44, CREAM_DARK).rect(53, 3, 61, 3, CREAM_DARK)
for i, y in enumerate(range(7, 43, 4)):
    a.rect(54 + i % 2 * 3, y, 55 + i % 2 * 3, y, CREAM_DARK)
# the window, and what is on tonight
glass(a, 32, 18, 20, 16, CREAM)
a.rect(32, 18, 34, 33, PINK_CAR).rect(34, 18, 34, 33, PINK_CAR_DARK).rect(49, 18, 51, 33, PINK_CAR).rect(49, 18, 49, 33, PINK_CAR_DARK).rect(31, 34, 52, 35, CREAM_DARK)
her(3, a, 36, 19, ("..k.k......", "..kkkkkkk..", ".kkkkkkkkk.", ".kkkkkkkkkd", ".dddddddddd"))
a.rows(36, 24, (
    "wwwwwwwwwwww",
    "wvvvvvvvvwww",
    "wvvvvvrvvwkw",
    "wvvvvrrrvwww",
    "wvvvvcccvwkw",
    "wddddddddwww",
    "wwwwwwwwwwww",
    ".w........w.",
    ".w........w."), {"k": CAT, "w": WOOD, "v": TV, "d": TV_DARK, "r": RED, "c": WHITE_WOOD})
for i in range(4):                     # breeze blocks, and a bed on them
    x = 31 + i * 5
    a.rect(x, 39, x + 4, 43, CREAM).rect(x + 1, 40, x + 3, 42, CREAM_DARK).rect(x + 2, 41, x + 2, 41, MINT_DARK)
for x, h, c in ((32, 2, 1), (34, 3, 0), (35, 2, 2), (38, 1, 1), (40, 3, 1), (41, 2, 0), (44, 2, 2), (46, 3, 0), (48, 1, 1), (50, 2, 1)):
    a.rect(x, 39 - h, x + 1, 38, GRASS[c])
# the way in, under a star
a.rect(61, 24, 80, 44, CREAM).rect(61, 24, 61, 44, CREAM_DARK)
a.rows(67, 15, (
    "....g....",
    ".g..g..g.",
    "..g.g.g..",
    "ggggrgggg",
    "..g.g.g..",
    ".g..g..g.",
    "....g...."), {"g": GILT, "r": RED})
a.rows(83, 18, (
    "...ccc...",
    ".ccckccc.",
    ".cllklcc.",
    "cllkkkllc",
    "clkkkkklc",
    "clllwlllc",
    ".cllllcc.",
    ".cclllcc.",
    "...ccc..."), {"c": CHROME, "l": LAMPLIGHT, "k": RED, "w": WHITE_WOOD})
shoes(a, 81, 44, ((RED, RED_DARK),), WHITE_WOOD, ("bb.", "bb.", "bbw", "sss"))
# his car. It has never been further than the gate
a.rect(2, 14, 3, 44, CHROME).rect(27, 14, 28, 44, CHROME).rect(28, 14, 28, 44, CHROME_DARK)
a.rows(1, 31, (
    ".........cccccccc.........",
    "r.......cccccccccc........",
    "rr.....cgggcgggggcc.......",
    "rrr....cgggcggggggc.......",
    "rrrr...cgggcgggggggc......",
    "rrrrrrrrrrrrrrrrrrrrrrrr..",
    "drrrrrrrrrrrrrrrrrrrrrrrrl",
    "hdrrrrrrrrrrrrdrrrrrrrrrrl",
    "ssssssssssssssssssssssssss",
    "rrrkkkkrrrrrrrrrrrkkkkrrrr",
    "ddkkkkkkdddddddddkkkkkkddd",
    "ssskssksssssssssskssksssss",
    "...kssk..........kssk.....",
    "...kkkk..........kkkk....."), {"c": under(CREAM), "g": LAMPLIGHT, "r": under(PINK_CAR), "d": under(PINK_CAR_DARK), "s": under(CHROME), "k": BLACK, "l": FLAME_HOT, "h": RED})
hang(a, 71, door_d)
piece('FRONT', 3, a.mark(smoke=(57, 3), eaves=(2, 14), eaves_end=(93, 14), window=(34, 17), window_end=(50, 34)).snow(1))


# ---- E, 2026. Two boxes, one pushed aside

RENDER, RENDER_DARK = (240, 240, 236), (202, 206, 210)
ANTHRACITE = (52, 56, 64)
LED, CODE = glow((220, 236, 255)), glow((110, 240, 150))
SCREEN, SCREEN_LIT, SCREEN_LOW = (30, 40, 58), glow((120, 190, 255)), glow((70, 130, 220))
SUN, SUN_EDGE = (44, 84, 160), (106, 155, 204)
CARTON, CARTON_DARK = (196, 164, 118), (164, 132, 92)
door_e = Drawing(18, 20).rect(0, 0, 17, 19, BLUE_DOOR).rect(17, 0, 17, 19, BLUE_DARK)
for y in range(4, 19, 5):
    door_e.rect(0, y, 16, y, BLUE_DARK)
door_e.rect(2, 3, 2, 16, WHITE_WOOD).rect(3, 3, 3, 16, (150, 160, 170)).rect(11, 3, 13, 5, (22, 26, 34)).rect(12, 4, 12, 4, CODE)
leaf('LEAF', 4, door_e)

a = Drawing(96, 57)            # as the cottage: four rows too high, and cut at the end
# the lower one, of cedar
a.rect(35, 31, 94, 56, CEDAR).rect(90, 31, 94, 56, CEDAR_DARK)
for y in range(35, 56, 4):
    a.rect(35, y, 94, y, CEDAR_DARK)
a.rect(35, 30, 95, 31, ANTHRACITE).rect(35, 32, 89, 32, CEDAR_DARK)
# the upper one, white, over the seat in the garden
a.rect(2, 10, 63, 29, RENDER).rect(60, 10, 63, 29, RENDER_DARK).rect(2, 28, 59, 29, RENDER_DARK).rect(1, 9, 64, 9, lies(ANTHRACITE))
a.rect(1, 30, 64, 31, ANTHRACITE).rect(4, 32, 33, 32, LED).rect(3, 32, 3, 56, ANTHRACITE)
glass(a, 7, 13, 47, 13, ANTHRACITE, (15, 31))
a.rect(54, 12, 54, 26, RENDER_DARK)
for x, y, c in ((7, 13, "rbgyb"), (7, 17, "ggbrw"), (7, 21, "bwyrg")):     # shelves
    for i, k in enumerate(c):
        a.rect(x + 1 + i * 2 + i // 3, y + (i * 3 % 5 == 0), x + 2 + i * 2 + i // 3, y + 2, {"r": (196, 92, 90), "b": PANE_DARK, "g": GRASS[1], "y": GILT, "w": RENDER}[k])
    a.rect(7, y + 3, 21, y + 3, CEDAR_DARK)
a.rect(7, 25, 21, 25, CEDAR_DARK)
for x, h in ((27, 3), (33, 4)):        # a table under two lamps: what is on it will fly one day
    a.rect(x, 13, x, 12 + h, ANTHRACITE).rect(x - 1, 13 + h, x + 1, 13 + h, (250, 240, 210))
a.rect(24, 23, 36, 23, CEDAR_DARK).rect(25, 24, 25, 25, CEDAR_DARK).rect(35, 24, 35, 25, CEDAR_DARK)
a.rows(25, 19, ("ww...ww...", ".n...n....", "nnnrnnn...", ".n.n.n...."), {"w": (120, 126, 136), "n": ANTHRACITE, "r": RED})
a.rect(39, 15, 46, 21, SCREEN).rect(48, 13, 53, 23, SCREEN)                # and what is cooking: two of them, and the box it cooks in
a.rows(40, 16, ("ll....", ".lll..", ".mm...", ".llll.", "ll...."), {"l": SCREEN_LIT, "m": SCREEN_LOW})
a.rows(49, 14, ("cc.r", "....", "c.cc", "....", "ccc.", "....", "c..c"), {"c": CODE, "r": RED})
a.rect(42, 22, 43, 22, ANTHRACITE).rect(39, 23, 53, 23, CEDAR_DARK).rect(39, 24, 39, 25, CEDAR_DARK).rect(53, 24, 53, 25, CEDAR_DARK).rect(45, 24, 46, 25, ANTHRACITE)
for i in range(5):                     # the roof that makes the light
    x = 5 + i * 11
    for j in range(4):
        a.rect(x + j, 8 - j, x + j + 6, 8 - j, lies(SUN if j < 3 else SUN_EDGE))
    a.rect(x + 7, 7, x + 7, 8, ANTHRACITE)
# on the roof: a tree, and what he looks at the moon with
a.rect(66, 24, 94, 29, PANE).rect(66, 23, 94, 23, ANTHRACITE)
for x in (66, 80, 94):
    a.rect(x, 23, x, 29, ANTHRACITE)
a.rect(82, 15, 83, 26, BARK).rect(83, 15, 83, 26, BARK_DARK)
a.put(canopy(21, 16, [(6, 9.5, 6, 4.6), (14.5, 10, 5.6, 4.6), (10, 6.6, 6.6, 6)], lies(OAK_LEAVES[4]), OAK_LEAVES[3], OAK_LEAVES[2]), 73, 4)
a.rect(79, 25, 86, 29, ANTHRACITE).rect(79, 25, 86, 25, lies(ANTHRACITE))
line(a, 68, 21, 74, 17, RENDER, 2)
a.rect(74, 16, 75, 18, ANTHRACITE).rect(71, 21, 71, 24, ANTHRACITE).rect(70, 25, 72, 25, ANTHRACITE).rect(69, 26, 73, 29, ANTHRACITE).rect(70, 27, 72, 29, PANE)
# the stairs, behind glass
glass(a, 38, 35, 15, 20, ANTHRACITE)
for i in range(6):
    a.rect(39 + i * 2, 53 - i * 3, 42 + i * 2, 53 - i * 3, CEDAR_DARK)
a.rect(45, 35, 45, 54, ANTHRACITE)
a.rows(38, 49, (".g.g", "ggg.", ".ggg", ".gg.", "nnn.", "nnn."), {"g": GRASS[0], "n": RENDER_DARK})
# the seat, and who has it
a.rect(24, 32, 24, 37, under(STEEL)).rows(16, 38, (
    ".....ccccccc.....",
    "...ccdddddddcc...",
    "..cdddddddddddc..",
    ".cdddddddddddddc.",
    ".cdddddddddddddc.",
    "cdddddddddddddddc",
    "cdddddddddddddddc",
    "cdddddddddddddddc",
    "cwwwwwwwwwwwwwwwc",
    "cwwwwwwwwwwwwwwwc",
    ".cwwwwwwwwwwwwwc.",
    "..ccccccccccccc..",
    "....ccccccccc...."), {"c": under(SAND_DARK), "d": ANTHRACITE, "w": under(RENDER)})
her(4, a, 19, 41, SLEEPS, {"k": (104, 98, 112), "d": (80, 76, 90)})
a.rect(5, 48, 14, 56, CARTON).rect(13, 48, 14, 56, CARTON_DARK).rect(9, 48, 10, 51, CARTON_DARK).rect(6, 43, 12, 47, CARTON).rect(11, 43, 12, 47, CARTON_DARK).rect(8, 43, 9, 45, CARTON_DARK)
# the way in
a.rect(59, 33, 83, 34, ANTHRACITE).rect(61, 35, 81, 35, LED).rect(61, 36, 61, 56, ANTHRACITE).rect(80, 36, 80, 56, ANTHRACITE)
a.rect(56, 39, 58, 43, ANTHRACITE).rect(57, 40, 57, 40, LED)
a.rect(84, 38, 84, 50, LED)
shoes(a, 81, 56, (((120, 220, 160), 0), ((255, 130, 170), 0), ((130, 200, 250), 0), ((240, 240, 236), 0)), (196, 200, 206), ("b..", "bb.", "bbw", "sss"))        # no two alike
hang(a, 71, door_e)
piece('FRONT', 4, Drawing(96, 53).put(a, 0, -4).mark(door=(71, 52), eaves=(2, 28), eaves_end=(60, 28), window=(38, 8), window_end=(54, 23)).snow(1))


# ---- F, 2150. A garden with a house under it, in the air. Only its foot is on the ground

PEARL, PEARL_DARK, CYAN = (244, 240, 248), (206, 204, 222), glow((120, 236, 250))
LIVE, STARS, INK = glow((150, 255, 200)), glow((190, 220, 255)), (36, 46, 84)
door_f = Drawing(18, 20).rect(0, 0, 17, 19, BLUE_DOOR).rect(17, 0, 17, 19, BLUE_DARK).rect(5, 6, 12, 13, BLUE_LIGHT).rect(6, 5, 11, 14, BLUE_LIGHT).rect(7, 8, 10, 11, LIVE)
leaf('LEAF', 5, door_f)

a = Drawing(96, 52)
MIDDLE = 25


def shell(x):
    u = abs(x - 47) / 46.5
    return 15.6 * max(0, 1 - u ** 2.7) ** (1 / 2.7) if u < 1 else 0


for x in range(1, 95):                 # the shell, the foot it has at the door, and what grows on it
    y0, y1 = round(MIDDLE - shell(x)), round(MIDDLE + shell(x))
    shade = round(MIDDLE + shell(x) * .52)
    a.rect(x, y0, x, y1, PEARL).rect(x, max(y0, shade), x, y1, PEARL_DARK)
    if 12 < x < 52:
        a.rect(x, y1, x, y1, CYAN)
    deep = max(2, 5 + round(2.2 * math.sin(x * .5) + 1.4 * math.sin(x * .21 + 1)))
    a.rect(x, y0, x, y0 + deep, OAK_LEAVES[3]).rect(x, y0 + deep, x, y0 + deep, OAK_LEAVES[2])
    a.rect(x, y0, x, y0 + max(0, deep - 1 - (1, 3, 1, 2)[x // 6 % 4]), lies(OAK_LEAVES[3]))
for y in range(37, 52):
    r = 12 + round(5 * ((44 - y) / 7) ** 2) if y < 44 else 12 + round(2.5 * ((y - 44) / 7) ** 2)
    a.rect(71 - r, y, 70 + min(r, 13), y, PEARL_DARK)
for x, n in ((5, 12), (9, 20), (14, 8), (57, 9), (84, 12), (89, 17), (92, 8)):
    y0 = round(MIDDLE - shell(x))
    a.rect(x, y0, x, y0 + n, OAK_LEAVES[2]).rect(x, y0 + n + 1, x, y0 + n + 1, LIVE)
for i in range(12):                    # one long window
    r = (4, 2, 1, 1, 0, 0, 0, 0, 1, 1, 2, 4)[i]
    a.rect(14 + r, 21 + i, 53 - r, 21 + i, LAMPLIGHT)
a.rows(15, 21, (                       # the sky as he would have it, a lamp, a plant
    "......................ii..............",
    "......................ii..............",
    "......ss..............ii..............",
    "......ss..........mmmmmmmm............",
    "......nnn...........mmmm........gg....",
    ".nnnnnooonnnnn...............gg.gg....",
    ".n...nooon...n...............ggggg.gg.",
    ".nnnnnooonnnnn................ggggggg.",
    "......nnn.......................ggg...",
    ".................................gg....",
    "..............................ppppp...",
    "..............................ppppp..."), {"i": STEEL_DARK, "m": LIVE, "n": INK, "s": STEEL_DARK, "o": FLAME_HOT, "g": OAK_LEAVES[1], "p": PEARL_DARK})
her(5, a, 30, 27, (".k.k", ".kkkkkkk", "kkkkkkkkk", "kkkkkkkkkd", "..........d"))         # she has found out how one floats
# the way in
a.rect(60, 30, 81, 51, CYAN).rect(61, 29, 80, 29, CYAN).rect(61, 31, 80, 51, PEARL_DARK)
a.rect(63, 21, 78, 27, INK).rect(64, 20, 77, 28, INK)      # what the house has to say to him
a.rows(65, 21, ("..ll....ll..", "..ll....ll..", "............", "...l....l...", "....llll...."), {"l": LIVE})
a.rows(84, 24, (".ll.", "llll", "llll", ".ll."), {"l": LAMPLIGHT})
for x in (84, 87, 90, 93):             # they float too, a hand above the grass
    a.rect(x, 45, x, 45, WHITE_WOOD).rect(x, 46, x + 1, 47, WHITE_WOOD).rect(x, 49, x + 1, 49, CYAN)
crown_of = canopy(33, 15, [(23, 9.4, 8.6, 4.2), (8.6, 9.8, 8, 4), (15.5, 7, 9.6, 5.8)], lies(CHERRY_BLOSSOM[4]), CHERRY_BLOSSOM[2], CHERRY_BLOSSOM[1])
a.rect(76, 8, 78, 14, BARK).rect(78, 8, 78, 14, BARK_DARK).put(crown_of, 61, -2)
for x in (22, 33, 52, 57):             # flowers that are lamps
    y0 = round(MIDDLE - shell(x))
    a.rect(x, y0 - 2, x + 1, y0 - 1, LIVE)
for x, y, w in ((17, 47, 9), (32, 49, 9), (46, 47, 7)):    # and light that lies about
    a.rect(x, y, x + w, y, PEARL).rect(x + 1, y + 1, x + w - 1, y + 1, CYAN)
hang(a, 71, door_f)
piece('FRONT', 5, a.mark(top=(42, 9), eaves=(12, 34), eaves_end=(56, 34), window=(63, 20), window_end=(79, 29)).snow(1))


# ---- The builders' house. The Blue Node is in its cellar, and one sees that only at night. The hats are as large as they
# are on their heads, with a peg for each

NODE, NODE_CORE, CLUB = glow((70, 140, 255)), glow((190, 220, 255)), glow((64, 116, 232), AT_NIGHT)
HAT_WHITE = {'y': (238, 238, 234), 'Y': (255, 255, 255), 'h': (186, 188, 196)}


def node(a, x, y, arms, size=2, joins=NODE):
    """the sign of the house: one that has to do with several others. x, y: its middle"""
    for dx, dy in arms:
        line(a, x, y, x + dx, y + dy, joins)
    for dx, dy in arms:
        a.rect(x + dx - 1, y + dy - 1, x + dx + 1, y + dy + 1, NODE).rect(x + dx, y + dy, x + dx, y + dy, NODE_CORE)
    a.rect(x - size, y - size + 1, x + size, y + size - 1, NODE).rect(x - size + 1, y - size, x + size - 1, y + size, NODE)
    return a.rect(x - 1, y - 1, x + 1, y + 1, NODE_CORE)


def cellar(a, x, y, w, h, frame, what=""):
    """a window on the ground, and what stands before it"""
    a.rect(x - 1, y - 1, x + w, y + h, frame).rect(x, y, x + w - 1, y + h - 1, CLUB)
    pictures = {
        "horn": ("..........k", "kkkkkkkkkkk", ".kk.k.k..kk", "..kkkkk...k"),
        "drum": ("kkk.....kkk", ".k.kkkkk.k.", ".k.kkkkk.k.", ".k.kkkkk.k."),
        "keys": ("kkkkkkkkkk.", "k.k.k.k.kk.", "kkkkkkkkkk.", "k........k.")}
    if what:
        a.rows(x + (w - 11) // 2, y + h - 4, pictures[what], {"k": (22, 26, 52)})
    return a


def with_hats(age, wall, x, y, step, peg, floats=False):
    kinds = []
    for n in range(5):
        a = wall.copy()
        for i in range(4):
            hx = x + i * step
            if floats:
                a.rect(hx + 1, y + 5, hx + 8, y + 5, peg)
            else:
                a.rect(hx + 4, y - 1, hx + 5, y + 1, peg)
            if i < n:
                a.rows(hx, y, HARD_HAT, HAT_KEY if i < 3 else HAT_WHITE)
        kinds.append(a.snow(1))
    piece('YARD_FRONT', age, *kinds)


for age in (0, 1):                     # the tent and the hut stay
    piece('YARD_FRONT', age, *([nothing()] * 5))
    piece('YARD_LEAF', age, nothing())

# 1850: brick, a stepped gable, and three gas globes behind blue glass
GREEN_DOOR, GREEN_DARK, GREEN_LIGHT = (38, 96, 74), (28, 72, 56), (68, 134, 106)
door_y = Drawing(18, 20).rect(0, 0, 17, 19, GREEN_DOOR).rect(17, 0, 17, 19, GREEN_DARK).rect(8, 0, 9, 19, GREEN_DARK)
for x in (2, 11):
    door_y.rect(x, 2, x + 4, 8, LAMPLIGHT).rect(x, 12, x + 4, 17, GREEN_DARK).rect(x, 17, x + 4, 17, GREEN_LIGHT)
door_y.rect(7, 9, 7, 12, GILT).rect(10, 9, 10, 12, GILT)
leaf('YARD_LEAF', 2, door_y)
a = Drawing(94, 50)
a.rect(2, 18, 91, 49, BRICK).rect(87, 18, 91, 49, BRICK_DARK)
for i, (x0, x1) in enumerate(((13, 28), (9, 32), (5, 36), (1, 40))):                   # the steps
    a.rect(x0 + 1, 3 + i * 4, x1 - 1, 18, BRICK).rect(x0, 2 + i * 4, x1, 2 + i * 4, STONE)
a.rect(17, 0, 24, 1, STONE).rect(20, 0, 21, 0, GILT)
for y in range(9, 18):
    for x in range(40, 92):
        joint = (y - 9) % 4 == 3 and x % 16
        a.rect(x, y, x, y, lies(SOOT_LIGHT if joint else SOOT) if y < 14 + (0, 2, 1, 3)[x // 8 % 4] else SOOT_LIGHT if joint else SOOT)
for x in range(44, 72, 4):
    a.rect(x, 8, x + 2, 8, IRON).rect(x + 1, 7, x + 1, 7, IRON)
a.rect(76, 4, 86, 14, BRICK).rect(84, 4, 86, 14, BRICK_DARK).rect(75, 4, 87, 5, STONE).rect(77, 1, 79, 3, POT).rect(82, 1, 84, 3, POT)
a.rect(40, 18, 93, 19, STONE)
a.disc(21, 13, 5.4, STONE).disc(21, 13, 4.4, LAMPLIGHT).rect(16, 14, 26, 19, STONE).rect(17, 14, 25, 17, LAMPLIGHT).rect(17, 13, 25, 13, STONE)
for x, y in ((6, 24), (4, 36), (34, 34), (36, 45), (58, 34), (83, 29), (80, 22), (4, 45)):
    a.rect(x, y, x + 3, y, BRICK_DARK)
a.rect(8, 27, 33, 28, STONE).rect(10, 29, 31, 49, STONE).rect(31, 29, 31, 49, (182, 170, 148))
a.rect(34, 21, 38, 21, IRON).rect(38, 21, 38, 24, IRON)
node(a, 38, 28, ((-3, 6), (3, 6)), 3, IRON)
a.rect(36, 24, 40, 24, GILT)
a.rect(43, 22, 86, 22, IRON)
for x, what in ((46, 0), (67, 1)):
    glass(a, x, 30, 16, 9, STONE, (7,)).rect(x - 2, 40, x + 17, 40, STONE)
a.rows(46, 30, ("ii...s..", "ii...s.i", "iw...siI", ".w..sssI", ".w..sss.", ".w......"), {"i": IRON, "I": IRON, "w": WOOD, "s": STEEL_DARK})        # tools on their hooks
a.rows(55, 32, ("..g....", ".gsg...", "..g....", ".gg....", "..gg...", ".ggggg.", ".ggggg."), {"g": GRASS[0], "s": PINK})
gear(a, 71, 35, 2, GILT, HOLE)
a.rect(76, 31, 81, 38, (244, 236, 208)).rect(77, 32, 80, 32, BLUE_DOOR).rect(77, 34, 79, 34, BLUE_DOOR).rect(77, 36, 80, 36, BLUE_DOOR)
cellar(a, 45, 44, 18, 5, STONE, "keys")
cellar(a, 66, 44, 18, 5, STONE, "horn")
hang(a, 21, door_y).mark(smoke=(80, 1), eaves=(41, 20), eaves_end=(92, 20))
with_hats(2, a, 43, 23, 11, GILT)

# 1950: the hut, grown up. The kettle is still on
HUT_BLUE, HUT_DARK = (70, 110, 170), (52, 84, 138)
door_y = Drawing(18, 20).rect(0, 0, 17, 19, HUT_BLUE).rect(17, 0, 17, 19, HUT_DARK).disc(8.5, 6, 4.4, CHROME).disc(8.5, 6, 3.4, LAMPLIGHT)
door_y.rect(1, 11, 2, 13, CHROME).rect(0, 17, 16, 19, CHROME)
leaf('YARD_LEAF', 3, door_y)
a = Drawing(94, 48)
a.rect(3, 19, 90, 47, MINT).rect(86, 19, 90, 47, MINT_DARK).rect(3, 36, 90, 44, CREAM).rect(86, 36, 90, 44, CREAM_DARK).rect(3, 19, 90, 20, MINT_DARK)
a.rect(3, 45, 90, 47, None)
for x in (3, 34, 56, 78):              # on blocks, for only one summer
    a.rect(x, 45, x + 8, 47, GRANITE_LIGHT).rect(x + 7, 45, x + 8, 47, GRANITE)
a.rect(4, 14, 89, 14, lies(TAR)).rect(1, 15, 92, 17, CREAM).rect(0, 16, 93, 17, CREAM).rect(0, 17, 93, 17, CREAM_DARK).rect(2, 18, 91, 18, NEON_PINK)
a.rect(76, 4, 76, 13, STEEL).rect(70, 4, 82, 4, STEEL).rect(72, 7, 80, 7, STEEL).rect(74, 10, 78, 10, STEEL)
for x in (13, 29):                     # the sign, on two poles
    a.rect(x, 11, x, 13, CHROME_DARK)
node(a, 21, 8, ((-8, 2), (8, 2), (0, -7)), 3)
a.rect(9, 26, 32, 47, CREAM).rect(32, 26, 32, 47, CREAM_DARK).rect(9, 23, 32, 25, CHROME).rect(9, 25, 32, 25, CHROME_DARK)
a.rect(40, 22, 86, 22, CHROME)
glass(a, 39, 31, 45, 10, CHROME, (14, 30))
a.rect(39, 39, 52, 40, CREAM_DARK).rows(41, 32, (          # it is on
    "...rrr...",
    "..r...r..",
    "..rrrrr.r",
    ".rrrrrrrr",
    ".rrrrrrr.",
    ".rrrrrrr.",
    "..ddddd.."), {"r": RED, "d": RED_DARK})
a.rows(58, 31, (                       # and so is this
    "..ppppp..",
    ".pvyyyvp.",
    "pvywwwyvp",
    "pvywwwyvp",
    "pvykkkyvp",
    "pvywkwyvp",
    "pvykkkyvp",
    "pvywwwyvp",
    "pvvvvvvvp",
    "pdddddddp"), {"p": NEON_PINK, "v": BARK, "y": FLAME_HOT, "w": WHITE_WOOD, "k": STEEL_DARK, "d": BARK_DARK})
a.rows(71, 34, ("...ss...", "..scsc..", "...ss...", "wwwwwwww", ".w....w.", ".w....w.", ".w....w."), {"s": STEEL_DARK, "c": CHROME, "w": WOOD})
cellar(a, 44, 45, 11, 3, GRANITE)
cellar(a, 66, 45, 11, 3, GRANITE)
hang(a, 21, door_y).mark(steam=(49, 33), eaves=(1, 19), eaves_end=(91, 19))
with_hats(3, a, 41, 23, 11, CHROME_DARK)

# 2026: two containers, one across the other
door_y = Drawing(18, 20).rect(0, 0, 17, 19, ANTHRACITE).rect(1, 1, 15, 18, PANE_DARK).rect(1, 1, 6, 4, PANE).rect(1, 5, 4, 8, PANE).rect(1, 9, 2, 11, PANE).rect(2, 13, 2, 16, LED)
door_y.rect(8, 7, 12, 11, NODE).rect(9, 8, 11, 10, PANE_DARK)
leaf('YARD_LEAF', 4, door_y)
a = Drawing(94, 52)
a.rect(2, 26, 80, 51, CEDAR).rect(74, 26, 80, 51, CEDAR_DARK).rect(1, 25, 93, 26, ANTHRACITE).rect(2, 51, 80, 51, ANTHRACITE)
for x in range(38, 74, 6):
    a.rect(x, 27, x, 50, CEDAR_DARK)
a.rect(24, 5, 92, 24, RENDER).rect(86, 5, 92, 24, RENDER_DARK).rect(23, 4, 93, 4, lies(ANTHRACITE)).rect(24, 23, 85, 24, RENDER_DARK).rect(91, 27, 91, 51, ANTHRACITE)
glass(a, 29, 9, 52, 11, ANTHRACITE, (16, 33))
a.rows(30, 11, ("..cc..c.......", "...cccc..c.c..", "..c.c.cc.ccc..", "....cc...ccc..", "...bbbb..bbb..", "...bbbb..bbb..", "tttttttttttttt", "t............t", "t............t"), {"c": GRASS[1], "b": RENDER_DARK, "t": CEDAR_DARK})
a.rows(47, 10, ("kkkkkk........", "kooook..kkkk..", "kooook..kook..", "kkkkkk..kook..", "kooook..kkkk..", "kooook..kook..", "kooook..kook..", "kkkkkk..kkkk..", "k....k..k..k..", "k....k..k..k.."), {"k": ANTHRACITE, "o": (120, 126, 136)})                # what they rehearse with
a.rect(64, 11, 73, 16, SCREEN).rows(65, 12, ("n.n..n.n", "n.nn.nnn", "nnnnnnnn", "nnnnnnnn"), {"n": NODE}).rect(63, 18, 78, 18, CEDAR_DARK).rect(68, 17, 69, 17, ANTHRACITE).rect(64, 19, 64, 19, CEDAR_DARK).rect(77, 19, 77, 19, CEDAR_DARK)
for x in range(3, 22, 5):              # a garden on the lower one
    a.rows(x, 19, ("..g..", ".glg.", "gglgg", ".ggg.", ".ggg."), {"g": GRASS[0], "l": lies(GRASS[2])})
a.rect(2, 23, 22, 24, ANTHRACITE)
a.rect(10, 29, 33, 30, ANTHRACITE).rect(11, 31, 11, 51, ANTHRACITE).rect(30, 31, 30, 51, ANTHRACITE).rect(12, 31, 29, 31, LED)
a.rect(37, 28, 73, 28, LED)
node(a, 85, 35, ((-3, 6), (3, 6), (0, -7)), 3)
glass(a, 40, 37, 32, 7, ANTHRACITE, (15,))
a.rows(41, 38, ("........cc...", ".wwwwwwwcc.s.", ".w.....w...s.", ".w.r.r.w..sss", "tttttttttttttt", "t............t"), {"w": STEEL_DARK, "c": CODE, "r": RED, "s": STEEL, "t": CEDAR_DARK})       # it prints a wall. A small one, so far
a.rows(57, 37, (".kk......kk...", "kook....kook..", ".kk......kk...", ".k........k...", ".k..kkkk..k...", "kkk.kook.kkk..", "kkk.kkkk.kkk.."), {"k": ANTHRACITE, "o": RENDER_DARK})
cellar(a, 41, 47, 13, 4, ANTHRACITE, "drum")
cellar(a, 57, 47, 13, 4, ANTHRACITE, "horn")
hang(a, 21, door_y).mark(light=(50, 28), eaves=(24, 27), eaves_end=(80, 27))
with_hats(4, a, 35, 30, 10, ANTHRACITE)

# 2150: a shell that has come down on the grass, and two who sleep on it
LAGOON = (70, 128, 138)
door_y = Drawing(18, 20).rect(0, 0, 17, 19, LAGOON).rect(17, 0, 17, 19, (52, 100, 112)).rect(3, 3, 14, 3, CYAN).rect(3, 16, 14, 16, CYAN).rect(7, 8, 10, 11, NODE).rect(8, 9, 9, 10, NODE_CORE)
leaf('YARD_LEAF', 5, door_y)
a = Drawing(94, 50)
for x in range(94):
    u = abs(x - 46.5) / 47
    y0 = 50 - round(39 * max(0, 1 - u ** 2.8) ** (1 / 2.8))
    a.rect(x, y0, x, 49, PEARL).rect(x, max(y0, 39 - round(9 * u)), x, 49, PEARL_DARK)
    deep = 5 + round(2 * math.sin(x * .46) + 1.6 * math.sin(x * .19 + 2))
    a.rect(x, y0, x, y0 + deep, GRASS[1]).rect(x, y0 + deep, x, y0 + deep, GRASS[0]).rect(x, y0, x, y0 + max(0, deep - 3 - (0, 2, 1, 2)[x // 6 % 4]), lies(GRASS[1]))
for x in (28, 54):                     # their places, and they in them
    a.rect(x, 9, x + 17, 10, PEARL_DARK).rect(x + 2, 11, x + 15, 11, STEEL_DARK)
    a.rows(x + 1, 3, (
        "iii..........iii",
        ".i............i.",
        ".i...pppppp...i.",
        "pppppppppppppppp",
        "..ppppllllpppp..",
        "....PPPPPPPP...."), {"i": STEEL_DARK, "p": PEARL, "P": PEARL_DARK, "l": LIVE if x == 28 else CYAN})
a.rect(10, 28, 31, 49, CYAN).rect(11, 27, 30, 27, CYAN).rect(11, 29, 30, 49, PEARL_DARK)
for i in range(8):                     # the window. It plays by itself
    r = (3, 1, 0, 0, 0, 0, 1, 3)[i]
    a.rect(39 + r, 34 + i, 82 - r, 34 + i, LAMPLIGHT)
a.rows(43, 35, (
    "...........n......nnnnnnnnn...m..m..",
    "nnnnnnnnnnnn......n.n.n.n.n..mm.mm..",
    ".nn.n.n...nn......nnnnnnnnn.........",
    "..nnnnn....n......n.......n...m.....",
    "..................n.......n..mm....."), {"n": (40, 92, 190), "m": BLUE_DOOR})
node(a, 21, 20, ((-7, 3), (7, 3), (0, -6)), 2)
for x in (6, 88):
    y0 = 50 - round(39 * (1 - (abs(x - 46.5) / 47) ** 2.8) ** (1 / 2.8))
    a.rect(x, y0 + 4, x, y0 + 13, GRASS[0]).rect(x, y0 + 14, x, y0 + 14, LIVE)
a.rect(38, 46, 83, 46, NODE)
hang(a, 21, door_y).mark(light=(60, 46), eaves=(32, 28), eaves_end=(88, 28))
with_hats(5, a, 40, 25, 11, LIVE, floats=True)
