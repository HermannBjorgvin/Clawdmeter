"""POST: his mailbox. FENCE: three of them in a row (FENCE_DOWN: the same, fallen). LETTERS: one to four of them piled
at the box. PATH: what he walks on, seen from above: up to 16 x 4 cells of the ground, each 4 x 4 of Clawd's pixels. The
first row is the far edge, the last one the edge towards us; it repeats along the path."""
from town_kit import *  # noqa: F403

SPLIT = (164, 122, 80)                 # the pale inside of split wood
CHROME, CHROME_LIGHT, CHROME_DARK = (176, 180, 188), (214, 218, 226), (122, 126, 136)
MINT, MINT_DARK = (168, 220, 200), (126, 176, 160)
CREAM = (244, 236, 208)
TAR = (60, 62, 70)
BRICK, BRICK_DARK = (150, 70, 56), (112, 50, 44)
BRASS_C = (214, 170, 80)
STONE = (150, 144, 134)
CEDAR, CEDAR_DARK = (150, 118, 92), (114, 88, 70)
RENDER, RENDER_DARK = (240, 240, 236), (196, 196, 192)
ANTHRACITE = (52, 56, 64)
CARD, CARD_DARK, TAPE_C = (178, 146, 104), (142, 114, 80), (222, 206, 166)
PEARL, PEARL_DARK = (244, 240, 248), (206, 204, 222)
CYAN_F = glow((120, 236, 250))
MINT_F = glow((150, 255, 200))
MINT_LOW = glow((86, 170, 140))
LEAF, LEAF_LIGHT = OAK_LEAVES[2], OAK_LEAVES[3]
DAISY, DAISY_EYE = (240, 236, 226), (250, 196, 90)

def pic_of(rows, key):
    return Drawing(len(rows[0]), len(rows)).rows(0, 0, rows, key)


# ---------------------------------------------------------------- POST

# A: a pigeon on a small cote, thatched, on a split pole
a = pic_of((
    "....gg..",
    "...ggge.",
    "..wggg..",
    "...sSs..",
    ".sssSss.",
    "sSssssSs",
    ".mmmmmn.",
    ".mmkkmn.",
    ".oooooo.",
    "...oq...",
), {"g": (136, 140, 160), "w": (184, 190, 206), "e": (232, 176, 80), "s": (164, 128, 62), "S": (124, 96, 50),
    "m": (176, 140, 92), "n": (140, 108, 70), "k": BLACK, "o": WOOD, "q": WOOD_DARK})
piece("POST", 0, a)

# B: the red box that is there now, two rows over the room of 10
piece("POST", 1, old("POST").snow(1))

# C: a pillar box, cast iron, with a cap: the same red, all the way to the ground
c = pic_of((
    "...bb...",
    ".rrrrrr.",
    "rrrrrrrr",
    "RRRRRRRR",
    ".rhrrRR.",
    ".rkkkkR.",
    ".rhrrRR.",
    ".rhbbRR.",
    ".rhbbRR.",
    ".rhrrRR.",
    ".iiiiii.",
    "iiiiiiii",
), {"b": BRASS_C, "r": RED, "R": RED_DARK, "h": (228, 90, 76), "k": BLACK, "i": IRON})
piece("POST", 2, c.snow(1))

# D: a rounded tin box on a post, its flag up
e = pic_of((
    "......ff",
    "......ff",
    ".llll.s.",
    "mmmmmms.",
    "cmmmmms.",
    "ckmmmmm.",
    "ddddddd.",
    "...pq...",
    "...pq...",
    "...pq...",
), {"f": RED, "s": CHROME_DARK, "l": CHROME_LIGHT, "m": MINT, "d": MINT_DARK, "c": CHROME, "k": TAR, "p": CHROME, "q": CHROME_DARK})
piece("POST", 3, e.snow(1))

# E: a parcel locker, one parcel leaning on it
f = pic_of((
    "wwwwww..",
    "aaaaaa..",
    "aRRaLa..",
    "aRRaRa..",
    "aaaaaa..",
    "aRRaRacc",
    "aRRaactc",
    "aaaactcd",
    "aRRacccd",
    "aa..cdd.",
), {"w": RENDER, "a": ANTHRACITE, "R": RENDER_DARK, "L": glow((110, 240, 150)), "c": CARD, "d": CARD_DARK, "t": TAPE_C})
piece("POST", 4, f.snow(1))


# F: a drone asleep on a pad, round as a pigeon; its light breathes
def nest(lit):
    return pic_of((
        "....ppp.",
        "...ppkkp",
        ".qppppp.",
        "qqpLLpp.",
        ".qqqqq..",
        "pppppppp",
        ".LLLLLL.",
        "...qq...",
        "..qq....",
        "..qqq...",
    ), {"p": PEARL, "q": PEARL_DARK, "k": ANTHRACITE, "L": lit})


piece("POST", 5, nest(MINT_F), nest(MINT_LOW), every=1200)

# ---------------------------------------------------------------- LETTERS: one, two, three, four, piled at the box


def pile(kinds, spots, w=12, h=6):
    """kinds: a drawing for each letter; spots: left, rows above the ground, in the order they arrive"""
    out = []
    for n in range(1, 5):
        d = Drawing(w, h)
        for what, (x, up) in zip(kinds[:n], spots[:n]):
            d.put(what, x, h - what.h - up)
        out.append(d)
    return out


HIDE, HIDE_DARK = (214, 188, 140), (170, 142, 100)
# scrolls with their rods, tied red
scroll = pic_of((".pppp.", "oppspo", ".qqsq."), {"p": HIDE, "q": HIDE_DARK, "o": WOOD_DARK, "s": RED_DARK})
piece("LETTERS", 0, *pile([scroll] * 4, ((0, 0), (6, 0), (1, 3), (6, 3))))

# folded and sealed
folded = pic_of(("qpppq", "ppspp", "ppppp"), {"p": IVORY, "q": IVORY_DARK, "s": RED})
folded2 = pic_of(("qqqqq", "ppspp", "ppppp"), {"p": PLASTER, "q": PLASTER_DARK, "s": RED_DARK})
piece("LETTERS", 1, *pile([folded, folded2, folded2, folded], ((0, 0), (6, 0), (2, 3), (7, 3))))

# envelopes with a flap and a stamp, and one in brown paper
env = pic_of(("qpppsq", "pqppqp", "ppqqpp"), {"p": IVORY, "q": (170, 160, 144), "s": (52, 96, 176)})
env2 = pic_of(("dqqqsd", "qdqqdq", "qqddqq"), {"q": HIDE, "d": HIDE_DARK, "s": RED})
piece("LETTERS", 2, *pile([env, env2, env2, env], ((0, 0), (6, 0), (1, 3), (6, 3))))

# by air, and the evening paper rolled
air = pic_of(("rpbprp", "ppqqpp", "bprpbp"), {"p": IVORY, "q": (170, 160, 144), "r": RED, "b": (52, 96, 176)})
news = pic_of(("qppppq", "qssssq"), {"p": IVORY, "q": IVORY_DARK, "s": (130, 126, 120)})
piece("LETTERS", 3, *pile([air, news, air, news], ((0, 0), (6, 0), (3, 3), (6, 2))))

# parcels
box = pic_of(("lltlll", "cctccc", "dddddd"), {"c": CARD, "d": CARD_DARK, "l": (202, 172, 128), "t": TAPE_C})
box2 = pic_of(("lltll", "cctcc", "dddd" "d"), {"c": (160, 128, 90), "d": (124, 98, 70), "l": CARD, "t": TAPE_C})
piece("LETTERS", 4, *pile([box, box2, box2, box], ((0, 0), (7, 0), (1, 3), (6, 3))))

# pearls of light that have come to rest
orb = pic_of((".pp.", "pLLp", ".qq."), {"p": PEARL, "q": PEARL_DARK, "L": MINT_F})
orb2 = pic_of((".pp.", "pLLp", ".qq."), {"p": PEARL, "q": PEARL_DARK, "L": CYAN_F})
piece("LETTERS", 5, *pile([orb, orb2, orb, orb2], ((0, 0), (8, 0), (4, 0), (2, 3))))

# ---------------------------------------------------------------- FENCE, 24 wide, three in a row

# A: a woven hurdle, one panel and the gap to the next. Three of them, each mended differently
STAKES = (1, 6, 11, 16, 20)


def hurdle(tops, holes):
    d = Drawing(24, 9)
    for y, odd in ((2, 0), (4, 1), (6, 0)):
        for n in range(len(STAKES) - 1):
            over = (n + odd) % 2
            d.rect(STAKES[n] + 1, y + over, STAKES[n + 1], y + over, SPLIT if over else WOOD)
    for x, y, w in holes:
        d.rect(x, y, x + w - 1, y + 2, None)
    for x, top in zip(STAKES, tops):
        d.rect(x, top, x, 8, WOOD_DARK).rect(x, top, x, top, SPLIT)
    return d.snow(1)


piece("FENCE", 0, hurdle((0, 2, 1, 1, 2), ((13, 2, 2),)), hurdle((2, 1, 0, 2, 0), ((3, 4, 2), (18, 6, 2))), hurdle((1, 0, 2, 0, 1), ((8, 6, 3),)))

piece("FENCE", 1, old("FENCE").snow(1))

# C: iron spears, brass tips, on a brick foot with a stone coping, a ball on the pier
COPING = (170, 164, 152)
c = Drawing(24, 9)
for x in (5, 9, 13, 17, 21):
    c.rect(x, 0, x, 0, BRASS_C).rect(x - 1, 1, x + 1, 1, IRON).rect(x, 2, x, 5, IRON)
c.rect(3, 3, 23, 3, IRON)
c.rect(0, 6, 23, 6, COPING).rect(0, 7, 23, 8, BRICK)
for x in range(2, 24, 6):
    c.rect(x, 7, x, 7, BRICK_DARK).rect(x + 3, 8, x + 3, 8, BRICK_DARK)
c.rect(0, 3, 2, 8, BRICK).rect(2, 3, 2, 8, BRICK_DARK).rect(0, 2, 2, 2, COPING).rect(1, 0, 1, 1, COPING).rect(0, 1, 2, 1, COPING)
piece("FENCE", 2, c.snow(1))

# D: breeze blocks in mint, a cream coping: one long low slab
d_ = Drawing(24, 9)
block = pic_of((
    "mmmmmm",
    "mm..mm",
    "m....m",
    "m....d",
    "mm..dd",
    "mddddd",
), {"m": MINT, "d": MINT_DARK, ".": None})
for x in range(0, 24, 6):
    d_.put(block, x, 2)
d_.rect(0, 0, 23, 0, CREAM).rect(0, 1, 23, 1, (214, 204, 176)).rect(0, 8, 23, 8, CHROME_DARK)
piece("FENCE", 3, d_.snow(1))

# E: flat cedar slats between thin anthracite posts
e = Drawing(24, 9)
for y in (1, 4, 7):
    e.rect(0, y, 23, y, CEDAR).rect(0, y + 1, 23, y + 1, CEDAR_DARK)
e.rect(1, 0, 1, 8, ANTHRACITE).rect(13, 0, 13, 8, ANTHRACITE)
piece("FENCE", 4, e.snow(1))


# F: low round posts, a thread of light hanging from one to the next
def bollard(d, x, lit=True):
    d.rect(x + 1, 1, x + 1, 1, MINT_F if lit else PEARL_DARK).rect(x, 2, x + 2, 2, PEARL).rect(x, 3, x + 2, 7, PEARL)
    d.rect(x + 2, 3, x + 2, 7, PEARL_DARK).rect(x, 8, x + 2, 8, LEAF)


def swag(d, x, color):
    for i, y in enumerate((3, 4, 5, 5, 4)):
        d.rect(x + i, y, x + i, y, color)


fl = Drawing(24, 9)
for x in (0, 8, 16):
    bollard(fl, x)
    swag(fl, x + 3, CYAN_F)
piece("FENCE", 5, fl)

# ---------------------------------------------------------------- FENCE_DOWN


def line(d, x0, y0, x1, y1, c):
    n = max(abs(x1 - x0), abs(y1 - y0), 1)
    for i in range(n + 1):
        x, y = round(x0 + (x1 - x0) * i / n), round(y0 + (y1 - y0) * i / n)
        d.rect(x, y, x, y, c)
    return d


def green(d, tufts, flowers=()):
    """grass comes up through it, and flowers"""
    foot = d.h - 1
    for x, high in tufts:
        d.rect(x, foot - high + 1, x, foot, LEAF).rect(x + 1, foot - high // 2, x + 1, foot, LEAF_LIGHT)
    for x, up in flowers:
        y = foot - up
        d.rect(x, y + 1, x, foot, LEAF)
        d.rect(x - 1, y, x + 1, y, DAISY).rect(x, y - 1, x, y - 1, DAISY).rect(x, y, x, y, DAISY_EYE)
    return d


# A: the hurdle lies on its face, one stake still up
a = Drawing(24, 9)
a.rect(3, 1, 3, 8, WOOD_DARK).rect(3, 1, 3, 1, SPLIT)
line(a, 4, 4, 19, 7, WOOD)
line(a, 4, 5, 19, 8, WOOD_DARK)
line(a, 5, 7, 17, 7, SPLIT)
for x, y in ((8, 3), (13, 4), (18, 5)):
    line(a, x, y, x + 3, 8, WOOD_DARK)
    a.rect(x, y, x, y, SPLIT)
green(a, ((0, 3), (10, 2), (22, 4)))
piece("FENCE_DOWN", 0, a)

# B: the pickets gone over like cards, one still stands
b = Drawing(24, 9)
b.rect(1, 1, 2, 8, IVORY).rect(1, 0, 1, 0, IVORY).rect(2, 2, 2, 8, IVORY_DARK).rect(0, 6, 5, 6, IVORY_DARK)
for x0, y0, x1 in ((5, 3, 10), (10, 2, 17), (14, 5, 22)):
    line(b, x0, 8, x1, y0, IVORY_DARK)
    line(b, x0 + 1, 8, x1 + 1, y0, IVORY)
line(b, 4, 7, 23, 8, IVORY_DARK)
green(b, ((8, 3), (19, 2), (22, 3)), ((15, 2),))
piece("FENCE_DOWN", 1, b.snow(1))

# C: the brick foot broken in the middle, the spears bent out of it
c = Drawing(24, 9)
c.rect(0, 4, 2, 8, BRICK).rect(2, 4, 2, 8, BRICK_DARK).rect(0, 3, 2, 3, COPING)
c.rect(3, 6, 7, 8, BRICK).rect(3, 5, 6, 5, COPING).rect(8, 8, 10, 8, BRICK_DARK).rect(12, 7, 13, 8, BRICK)
c.rect(17, 6, 23, 8, BRICK).rect(17, 5, 23, 5, COPING).rect(17, 7, 23, 7, BRICK_DARK)
for x0, y0, x1, y1 in ((4, 4, 2, 0), (6, 4, 9, 0), (19, 4, 19, 0), (21, 4, 23, 1)):
    line(c, x0, y0, x1, y1, IRON)
    c.rect(x1, y1, x1, y1, BRASS_C)
line(c, 7, 7, 17, 4, IRON)
c.rect(17, 4, 17, 4, BRASS_C)
green(c, ((10, 3), (15, 2)), ((14, 3),))
piece("FENCE_DOWN", 2, c.snow(1))

# D: blocks tumbled out of the row
d_ = Drawing(24, 9)
for x in (0, 13):
    d_.put(block, x, 3)
tipped = pic_of((
    "...mm...",
    "..mmmm..",
    ".mm..mm.",
    "mm....dd",
    ".mm..dd.",
    "..mddd..",
    "...dd...",
), {"m": MINT, "d": MINT_DARK})
d_.put(tipped, 5, 2)
d_.rect(19, 7, 23, 8, MINT).rect(19, 8, 23, 8, MINT_DARK).rect(17, 8, 18, 8, CREAM)
d_.rect(0, 2, 5, 2, CREAM)
green(d_, ((11, 3), (21, 3)), ((22, 4),))
piece("FENCE_DOWN", 3, d_.snow(1))

# E: a post leaning, the slats slid off it
e = Drawing(24, 9)
line(e, 5, 8, 1, 1, ANTHRACITE)
line(e, 2, 3, 15, 8, CEDAR)
line(e, 2, 4, 14, 8, CEDAR_DARK)
e.rect(9, 7, 23, 7, CEDAR).rect(9, 8, 23, 8, CEDAR_DARK)
line(e, 12, 6, 22, 2, CEDAR)
line(e, 12, 7, 22, 3, CEDAR_DARK)
line(e, 19, 8, 20, 2, ANTHRACITE)
green(e, ((7, 2), (15, 3), (22, 2)), ((10, 3),))
piece("FENCE_DOWN", 4, e.snow(1))

# F: one post stands lit, one leans, one lies in the grass, the thread on the ground
fl = Drawing(24, 9)
bollard(fl, 0)
for i in range(7):
    x = 8 + (6 - i) // 2
    fl.rect(x, 8 - i, x + 2, 8 - i, PEARL).rect(x + 2, 8 - i, x + 2, 8 - i, PEARL_DARK)
fl.rect(12, 1, 12, 1, MINT_LOW)
fl.rect(16, 6, 22, 6, PEARL).rect(15, 7, 22, 7, PEARL).rect(16, 8, 22, 8, PEARL_DARK).rect(23, 7, 23, 7, PEARL_DARK)
for x, y in ((3, 3), (4, 4), (4, 5), (5, 6), (6, 7), (7, 8), (13, 8), (14, 8)):
    fl.rect(x, y, x, y, CYAN_F)
green(fl, ((3, 2), (21, 2)), ((14, 4), (19, 4)))
piece("FENCE_DOWN", 5, fl)

# ---------------------------------------------------------------- PATH: mid-dark, E the palest of the six


def tile(key, *rows):
    """from the far edge down. The last four go on to the lower edge of the glass"""
    return Drawing(len(rows[0]), len(rows)).rows(0, 0, rows, key)


# An empty cell is the grass that is there: it goes with the season, and the first age's outer rows fray by themselves.
# A: bare earth, dark, trodden two ruts deep, the grass biting into both sides, with puddles
piece("PATH", 0, tile({"e": (118, 88, 58), "r": (86, 64, 46), "s": (142, 126, 106), "w": (86, 120, 146)},
    "..e.......e.....",
    "eeeereeeeeeseeee",
    "rreeeeeerrrwwree",
    "eeeeeeeeeeeeeeee"))
# B: gravel somebody laid and raked: pale, long furrows, the grass cut straight on both sides
piece("PATH", 1, tile({"a": (168, 150, 112), "b": (154, 138, 103), "c": (184, 168, 130)},
    "aabaaaabaaaacaab",
    "aaaacaaaabaaaaaa",
    "abaaaaacaaaabaaa",
    "aaaabaaaaacaaaba"))
# C: setts, every other row half a stone on: one grey, a lighter stone here and there
piece("PATH", 2, tile({"a": (114, 110, 122), "b": (107, 103, 115), "j": (96, 92, 104), "l": (132, 128, 140)},
    "aajbbjaajlla",
    "jbbjaajbbjaa",
    "bbjaajlljaaj",
    "ajaajbbjaajb"))
# D: tar and a dashed line
piece("PATH", 3, tile({"a": TAR, "b": (66, 68, 77), "k": (88, 90, 98), "y": (222, 196, 108)},
    "kkkkkkkkkkkk",
    "aaaaaaaaaaaa",
    "yyyyyyaaaaaa",
    "aaaaaaaaaaaa",
    "aaaaaaaaaaaa",
    "aabbbaaaaaaa",
    "aaaaaaaaaaaa",
    "aaaaaaaabbaa"))
# E: warm grey pavers, long slabs, a planted strip unbroken along them; on our side of it basalt, dark enough for the word
piece("PATH", 4, tile({"a": (156, 148, 136), "j": (128, 120, 110), "g": (70, 112, 62), "G": (82, 126, 68), "d": (92, 90, 98), "D": (76, 74, 82)},
    "aaaaaaaaaaaaaaaj",
    "aaaaaaaaaaaaaaaj",
    "ggggGgggggGggggg",
    "aaaaaaajaaaaaaaa",
    "dddddddDdddddddD",
    "dddDdddddddDdddd",
    "dddddddDdddddddD",
    "dddDdddddddDdddd"))
# F: dark glass, a line of light in it
piece("PATH", 5, tile({"a": (44, 60, 74), "b": (60, 82, 100), "L": CYAN_F, "l": glow((70, 160, 180))},
    "bbbbbbbbbbbbbbbb",
    "LLLLLLLLLLLllLLl",
    "aaaaaaaabaaaaaaa",
    "aaabaaaaaaaaaaba",
    "aaaaaaaaaabaaaaa",
    "aabaaaaaaaaaaaaa",
    "aaaaaaabaaaaaaaa",
    "aaaaaaaaaaaaabaa"))
