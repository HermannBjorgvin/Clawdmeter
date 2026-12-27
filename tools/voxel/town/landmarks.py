"""WELL in the meadow (at most 16 x 16), BEACON on the far hill (read as a silhouette), RAIL of the bridge
(a tile of 24 x 8 that repeats, posts every 12). Six ages of each."""
from town_kit import *  # noqa: F403

ROPE = (196, 160, 116)
STONE_L, STONE, STONE_D = GRANITE_LIGHT, (124, 124, 132), GRANITE
WATER, WATER_LIGHT = (90, 160, 214), (176, 224, 246)
BRASS_C = (214, 170, 80)
IRON_LIGHT = (80, 100, 92)
GREEN_C, GREEN_L = (60, 108, 82), (104, 156, 118)
CHROME, CHROME_D = (176, 180, 188), (116, 122, 134)
MINT, MINT_D = (168, 220, 200), (122, 178, 162)
CREAM = (244, 236, 208)
SLATE_E = (52, 56, 64)
GLASS_L, GLASS = (150, 190, 214), (96, 140, 170)
CEDAR, CEDAR_D = (150, 118, 92), (114, 88, 70)
PEARL, PEARL_D = (244, 240, 248), (206, 204, 222)
SOOT, SOOT_L = (62, 62, 72), (94, 94, 108)
BRICK, BRICK_D = (150, 70, 56), (112, 50, 44)
LED = glow((220, 236, 255), AT_NIGHT)
GAS = glow((214, 255, 190), AT_NIGHT)
CYAN = glow((120, 236, 250))
MINTGLOW = glow((150, 255, 200))
CORE = glow((236, 255, 244))
DOT = glow((110, 240, 150))
LEAF, LEAF_L = (104, 176, 82), (156, 214, 104)
try:
    snowy, dry                         # of town_kit.py: colours snow lies on, and colours it never does
except NameError:                      # until the renderer knows them: all edges are white then, and nothing else
    def snowy(color, shade=False):
        return color

    def dry(color):
        return color
SLATES, SLATES_DARK = snowy((112, 130, 162)), snowy((78, 92, 122), True)              # of the well and the tower of 1750, and used for nothing else
RED_LAMP = glow((255, 80, 60), ALWAYS)


# ================ WELL ================
# A: a forked post, a long pale pole of ash with a stone for a weight, a rope and a tin bucket over a ring of rough stones
A = {"a": (232, 208, 158), "A": (190, 160, 112), "t": (214, 222, 230), "T": (150, 160, 172), "w": WOOD, "d": WOOD_DARK, "b": BARK_DARK, "r": ROPE, "l": STONE_L, "s": STONE, "g": STONE_D, "h": HOLLOW}
a = Drawing(16, 16).rows(0, 0, (
    "..............aa",
    "............aaaA",
    "..........aaaAll",
    "........aaaA.lsg",
    "......aaaAb..gg.",
    "....aaaAb.b.....",
    "..aaaA..bbb.....",
    "..aA.....bd.....",
    "..r......wd.....",
    "..r......wd.....",
    ".TTT.....wd.....",
    ".ttT.....wd.....",
    ".ttT..ll.wd.....",
    ".llslshhhslls...",
    ".lsgslshslsgs...",
    ".gsgggsggsggg...",
), A)
piece('WELL', 0, a.snow(1))

# B: a stone drum, two white posts, a slate gable, a windlass with its bucket
B = {"S": SLATES, "s": SLATES_DARK, "w": WHITE, "W": IVORY_DARK, "d": WOOD_DARK, "o": WOOD, "r": ROPE, "l": STONE_L, "m": STONE, "g": STONE_D, "k": IRON, "h": HOLLOW}
a = Drawing(14, 16).rows(0, 0, (
    "......ww......",
    "....SSSSSS....",
    "..SSSSSSSSSS..",
    ".SSSsSSSSsSSS.",
    "SSSSSSSSSSSSSS",
    "wwwwwwwwwwwwww",
    "..wW......wW..",
    "..wWoooooowWkk",
    "..wW..r...wW.k",
    "..wW.dod..wW..",
    ".llllhhhhhlll.",
    ".lmmmmmmmmmml.",
    ".mmgmmmmgmmmm.",
    ".mmmmgmmmmmgm.",
    ".mgmmmmmmgmmm.",
    ".gggggggggggg.",
), B)
piece('WELL', 1, a.snow(1))

# C: a cast iron pump with a brass spout and a long handle, red as the letter box of its age, and a stone trough
C = {"r": RED, "R": RED_DARK, "k": IRON, "l": IRON_LIGHT, "b": BRASS_C, "w": WATER, "W": WATER_LIGHT, "L": STONE_L, "m": STONE, "g": STONE_D}
pumps = []
for f, fall in enumerate((("W", ".", "."), (".", "W", "."), (".", ".", "W"))):
    a = Drawing(16, 16).rows(0, 0, (
        "...b............",
        "..bbb...........",
        "..kkk........rrr",
        "..klk......rrrR.",
        ".bkkkb...rrrR...",
        "..klkrrrrrR.....",
        "bbklkRRRR.......",
        "kkklk...........",
        "b.klk...........",
        "..klk...........",
        "..klk...........",
        ".bklkb..........",
        "..kkk.LLLLLLLLLL",
        "..kkk.LwwWwwwwwL",
        ".kkkkkLmmmmmmmmL",
        "kkkkkkggggggggg.",
    ), C)
    a.rect(0, 9 + f, 0, 9 + f, WATER_LIGHT).rect(0, 12, 0, 12, WATER).rect(1, 15, 1, 15, IRON)
    pumps.append(a.snow(1))
piece('WELL', 2, *pumps, every=220)

# D: a drinking fountain: a mint pedestal with a cream rounded bowl of chrome, an arc of water that goes up and over
D = {"M": MINT, "m": MINT_D, "c": CHROME, "d": CHROME_D, "C": CREAM, "w": WATER_LIGHT, "W": WATER}
founts = []
for f in range(3):
    a = Drawing(16, 16).rows(0, 0, (
        "................",
        "................",
        "................",
        "................",
        "...........cc...",
        "............c...",
        ".....ccccccccc..",
        "...CCCCCCCCCCCC.",
        "...CCCCCCCCCCCC.",
        "....dddddddddd..",
        ".....MMMMMMMm...",
        "......MMMMMm....",
        "......MMMMMm....",
        "......MMMMMm....",
        ".....CCCCCCCC...",
        "....cccccccccc..",
    ), D)
    arc = [(12, 4), (10, 2), (9, 1), (8, 1), (7, 2), (6, 3), (6, 4), (5, 5)]
    for n, (x, y) in enumerate(arc):
        a.rect(x, y, x, y, WATER_LIGHT if (n - f) % 3 else WATER)
    a.rect(5, 6, 7, 6, WATER)
    founts.append(a.snow(1))
piece('WELL', 3, *founts, every=200)

# E: a bottle tap: a white post with a lit field in the green of the sign, a cedar step, a glass bottle that fills
taps = []
for f in range(4):
    a = Drawing(16, 16)
    a.rect(1, 0, 5, 13, (240, 240, 236)).rect(5, 0, 5, 13, (196, 200, 204)).rect(2, 2, 4, 5, SLATE_E).rect(2, 3, 4, 4, DOT)
    a.rect(6, 5, 10, 5, CHROME).rect(9, 6, 10, 6, CHROME_D)
    level = (13, 12, 11, 10)[f]
    a.rect(8, 8, 11, 8, SLATE_E).rect(9, 9, 10, 9, GLASS_L).rect(8, 10, 11, 14, GLASS_L)
    a.rect(8, level, 11, 14, WATER).rect(8, 10, 8, 14, WHITE)
    if f < 3:
        a.rect(9, 7, 9, 7, WATER_LIGHT).rect(9, 9, 9, level - 1, WATER_LIGHT)
    a.rect(0, 14, 7, 15, CEDAR).rect(0, 15, 7, 15, CEDAR_D).rect(8, 15, 13, 15, CEDAR).rect(12, 14, 13, 14, CEDAR)
    taps.append(a.snow(1))
piece('WELL', 4, *taps, every=600)

# F: a ball of water in the air that shines from within, over a pearl dish grown round with leaves
WATER_LIT = glow((104, 200, 244))
balls = []
for f, bob in enumerate((1, 0, 0, 1)):
    a = Drawing(16, 16)
    for y, (x0, x1) in enumerate(((5, 8), (4, 10), (3, 11), (3, 11), (3, 11), (4, 10), (5, 9))):
        a.rect(x0 + 1, y + bob + 1, x1 + 1, y + bob + 1, WATER_LIT)
        a.rect(x1 + 1, y + bob + 1, x1 + 1, y + bob + 1, CYAN)
    a.rect(7, bob + 7, 10, bob + 7, CYAN).rect(5, bob + 2, 7, bob + 3, CORE)
    for x, y in (((6, 10), (10, 11)), ((8, 11), (5, 10)), ((10, 9), (7, 11)), ((5, 11), (9, 10)))[f]:
        a.rect(x, y, x, y, CYAN)
    a.rows(0, 12, (
        "lL............Ll",
        ".lPPPPPPPPPPPPl.",
        "...PPPPPPPPPP...",
        ".....qqqqqq.....",
    ), {"l": LEAF, "L": LEAF_L, "P": PEARL, "q": PEARL_D})
    a.rect(3, 13, 12, 13, CYAN)
    balls.append(a.snow(1))
piece('WELL', 5, *balls, every=350)


# ================ BEACON ================
# It stands far off and the trees hide its lower half: what tells the age is in the top 20 of its 40 rows.

# A: a big fire in a wide iron basket on a tall braced pole
B_A = {"k": BARK_DARK, "w": WOOD, "d": WOOD_DARK, "r": ROPE, "h": FLAME_HOT, "f": FLAME, "e": FLAME_EDGE, "i": IRON_LIGHT}
BASKET = (
    "iiiiiiiiiiiiiiii",
    ".kkkkkkkkkkkkkk.",
    ".k..k..kk..k..k.",
    "..k.k..kk..k.k..",
    "...kkkkkkkkkk...",
    ".....rrrrrr.....",
)
fires = []
for flame in (
        (".......e........",
         ".......ee.......",
         "..e...efe...e...",
         "......effe......",
         "...e.effffe.....",
         "....efffhffe....",
         "...effhhhhffee..",
         "..efffhhhhhfffe.",
         "..effhhhhhhhffe.",
         ".effhhhhhhhhhffe",
         ".effhhhhhhhhhffe",
         "..efffhhhhhfffe."),
        ("..........e.....",
         "....e....ee.....",
         "........eff.....",
         ".......efff.e...",
         ".....eefffe.....",
         "....effhhfe..e..",
         "..eeffhhhhffe...",
         "..efffhhhhhffe..",
         ".effhhhhhhhhffe.",
         ".effhhhhhhhhhffe",
         ".effhhhhhhhhhffe",
         "..efffhhhhhfffe."),
        (".....e..........",
         ".....ee....e....",
         "..e..efe........",
         ".....efffe......",
         "....e.effffee...",
         "....efhhfffe....",
         "...effhhhhffe.e.",
         ".effffhhhhhffe..",
         ".effhhhhhhhhffe.",
         ".effhhhhhhhhhffe",
         ".effhhhhhhhhhffe",
         "..effffhhhhfffe.")):
    a = Drawing(16, 40)
    a.rows(0, 1, flame, B_A).rows(0, 13, BASKET, B_A)
    a.rect(6, 19, 9, 19, ROPE).rect(7, 20, 8, 39, WOOD).rect(8, 20, 8, 39, WOOD_DARK)
    for y in range(24, 40):                                      # two braces
        x = 7 - (y - 23) * 5 // 16
        a.rect(x, y, x, y, BARK_DARK).rect(15 - x, y, 15 - x, y, BARK_DARK)
    fires.append(a.mark(light=(7, 9)).snow(1))
piece('BEACON', 0, *fires, every=200)

# B: a semaphore: a mast as tall as the pole of the next age, on a small base of stone, and up there against the sky a white
# beam with an arm at each end, which take another shape now and then. A lantern on every tip, white as they are by day, or the
# night would have none of it
MAST, MAST_L, MAST_D = (146, 116, 86), (178, 146, 110), (104, 80, 60)
SAIL = (252, 248, 236)
TIP = glow((255, 238, 196))


def semaphore(beam, left, right):
    """beam: its two ends. left, right: which way the arm there points"""
    a = Drawing(27, 40)
    a.rect(12, 6, 14, 35, MAST).rect(12, 6, 12, 35, MAST_L).rect(14, 6, 14, 35, MAST_D).rect(11, 5, 15, 5, MAST_D)
    for n, y in enumerate(range(19, 33, 3)):                     # the pegs one climbs
        a.rect(15 if n % 2 else 11, y, 15 if n % 2 else 11, y, MAST_D)
    a.rect(10, 34, 16, 35, STONE_L).rect(15, 34, 16, 35, STONE).rect(8, 36, 18, 39, STONE).rect(8, 36, 17, 36, STONE_L).rect(16, 37, 18, 39, STONE_D).rect(11, 38, 12, 38, STONE_D)

    def bar(x, y, dx, dy, n, shade):
        for i in range(n + 1):
            a.rect(x + dx * i, y + dy * i, x + dx * i + (dx == 0 or dy != 0), y + dy * i + (dy == 0), shade)

    (x0, y0), (x1, y1) = beam
    n = x1 - x0
    bar(x0, y0, 1, (y1 > y0) - (y1 < y0), n, SAIL)
    for (x, y), (dx, dy) in ((beam[0], left), (beam[1], right)):
        far = 5 if dx and dy else 7
        bar(x, y, dx, dy, far, SAIL)
        a.rect(x, y, x + 1, y + 1, MAST_D)
        a.rect(x + dx * far, y + dy * far, x + dx * far + 1, y + dy * far + 1, TIP)
    a.rect(12, 9, 14, 11, MAST_D).rect(13, 10, 13, 10, TIP)
    return a.snow(1)


# Never one arm up and the other down on a level beam: with the mast that is a sign nobody wants to see
s_a = semaphore(((5, 10), (20, 10)), (-1, -1), (1, -1))
s_b = semaphore(((8, 15), (17, 6)), (-1, 0), (1, 0))
s_c = semaphore(((8, 6), (17, 15)), (-1, 0), (1, 0))
piece('BEACON', 1, s_a, s_b, s_a, s_c, every=2200)

# C: one tall telegraph pole, two crossarms with white insulators, the wires dipping away, and a bird that lifts off
POLE, POLE_D = (156, 128, 100), (112, 90, 74)
WIRE = (150, 156, 172)
PORCELAIN = glow((204, 214, 222))
ARM, ARM_D = (184, 154, 120), (124, 100, 80)
BIRD, BEAK = (44, 44, 56), (250, 196, 60)


def telegraph(lifted):
    a = Drawing(16, 40)
    for x in range(0, 6):                                        # both wires dip and go on to the next pole
        dip = (2, 3, 4, 3, 2, 1)[x]
        a.rect(x, 5 + dip, x, 5 + dip, WIRE).rect(x, 14 + dip, x, 14 + dip, WIRE)
    a.rect(9, 1, 11, 39, POLE).rect(11, 1, 11, 39, POLE_D).rect(9, 0, 11, 0, BRASS_C)
    for y, x0, x1 in ((5, 6, 15), (14, 6, 15)):
        a.rect(x0, y, x1, y + 1, ARM).rect(x0, y + 1, x1, y + 1, ARM_D)
        for x in (x0, x1 - 1):                                 # one at each end, so that they don't run together
            a.rect(x, y - 3, x + 1, y - 1, PORCELAIN)
        a.rect(7, y + 3, 7, y + 3, ARM_D).rect(8, y + 2, 8, y + 2, ARM_D).rect(12, y + 2, 12, y + 2, ARM_D).rect(13, y + 3, 13, y + 3, ARM_D)
    if lifted:
        a.rows(0, 0, ("B...B", "BB.BB", ".BBBy", "..BB."), {"B": BIRD, "y": BEAK})
    else:
        a.rows(0, 4, (".BB..", ".BBBy", "BBwwB", "BBww.", "..B.."), {"B": BIRD, "y": BEAK, "w": IVORY})
    return a.snow(1)


t_sit, t_up = telegraph(False), telegraph(True)
piece('BEACON', 2, t_sit, t_sit, t_sit, t_sit, t_up, every=600)

# D: a radio mast of lattice, banded red and white, a big red lamp that blinks
LAMP_OFF = (132, 44, 40)
HALO = glow((255, 140, 110), ALWAYS)
masts = []
for on in (False, True):
    a = Drawing(16, 40)
    for y in range(7, 39):
        half = 2 + (y - 7) * 5 // 31
        c = RED if ((y - 7) // 7) % 2 == 0 else IVORY
        a.rect(8 - half, y, 8 - half, y, c).rect(7 + half, y, 7 + half, y, c)
        if (y - 7) % 6 == 0:
            a.rect(8 - half, y, 7 + half, y, c)
        else:                                                    # the brace goes one way, then the other
            u = (y - 7) % 6 / 6
            x = round(7.5 + (half - .5) * (2 * u - 1) * (1 if (y - 7) // 6 % 2 else -1))
            a.rect(x, y, x, y, c)
    a.rect(7, 5, 8, 6, CHROME)
    a.rect(6, 1, 9, 4, RED_LAMP if on else LAMP_OFF).rect(7, 0, 8, 5, RED_LAMP if on else LAMP_OFF)
    if on:
        a.rect(7, 2, 8, 3, HALO)
        for x, y in ((3, 2), (4, 2), (11, 2), (12, 2), (4, 0), (11, 0), (4, 5), (11, 5)):
            a.rect(x, y, x, y, RED_LAMP)
    a.rect(1, 39, 14, 39, (196, 192, 180))
    masts.append(a.snow(1))
piece('BEACON', 3, *masts, every=900)

# E: a cell mast: three tall white panels in a ring at the top, a round dish under them, a cabinet at the foot
a = Drawing(16, 40)
a.rect(7, 2, 8, 39, (150, 156, 168)).rect(8, 14, 8, 39, SLATE_E)
a.rect(1, 6, 14, 6, SLATE_E).rect(1, 11, 14, 11, SLATE_E)
for x in (0, 6, 13):
    a.rect(x, 3, x + 2, 14, PEARL).rect(x + 2, 3, x + 2, 14, CHROME).rect(x, 4, x + 1, 13, LED)
a.rows(9, 16, ("..ccc..", ".cwwwc.", "cwwwwwc", "cwwkwwc", "cwwwwwc", ".cwwwc.", "..ccc.."), {"c": CHROME, "w": WHITE, "k": SLATE_E})
a.rect(9, 32, 14, 39, IVORY).rect(14, 32, 14, 39, CHROME).rect(10, 34, 12, 34, DOT)
a.rect(6, 0, 9, 2, RED_LAMP)
piece('BEACON', 4, a.snow(1))

# F: the foot of the thread: a broad line of light with great beads climbing it, out of a pearl bell in leaves
threads = []
THREAD, THREAD_GREEN = glow((40, 226, 255)), glow((90, 255, 170))
for f in range(4):
    a = Drawing(16, 40)
    for y in range(0, 29):
        a.rect(5, y, 10, y, THREAD if y % 4 < 2 else THREAD_GREEN).rect(7, y, 8, y, CORE)
    for k in (0, 1):
        y = 20 - ((f * 3 + k * 12) % 24)
        for dy, half in enumerate((3, 5, 6, 6, 5, 3)):
            a.rect(8 - half, y + dy, 7 + half, y + dy, THREAD)
            if 0 < dy < 5:
                a.rect(10 - half, y + dy, 5 + half, y + dy, CORE)
    for y, half in ((27, 2), (28, 2), (29, 2), (30, 3), (31, 3), (32, 4), (33, 4), (34, 5), (35, 5), (36, 6), (37, 7)):
        a.rect(8 - half, y, 7 + half, y, PEARL).rect(8 + max(0, half - 2), y, 7 + half, y, PEARL_D)
    a.rect(4, 33, 11, 33, MINTGLOW)
    a.rows(0, 37, (".lLl........lLl.", "lLLllLLllLLllLLl", ".llll.llll.llll."), {"l": LEAF, "L": LEAF_L})
    threads.append(a.mark(light=(7, 30)).snow(1))
piece('BEACON', 5, *threads, every=280)


# ================ RAIL: a tile of 24 that repeats; posts at 2 and 14
W = 24
POSTS = (2, 14)

# A: crooked stakes and a sagging rope, lashed
a = Drawing(W, 8)
for x in range(W):
    u = ((x - 3) % 12) / 12
    y = 2 + round(2 * 4 * u * (1 - u))
    a.rect(x, y, x, y, ROPE)
for n, x in enumerate(POSTS):
    a.rect(x + n, 0, x + n + 1, 2, WOOD).rect(x, 3, x + 1, 7, WOOD).rect(x + 1, 3, x + 1, 7, WOOD_DARK)
    a.rect(x + n, 0, x + n, 0, BARK_LIGHT).rect(x, 2, x + 1, 2, STRAW_DARK)
piece('RAIL', 0, a.snow(1))

# B: the one that is there, a piece of it
a = Drawing(W, 8)
a.cells = [row[:W] for row in old('RAIL').cells]
piece('RAIL', 1, a.snow(1))

# C: riveted green iron: a top rail, a diamond lattice, a brass knob on every post
a = Drawing(W, 8)
LATTICE = dry((60, 108, 83))           # as GREEN_C; snow on every bar of it would be a wall
for x in range(W):
    for y in range(3, 7):
        if (x + y) % 6 == 0 or (x - y) % 6 == 0:
            a.rect(x, y, x, y, LATTICE)
a.rect(0, 1, W - 1, 2, GREEN_C).rect(0, 1, W - 1, 1, GREEN_L).rect(0, 7, W - 1, 7, LATTICE)
for x in range(0, W, 4):
    a.rect(x, 2, x, 2, GREEN_L)
for x in POSTS:
    a.rect(x, 1, x + 1, 7, GREEN_C).rect(x, 1, x, 7, GREEN_L).rect(x, 0, x + 1, 0, BRASS_C)
piece('RAIL', 2, a.snow(1))

# D: two chrome tubes through rounded posts, on mint blocks
a = Drawing(W, 8)
a.rect(0, 1, W - 1, 1, WHITE).rect(0, 2, W - 1, 2, CHROME_D).rect(0, 4, W - 1, 4, CHROME)
for x in POSTS:
    a.rect(x, 0, x + 1, 5, CHROME).rect(x + 1, 1, x + 1, 5, CHROME_D).rect(x - 1, 6, x + 2, 7, MINT).rect(x + 2, 6, x + 2, 7, MINT_D)
piece('RAIL', 3, a.snow(1))

# E: panes of glass between thin slate posts, a strip of light along the top
a = Drawing(W, 8)
for x in POSTS:
    for i in range(3, 11):
        a.rect((x + i) % W, 3, (x + i) % W, 6, GLASS)
    for k in range(3):
        a.rect(x + 4 + k, 5 - k, x + 4 + k, 5 - k, GLASS_L)
a.rect(0, 0, W - 1, 0, LED).rect(0, 1, W - 1, 1, SLATE_E).rect(0, 7, W - 1, 7, SLATE_E)
for x in POSTS:
    a.rect(x, 2, x + 1, 7, SLATE_E)
piece('RAIL', 4, a.snow(1))

# F: light alone: one wave with beads that run along it, and what it sheds. No posts
rails = []
for f in range(4):
    a = Drawing(W, 8)

    def wave(x):
        return 3 + round(1.7 * math.sin((x - f * 6) * math.pi / 12))

    for x in range(W):
        y, before = wave(x), wave(x - 1)
        a.rect(x, min(y, before + 1), x, max(y, before - 1), MINTGLOW)
        a.rect(x, y + 1, x, y + 1, CYAN)
    for x in ((f * 3 + 2) % W, (f * 3 + 14) % W):
        for i in range(2):
            a.rect((x + i) % W, wave(x) - 1, (x + i) % W, wave(x) + 1, CORE)
    for x in (4, 11, 18):
        a.rect((x + f) % W, 7, (x + f) % W, 7, CYAN)
    rails.append(a)
piece('RAIL', 5, *rails, every=260)


# ================ LOG_BENCH: before there were parks, half a log on two stumps in the place of the bench by the stone.
# He sits on it as on the bench: 40 wide, the seat 6 high. It has no back
a = Drawing(40, 6)
SPLIT, SPLIT_D = (222, 184, 124), (184, 144, 92)
for x in (5, 28):                                                # the stumps
    a.rect(x, 3, x + 6, 5, BARK).rect(x, 3, x + 1, 5, BARK_LIGHT).rect(x + 5, 3, x + 6, 5, BARK_DARK)
a.rect(0, 0, 39, 0, SPLIT).rect(0, 1, 39, 1, BARK_LIGHT).rect(0, 2, 38, 2, BARK).rect(2, 3, 36, 3, BARK_DARK)      # flat above, round below
a.rect(37, 1, 39, 1, SPLIT_D).rect(36, 2, 38, 2, SPLIT_D).rect(35, 3, 36, 3, SPLIT_D).rect(38, 1, 38, 1, SPLIT)          # where it was sawn off
a.rect(12, 1, 14, 2, BARK_DARK).rect(13, 1, 13, 1, BARK)
piece('LOG_BENCH', ALL, a.snow(1))
