"""HOUSE: his home, once for each age. The door is the cottage's in every one of them, and the mark `door` is its foot. The
cottage has it in the middle; the other five have it at DOOR, in their right third, and what one should see is near it:
the round glass cuts the rest. GOAT stands with the middle of its feet on the mark `top` of the first house and the last."""
from town_kit import *  # noqa: F403

DOOR = 43                              # its left edge; it is 6 wide with its shadow, and 11 high
COTTAGE = old('COTTAGE')

try:
    snowy, dry                         # of town_kit.py: colours snow lies on, and colours it never does
except NameError:                      # until the renderer knows them: all edges are white then, and nothing else
    def snowy(color, shade=False):
        return color

    def dry(color):
        return color


def lies(color, shade=False):
    """the same colour to the eye, but it turns white in winter. For what lies open to the sky and is
    flat enough: slates, thatch, moss, the lit side of a crown. Never a wall, a pot or the weathercock"""
    r, g, b = color
    return snowy((r, g, b + 1 if b < 255 else 254), shade)


def sheltered(color):
    """the same colour again, under a roof"""
    r, g, b = color
    return dry((r, g, b + 2 if b < 254 else 253))


def door(a, y):
    """the orange one, as it has always been, down to row y"""
    for j in range(11):
        for i in range(6):
            c = COTTAGE.cells[14 + j][21 + i]
            if 1 <= i <= 4 or j:
                a.rect(DOOR + i, y - 10 + j, DOOR + i, y - 10 + j, c)
    return a.mark(door=(DOOR + 2, y))


def panes(a, x, y, w, h, frame, across=(), down=()):
    """a window: the frame goes around x, y, w, h"""
    a.rect(x - 1, y - 1, x + w, y + h, frame).rect(x, y, x + w - 1, y + h - 1, LAMPLIGHT)
    for i in across:
        a.rect(x + i, y, x + i, y + h - 1, frame)
    for j in down:
        a.rect(x, y + j, x + w - 1, y + j, frame)
    return a


def along(points, x):
    """the height at x of a line through these points, soft between them"""
    for (x0, y0), (x1, y1) in zip(points, points[1:]):
        if x0 <= x <= x1:
            k = (x - x0) / (x1 - x0)
            return y0 + (y1 - y0) * k
    return points[0][1] if x < points[0][0] else points[-1][1]


# ---- The goat. It chews what it stands on

COAT, COAT_DARK = WOOL, WOOL_DARK
MANE, MANE_DARK = (132, 84, 58), (98, 60, 44)              # dark at both ends and white between: it is seen on snow and before the moon
G = {"w": COAT, "d": COAT_DARK, "b": MANE, "c": MANE_DARK, "e": COAT, "h": BARK_LIGHT, "k": SHEEP_FACE, "n": (224, 176, 164), "s": GRASS[2]}
up = Drawing(13, 11).rows(0, 0, (
    "......hh.....",
    ".......hh....",
    ".......bbc...",
    ".....ccbkbe..",
    "c......bbbnn.",
    "bbbwwwbbb.sss",
    "bbbwwwbbbc...",
    "cbbwwwbbbc...",
    "ccbwwddbcc...",
    ".b.c...b.c...",
    ".k.k...k.k..."), G)
down = Drawing(13, 11).rows(0, 0, (
    ".............",
    ".............",
    ".............",
    ".......hh....",
    "c.......hh...",
    "bbbwwwb..hh..",
    "bbbwwwbbccbbb",
    "cbbwwwbbbbbkb",
    "ccbwwddbc..be",
    ".b.c...b.c.bn",
    ".k.k...k.k.ss"), G)
piece('GOAT', ALL, up, down, every=900)


# ---- A, 1650. Mostly roof

DAUB, DAUB_DARK = (176, 140, 92), (140, 108, 70)
HOLE = (52, 36, 28)
a = Drawing(58, 20)
over = ((8, 19), (11, 15), (16, 10), (20, 7), (21, 5), (32, 5), (33, 3), (36, 1), (42, 1), (47, 2), (51, 5), (55, 9), (57, 13))
under = ((29, 20), (31, 18), (34, 13), (38, 9), (41, 7), (50, 7), (53, 9), (55, 12), (57, 13))
a.rect(31, 7, 54, 19, DAUB).rect(52, 7, 54, 19, DAUB_DARK)
for x in (41, 50, 54):
    a.rect(x, 7, x, 19, WOOD_DARK)
a.rect(35, 12, 39, 15, HOLE).rect(35, 15, 39, 15, FLAME).rect(36, 14, 38, 14, FLAME_HOT).rect(37, 13, 37, 13, FLAME)
a.rect(34, 16, 40, 16, WOOD_DARK)
for x in range(8, 58):
    y0, y1 = round(along(over, x)), min(19, round(along(under, x)) - (x % 5 == 2 and 31 < x < 55))
    for y in range(y0, y1 + 1):
        deep = y - y0
        c = STRAW_DARK if x > 52 or y == y1 and x > 30 or deep % 4 == 3 and (x + deep) % 7 > 1 else STRAW
        # snow lies along the slope, thick over the ridge and in tongues down to the ground
        thick = (5 if 18 < x < 50 else 3) + (0, 1, 1, 0, -1, 0, 2, 1)[x // 2 % 8]
        a.rect(x, y, x, y, lies(c, x > 52) if deep < min(thick, y1 - y0) else c)
a.rect(22, 5, 32, 5, STRAW_DARK).rect(24, 6, 27, 6, STRAW_DARK).rect(30, 6, 31, 6, STRAW_DARK)       # here it has been eating
a.rect(31, 17, 40, 19, WOOD_DARK)      # his wood, the ends of it
for x, y in ((35, 17), (38, 17), (32, 19), (35, 19), (38, 19)):
    a.rect(x, y, x + 1, y, SAND if y == 17 else SAND_DARK)
for x in (36, 45):                     # what holds the ridge down
    a.rect(x, 1, x, 2, WOOD).rect(x - 1, 0, x - 1, 0, WOOD).rect(x + 1, 0, x + 1, 0, WOOD)
a.rect(39, 1, 42, 2, HOLE)
door(a, 18).rect(DOOR - 1, 19, DOOR + 6, 19, (146, 148, 146))
piece('HOUSE', 0, a.mark(smoke=(40, 0), top=(26, 5), eaves=(39, 10), eaves_end=(55, 13)).snow(1))


# ---- B, 1750. The cottage, and a cock on it that looks to and fro

GILT = (214, 170, 80)
cock = Drawing(8, 7).rows(0, 0, (
    ".ii..g..",
    "i.ii.ii.",
    "i.iiiiii",
    "..iiiii.",
    "...iii..",
    "...i....",
    ".iiiii.."), {"i": IRON, "g": GILT})
village = Drawing(48, 26).put(COTTAGE, 0, 0)
for y, row in enumerate(COTTAGE.cells):
    for x, c in enumerate(row):
        slates = 2 <= y <= 9 + (1, 0, 0, 2, 1, 0, 1, 2, 0, 0, 1)[x // 3 % 11] and c is not None
        if slates or y == 21 and x in (*range(8, 16), *range(30, 38)):          # and what grows in the window boxes
            village.rect(x, y, x, y, lies(c))
both = []
for c, x in ((cock, 13), (cock.flipped(), 12)):            # it turns on its rod
    both.append(Drawing(48, 31).put(village, 0, 5).put(c, x, 0).mark(door=(23, 29), smoke=(35, 5), eaves=(5, 18), eaves_end=(44, 18)).snow(1))
piece('HOUSE', 1, *both, every=3400)


# ---- C, 1850. Tall and narrow, and everything has a finial

BRICK, BRICK_DARK, SOOT, SOOT_LIGHT = (150, 70, 56), (112, 50, 44), (62, 62, 72), (86, 88, 100)
STONE = IVORY_DARK
GAS = glow((214, 255, 190))
POT = (176, 112, 78)
a = Drawing(58, 42)
a.rect(47, 3, 54, 16, BRICK).rect(53, 3, 54, 16, BRICK_DARK).rect(46, 3, 55, 3, STONE).rect(47, 6, 54, 6, BRICK_DARK)
for x in (47, 50, 53):
    a.rect(x, 0, x + 1, 2, POT).rect(x + 1, 0, x + 1, 2, (138, 84, 60))
a.rect(24, 17, 55, 41, BRICK).rect(53, 17, 55, 41, BRICK_DARK)
for y in range(8, 18):                 # the roof, and the iron on its ridge
    a.rect(28, y, 54 + (y - 8) // 4, y, SOOT if y % 3 else SOOT_LIGHT)
    for x in range(28, 55 + (y - 8) // 4):
        if y < 15 + (0, 1, 0, 2, 2, 1, 0, 1)[x // 3 % 8]:
            a.rect(x, y, x, y, lies(SOOT if y % 3 else SOOT_LIGHT))
for x in range(37, 46, 2):
    a.rect(x, 7, x, 7, IRON)
for y in range(3, 18):                 # the gable over the bay
    r = round((y - 3) * .62)
    a.rect(31 - r, y, 31 + r, y, STONE)
    if r > 1:
        a.rect(31 - r + 2, y, 31 + r - 2, y, BRICK)
a.rect(31, 0, 31, 3, IRON).rect(31, 1, 31, 1, GILT)
a.rect(30, 10, 32, 13, STONE).rect(29, 11, 33, 12, STONE).rect(30, 11, 32, 12, LAMPLIGHT)
a.rect(22, 18, 40, 18, STONE).rect(24, 28, 55, 28, STONE).rect(24, 40, 55, 41, (120, 122, 124))
for x, w in ((26, 4), (33, 4), (44, 5)):                   # sashes, with a stone over and a stone under
    a.rect(x - 1, 20, x + w, 20, STONE).rect(x, 21, x + w - 1, 25, LAMPLIGHT).rect(x - 1, 26, x + w, 26, STONE)
    a.rect(x, 23, x + w - 1, 23, IVORY)
a.rect(23, 29, 39, 41, BRICK).rect(22, 28, 40, 29, SOOT).rect(22, 28, 40, 28, lies(SOOT)).rect(23, 30, 39, 38, IVORY).rect(22, 39, 40, 39, STONE)
for x, w in ((24, 3), (28, 7), (36, 3)):                   # the bay window, a fern in it
    a.rect(x, 31, x + w - 1, 38, LAMPLIGHT).rect(x, 33, x + w - 1, 33, IVORY)
a.rows(29, 35, (".g.g.", "g.g.g", ".ggg.", "..p.."), {"g": GRASS[0], "p": POT})
door(a, 39).rect(DOOR - 1, 28, DOOR - 1, 39, STONE).rect(DOOR + 6, 28, DOOR + 6, 39, STONE)
a.rect(DOOR - 2, 26, DOOR + 7, 26, STONE).rect(DOOR, 27, DOOR + 5, 28, GAS).rect(DOOR + 2, 27, DOOR + 3, 27, GAS)
a.rect(DOOR - 1, 40, DOOR + 6, 40, STONE).rect(DOOR - 2, 41, DOOR + 7, 41, STONE)
a.rect(52, 30, 52, 30, IRON).rect(51, 31, 53, 31, IRON).rect(51, 32, 53, 34, GAS).rect(52, 35, 52, 36, IRON)
for x in range(11, 23):                # the winter garden, near enough to be seen from where he waves
    u = (x - 16.5) / 6.4
    y0 = 25 + round(6 * (1 - math.sqrt(max(0, 1 - u * u))))
    a.rect(x, y0, x, 38, IRON if x in (11, 14, 19, 22) else LAMPLIGHT).rect(x, y0, x, y0, IRON)
a.rect(11, 31, 22, 31, IRON).rect(11, 39, 22, 41, BRICK).rect(11, 39, 22, 39, STONE)
a.rect(16, 22, 17, 24, IRON).rect(16, 22, 17, 22, GILT)
a.rows(12, 33, (                       # and what grows in it
    "..gg.gg...",
    ".g..g..g..",
    "....t...p.",
    "....t..pgp",
    ".p..t...g.",
    "ggg.t..gg."), {"g": GRASS[0], "t": BARK, "p": PINK})
piece('HOUSE', 2, a.mark(smoke=(50, 0), eaves=(40, 18), eaves_end=(55, 18)).snow(1))


# ---- D, 1950. Long and low

MINT, MINT_DARK, CREAM, CREAM_DARK = (168, 220, 200), (124, 180, 164), (244, 236, 208), (212, 202, 174)
TAR, CHROME = (60, 62, 70), (176, 180, 188)
NEON_PINK = glow((255, 96, 150))
TV = glow((170, 214, 255), AT_NIGHT)
ROSE, ROSE_DARK = (244, 186, 192), (206, 142, 156)
a = Drawing(58, 24)
a.rect(20, 9, 56, 22, MINT).rect(55, 9, 56, 22, MINT_DARK).rect(20, 23, 55, 23, CREAM_DARK)
for y in (18, 20):                     # fast, for a house
    a.rect(50, y, 56, y, CREAM)
a.rect(36, 1, 41, 21, CREAM).rect(40, 1, 41, 21, CREAM_DARK).rect(35, 1, 42, 1, CREAM_DARK)
for y in range(4, 21, 4):
    a.rect(37, y, 38, y, CREAM_DARK)
    if y < 20:
        a.rect(38, y + 2, 39, y + 2, CREAM_DARK)
a.rect(2, 6, 34, 6, lies(TAR)).rect(43, 6, 55, 6, lies(TAR)).rect(1, 7, 56, 8, CREAM).rect(0, 7, 57, 7, CREAM).rect(0, 8, 57, 8, CREAM_DARK).rect(1, 9, 56, 9, NEON_PINK)
for x in (2, 18):
    a.rect(x, 10, x, 23, CHROME)
panes(a, 22, 12, 12, 6, CREAM)
a.rect(22, 12, 23, 17, ROSE).rect(32, 12, 33, 17, ROSE)
a.rows(25, 12, ("..b.b.", "...b..", "wwwwww", "wvvvvw", "wvvvvw", "wwwwww"), {"b": TAR, "w": WOOD, "v": TV})       # something is on
a.rect(21, 20, 34, 21, CREAM_DARK).rect(21, 20, 34, 20, CREAM)
for x, h, c in ((22, 1, 1), (23, 2, 2), (25, 1, 1), (26, 1, 2), (28, 2, 1), (29, 1, 2), (31, 1, 1), (32, 2, 2), (33, 1, 1)):
    a.rect(x, 20 - h, x, 19, GRASS[c])
a.rows(50, 11, (".ccc.", "cgggc", "cgggc", "cgggc", ".ccc."), {"c": CHROME, "g": LAMPLIGHT})
door(a, 22).rect(DOOR - 1, 23, DOOR + 6, 23, IVORY)
a.rect(27, 0, 27, 6, STEEL).rect(23, 0, 31, 0, STEEL).rect(24, 2, 30, 2, STEEL).rect(25, 4, 29, 4, STEEL)
a.rows(3, 16, (                        # his car
    "....ccccc......",
    "r..cggcggc.....",
    "rr.cggcggcc....",
    "rrrrrrrrrrrrrl.",
    "rrrrrrrrrrrrrrr",
    "sdskkddddskksss",
    "..kskk...kskk..",
    "...kk.....kk..."), {"c": sheltered(CREAM), "g": LAMPLIGHT, "r": sheltered(ROSE), "d": ROSE_DARK, "s": sheltered(CHROME), "k": BLACK, "l": FLAME_HOT})
piece('HOUSE', 3, a.mark(smoke=(38, 1), eaves=(2, 10), eaves_end=(55, 10)).snow(1))


# ---- E, 2026. Two boxes, one pushed aside

RENDER, RENDER_DARK, CEDAR, CEDAR_DARK = (240, 240, 236), (198, 202, 206), (150, 118, 92), (114, 88, 70)
SLATE_GREY, PANE, PANE_DARK = (52, 56, 64), (150, 190, 214), (96, 140, 170)
LED = glow((220, 236, 255))
a = Drawing(58, 38)
a.rect(27, 20, 55, 36, CEDAR).rect(53, 20, 55, 36, CEDAR_DARK)
for y in range(22, 36, 3):
    a.rect(27, y, 55, y, CEDAR_DARK)
a.rect(15, 6, 43, 19, RENDER).rect(41, 6, 43, 19, RENDER_DARK).rect(15, 19, 56, 19, SLATE_GREY)
a.rect(18, 9, 39, 17, LAMPLIGHT).rect(24, 9, 24, 17, SLATE_GREY).rect(33, 9, 33, 17, SLATE_GREY)
a.rect(39, 9, 39, 17, RENDER_DARK)
for x, h in ((27, 2), (30, 3)):        # lamps over a table
    a.rect(x, 9, x, 8 + h, SLATE_GREY).rect(x - 1, 9 + h, x + 1, 9 + h, (250, 240, 210))
a.rect(25, 15, 32, 15, CEDAR_DARK).rect(26, 16, 26, 17, CEDAR_DARK).rect(31, 16, 31, 17, CEDAR_DARK)
a.rows(34, 11, ("wwwww", "bgrgb", "wwwww", "rbgbr", "wwwww", "gb.rb", "wwwww"), {"w": CEDAR_DARK, "b": PANE_DARK, "g": GRASS[1], "r": (196, 92, 90)})
a.rows(19, 12, (".g.g", "g.gg", ".gg.", "..g.", ".rr.", ".rr."), {"g": OAK_LEAVES[2], "r": SLATE_GREY})
a.rect(17, 20, 26, 20, LED).rect(16, 20, 16, 37, SLATE_GREY)
for x in range(17, 36, 8):             # the roof that makes the light
    for i in range(4):
        a.rect(x + i, 5 - i, x + i + 4, 5 - i, (44, 84, 160) if i < 3 else (106, 155, 204))
a.rect(45, 15, 55, 18, PANE).rect(45, 15, 55, 15, PANE_DARK)
a.rect(50, 11, 50, 17, BARK).rows(46, 5, (
    "..hhhl...",
    ".hhhhlll.",
    "hhlhhlld.",
    "hllllhlld",
    "llhhllldd",
    "llllllddd",
    ".lldldd..",
    "...ddd..."), {"h": lies(OAK_LEAVES[4]), "l": OAK_LEAVES[3], "d": OAK_LEAVES[2]})
a.rect(48, 16, 52, 18, SLATE_GREY).rect(48, 16, 52, 16, lies(SLATE_GREY)).rect(50, 15, 50, 16, BARK)
panes(a, 29, 23, 11, 13, SLATE_GREY)
for i in range(5):                     # the stairs
    a.rect(30 + i * 2, 34 - i * 2, 31 + i * 2, 34 - i * 2, CEDAR_DARK)
a.rect(34, 23, 34, 35, SLATE_GREY)
door(a, 36).rect(DOOR - 2, 37, DOOR + 7, 37, RENDER_DARK).rect(51, 25, 51, 34, LED)
a.rect(21, 21, 21, 24, sheltered(STEEL))          # a chair to swing in
a.rows(18, 25, (
    "..ccc..",
    ".cdddc.",
    "cdddddc",
    "cdddddc",
    "cwwwwdc",
    "cwwwwwc",
    ".ccccc."), {"c": sheltered(SAND_DARK), "d": SLATE_GREY, "w": sheltered(RENDER)})
piece('HOUSE', 4, a.mark(eaves=(16, 20), eaves_end=(55, 20)).snow(1))


# ---- F, 2150. A garden with a house under it, in the air

PEARL, PEARL_DARK, CYAN = (244, 240, 248), (206, 204, 222), glow((120, 236, 250))
LIVE = glow((150, 255, 200))
a = Drawing(58, 45)
MIDDLE = 24


def shell(x):
    u = abs(x - 29) / 27.5
    return 10.8 * max(0, 1 - u ** 2.6) ** (1 / 2.6) if u < 1 else 0


for x in range(2, 57):
    y0, y1 = round(MIDDLE - shell(x)), round(MIDDLE + shell(x))
    a.rect(x, y0, x, y1, PEARL).rect(x, max(y0, round(MIDDLE + shell(x) * .55)), x, y1, PEARL_DARK)
    if abs(x - 29) < 17:
        a.rect(x, y1, x, y1, CYAN)
    y1 = y0 + max(1, 3 + round(1.4 * math.sin(x * .8) + math.sin(x * .33)))
    a.rect(x, y0, x, y1, OAK_LEAVES[3]).rect(x, y1, x, y1, OAK_LEAVES[2])
    a.rect(x, y0, x, min(y1 - 1, y0 + (1, 1, 0, 1, 2, 1, 0)[x // 3 % 7]), lies(OAK_LEAVES[3]))
for x, n in ((5, 9), (8, 15), (12, 5), (40, 7), (51, 8), (53, 14)):
    y0 = round(MIDDLE - shell(x))
    a.rect(x, y0, x, y0 + n, OAK_LEAVES[2]).rect(x, y0 + n + 1, x, y0 + n + 1, LIVE)
for i in range(6):                     # a long round window
    r = (2, 1, 0, 0, 1, 2)[i]
    a.rect(15 + r, 21 + i, 36 - r, 21 + i, LAMPLIGHT)
a.rows(18, 21, (                       # a lamp, and something that likes it there
    "..t........gg...",
    "..t.....gg.g.gg.",
    ".mmm...g..ggg..g",
    ".......g...g....",
    "...........g....",
    "..........ppp..."), {"t": STEEL_DARK, "m": LIVE, "g": OAK_LEAVES[1], "p": PEARL_DARK})
door(a, 32)
for x, y in ((DOOR - 1, 34), (DOOR + 2, 38), (DOOR - 1, 42)):              # the way up, a step at a time
    a.rect(x, y, x + 7, y, PEARL).rect(x + 1, y + 1, x + 6, y + 1, CYAN)
crown_of = Drawing(20, 14)
crown(crown_of, [(14.2, 8, 4.6, 2.7), (5, 8.2, 4.4, 2.5), (9.6, 6.6, 6.4, 3.3)], CHERRY_BLOSSOM, 44)       # low and wide: higher up the dark under the clock greys it
for y, row in enumerate(crown_of.cells):                   # snow on what the light falls on; under it it blooms on
    for x, c in enumerate(row):
        if c in (CHERRY_BLOSSOM[3], CHERRY_BLOSSOM[4]) or c == CHERRY_BLOSSOM[2] and y < 7:
            crown_of.rect(x, y, x, y, lies(c, c == CHERRY_BLOSSOM[2]))
a.rect(47, 9, 48, 16, BARK).rect(48, 9, 48, 16, BARK_DARK).put(crown_of, 38, 2)
for x in (17, 34, 38, 54):         # flowers that are lamps
    y0 = round(MIDDLE - shell(x))
    a.rect(x, y0 - 1, x, y0 - 1, LIVE)
piece('HOUSE', 5, a.mark(top=(26, 13), eaves=(4, 29), eaves_end=(54, 29)).snow(1))
