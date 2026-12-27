"""YARD_HOUSE: where the crew lives, at their size. Five kinds of it: with 0 to 4 hard hats on the pegs by the door, the
last one is the foreman's. The windows are lit at night. YARD_BENCH: their bench, they sit where the mark top is."""
from town_kit import *  # noqa: F403

HAT, HAT_LIGHT, HAT_DARK = (250, 206, 70), (255, 232, 140), (222, 164, 44)
GAS, NEON_PINK, LED = glow((214, 255, 190)), glow((255, 96, 150)), glow((220, 236, 255))
MINT_LIGHT, CYAN = glow((150, 255, 200)), glow((120, 236, 250))
KEY = {
    'w': WOOD, 'W': WOOD_DARK, 'b': BARK_LIGHT, 'B': BARK, 'l': CHALK, 'x': BLACK, 'g': IRON,
    'k': (176, 180, 188), 'i': STEEL_DARK, 'I': STEEL, 'a': (214, 170, 80), 'v': WHITE, 'V': (190, 192, 196),
    'u': (240, 240, 236), 'U': (196, 198, 200), 'n': (52, 56, 64), 'c': (150, 118, 92), 'C': (114, 88, 70),
    'p': (244, 240, 248), 'P': (206, 204, 222), 'y': CYAN, 'f': MINT_LIGHT, 'N': LAMPLIGHT, 'L': LED, 'G': GAS,
    '1': GRASS[0], '2': GRASS[1], '3': GRASS[2], 'r': RED, 'R': RED_DARK, 'h': FLAME_HOT, 'H': FLAME,
    't': (168, 220, 200), 'T': (118, 176, 160), 'e': (244, 236, 208), 'E': (212, 200, 168), 'z': GRANITE_LIGHT, 'Z': GRANITE,
}


def with_hats(age, wall, x, y, peg, shade, floats=False, at=None):
    """five kinds: so many hats at home. Pegs are five apart; in the 22nd it is a light that holds them. at: where they
    hang if there is no row of pegs"""
    places = at or [(x + i * 5, y) for i in range(4)]
    kinds = []
    for n in range(5):
        a = wall.copy()
        for i, (hx, y) in enumerate(places):
            if floats:
                a.rect(hx, y + 4, hx + 3, y + 4, peg)
            elif not at:
                a.rect(hx + 1, y, hx + 2, y, peg).rect(hx + 1, y + 1, hx + 2, y + 1, shade)
            if i < n:
                c, light, dark = (HAT, HAT_LIGHT, HAT_DARK) if i < 3 else ((238, 238, 234), (255, 255, 255), (186, 188, 196))
                a.rect(hx, y, hx + 3, y + 1, c).rect(hx + 1, y, hx + 1, y, light).rect(hx, y + 2, hx + 3, y + 2, dark)
                if not floats:
                    a.rect(hx + 1, y - 1, hx + 2, y - 1, c)
        kinds.append(a)
    piece('YARD_HOUSE', age, *kinds)


def pane(a, x, y, w, h, frame, bars=()):
    a.rect(x - 1, y - 1, x + w, y + h, frame).rect(x, y, x + w - 1, y + h - 1, LAMPLIGHT)
    for b in bars:
        a.rect(b, y, b, y + h - 1, frame)
    return a


# ---- 17th: two low tents of undyed canvas, each over a ridge pole, and a forked branch for the hats. The fire is the camp's
CANVAS_RAW, CANVAS_LIGHT, CANVAS_SHADE, CANVAS_FAR = (214, 202, 174), (236, 226, 202), (172, 158, 130), (190, 178, 150)
ROPE = (150, 126, 88)
a = Drawing(40, 24)


def ridge_tent(a, x, top, half, deep, face, side):
    """from the front and a little from the left: the gable, and the roof that runs back along its pole"""
    for y in range(top, 24):
        r = round((y - top) * half / (23 - top))
        if y < 23:
            a.rect(x + r, y, x + r + deep, y, side)
        a.rect(x - r, y, x + r, y, face)
    return a.rect(x - 1, top - 1, x + deep + 1, top - 1, WOOD).rect(x + deep - 1, top - 1, x + deep + 1, top - 1, WOOD_DARK)


def rope(a, x0, y0, x1, y1):
    for y in range(y0, y1 + 1):
        x = round(x0 + (x1 - x0) * (y - y0) / (y1 - y0))
        a.rect(x, y, x, y, ROPE)
    return a.rect(x1, y1 - 1, x1, y1, WOOD_DARK)


rope(ridge_tent(a, 24, 14, 4, 3, CANVAS_FAR, (150, 138, 112)), 27, 14, 32, 23).rect(24, 18, 24, 23, (150, 138, 112))
rope(a, 10, 10, 0, 23)
ridge_tent(a, 11, 10, 7, 7, CANVAS_RAW, CANVAS_SHADE)
for y in range(13, 24):                # open, dark inside, one flap thrown back
    r = round((y - 12) * 5 / 11)
    a.rect(11 - r, y, 11 + r, y, (54, 46, 40)).rect(11 - r, y, 11 - r + (y > 15) + (y > 19), y, CANVAS_LIGHT)
a.rect(11, 9, 11, 23, WOOD).rect(17, 13, 19, 15, CANVAS_FAR).rect(17, 15, 19, 15, (150, 138, 112))      # the pole that holds it, a patch
a.rows(28, 7, ('...b....b..',              # the branch
               '...bb..bB..',
               '....b..b...',
               'b...bbbB..b',
               'bb...bB..bb',
               '.bbb.bBbbb.',
               '...bbbBb...',
               '.....bB....',
               '.....bB....',
               '.....bB....',
               '.....bB....',
               '.....bB....',
               '.....bB....',
               '.....bB....',
               '.....bB....',
               '.....bB....',
               '....bbBB...'), KEY)
with_hats(0, a.snow(2), 0, 0, None, None, at=((28, 11), (36, 11), (30, 7), (35, 6)))

# ---- 18th: a workshop of boards under slates, a ladder on its wall
a = Drawing(40, 24)
a.rect(2, 9, 37, 23, (150, 106, 70)).rect(34, 9, 37, 23, WOOD)
for y in range(11, 23, 3):
    a.rect(2, y, 37, y, (128, 88, 58))
a.rect(2, 22, 37, 23, GRANITE_LIGHT).rect(34, 22, 37, 23, GRANITE)
for y in range(1, 9):
    k = (y - 1) / 7
    a.rect(round(5 - 5 * k), y, round(34 + 5 * k), y, SLATE[1] if y % 3 else SLATE[0]).rect(round(34 + 5 * k) - 3, y, round(34 + 5 * k), y, SLATE[0])
a.rect(28, 0, 31, 4, GRANITE_LIGHT).rect(31, 0, 31, 4, GRANITE).rect(27, 0, 32, 0, MILL_STONE)
a.rect(4, 10, 13, 23, WHITE).rect(5, 11, 12, 23, SUBWAY_GREEN).rect(9, 11, 9, 23, (28, 72, 56)).rect(11, 17, 11, 17, BRASS)
a.rows(6, 12, ('.NN.', 'NNNN', 'NNNN'), KEY).rect(8, 12, 8, 14, SUBWAY_GREEN)
pane(a, 17, 18, 6, 3, WHITE, (20,))
a.rows(27, 17, ('..www..', '.wNwNw.', 'wNNwNNw', 'wwwlwww', 'wNNwNNw', '.wNwNw.', '..www..'), {'w': WOOD_DARK, 'N': (150, 106, 70), 'l': IRON})
a.rect(16, 12, 35, 12, WHITE)
with_hats(1, a.mark(smoke=(29, 0), eaves=(1, 9), eaves_end=(38, 9)).snow(6), 16, 13, WHITE, (128, 88, 58))

# ---- 19th: a brick depot, tall, with a stepped gable, a round window and a gas lamp
RED_BRICK, RED_BRICK_DARK = (150, 70, 56), (112, 50, 44)
SOOT, STONE = (62, 62, 72), (214, 204, 184)
a = Drawing(40, 24)
a.rect(1, 9, 38, 23, RED_BRICK).rect(36, 9, 38, 23, RED_BRICK_DARK)
for x0, x1, y in ((0, 17, 7), (2, 15, 5), (4, 13, 3), (6, 11, 1)):
    a.rect(x0 + 1, y, x1 - 1, 9, RED_BRICK).rect(x0, y, x1, y, STONE)
a.rect(8, 0, 9, 0, (214, 170, 80))
a.rows(7, 4, ('.NN.', 'NNNN', 'NNNN', 'NNNN'), KEY).rect(18, 5, 38, 8, SOOT).rect(18, 5, 38, 5, (84, 84, 96)).rect(17, 8, 39, 8, STONE)
for x in range(19, 33, 3):             # iron along the ridge
    a.rect(x, 4, x, 4, IRON)
a.rect(33, 0, 36, 7, RED_BRICK).rect(36, 1, 36, 7, RED_BRICK_DARK).rect(32, 1, 37, 1, STONE).rect(33, 0, 33, 0, (170, 90, 66)).rect(36, 0, 36, 0, (170, 90, 66)).rect(34, 0, 35, 0, None)
for x, y in ((3, 13), (15, 18), (24, 20), (30, 17), (2, 20), (33, 10), (20, 10)):
    a.rect(x, y, x + 1, y, RED_BRICK_DARK)
a.rect(4, 11, 13, 23, STONE).rect(3, 10, 14, 10, STONE).rect(5, 12, 12, 23, (38, 96, 74)).rect(9, 15, 9, 23, (28, 72, 56)).rect(5, 12, 12, 14, LAMPLIGHT).rect(9, 12, 9, 14, (38, 96, 74)).rect(11, 18, 11, 18, (214, 170, 80))
a.rect(16, 12, 36, 12, IRON)
pane(a, 18, 18, 7, 4, STONE, (21,))
pane(a, 29, 18, 7, 4, STONE, (32,))
a.rect(1, 23, 3, 23, STONE).rect(14, 23, 38, 23, STONE)
a.rows(14, 12, ('gg', 'GG', 'GG', 'gg'), KEY)
with_hats(2, a.mark(smoke=(34, 1), light=(15, 14), eaves=(17, 9), eaves_end=(38, 9)).snow(4), 17, 13, (214, 170, 80), RED_BRICK_DARK)

# ---- 20th: a site hut on blocks, the kettle is on
MINT, MINT_DARK, CREAM, TAR = (168, 220, 200), (118, 176, 160), (244, 236, 208), (60, 62, 70)
a = Drawing(40, 24)
a.rect(3, 22, 8, 23, GRANITE_LIGHT).rect(17, 22, 22, 23, GRANITE_LIGHT).rect(31, 22, 36, 23, GRANITE)
a.rect(1, 9, 38, 21, MINT).rect(35, 9, 38, 21, MINT_DARK).rect(1, 17, 38, 21, CREAM).rect(35, 17, 38, 21, (212, 200, 168))
a.rect(1, 21, 1, 21, None).rect(38, 21, 38, 21, None)
a.rect(1, 6, 38, 8, CREAM).rect(0, 7, 39, 8, CREAM).rect(0, 8, 39, 8, (212, 200, 168)).rect(3, 5, 36, 5, TAR)
a.rect(33, 0, 33, 4, STEEL).rect(30, 0, 36, 0, STEEL).rect(31, 2, 35, 2, STEEL)
a.rect(3, 10, 12, 21, (212, 200, 168)).rect(4, 11, 11, 21, (70, 110, 170)).rect(11, 11, 11, 21, (52, 84, 138)).rect(4, 22, 11, 23, (176, 180, 188))
a.rect(6, 13, 9, 15, LAMPLIGHT).rect(10, 18, 10, 18, HAT)
a.rect(16, 12, 36, 12, (176, 180, 188))
pane(a, 17, 18, 13, 3, (176, 180, 188)).rect(2, 9, 37, 9, NEON_PINK)
a.rows(24, 18, ('.rr.r', 'rrrr.', 'rrrr.'), KEY)
with_hats(3, a.mark(steam=(28, 17), eaves=(1, 9), eaves_end=(38, 9)).snow(2), 16, 13, (176, 180, 188), MINT_DARK)

# ---- 21st: two containers, one across the other, a little garden on the lower one
RENDER, RENDER_DARK, ANTHRACITE, CEDAR = (240, 240, 236), (196, 198, 200), (52, 56, 64), (150, 118, 92)
a = Drawing(40, 24)
a.rect(0, 12, 34, 23, CEDAR).rect(31, 12, 34, 23, (114, 88, 70)).rect(0, 11, 39, 11, ANTHRACITE).rect(0, 23, 34, 23, ANTHRACITE)
for x in range(13, 31, 3):
    a.rect(x, 12, x, 22, (132, 103, 81))
a.rect(9, 1, 39, 10, RENDER).rect(36, 1, 39, 10, RENDER_DARK).rect(9, 0, 39, 0, ANTHRACITE).rect(38, 11, 38, 23, ANTHRACITE)
pane(a, 12, 3, 20, 6, ANTHRACITE, (18, 25))
a.rows(13, 5, ('2.3', '232', '22.', 'nnn'), KEY).rows(27, 5, ('jjjj', 'jjjj', '.nn.', 'nnnn'), {'j': glow((106, 176, 255)), 'n': ANTHRACITE})
a.rect(1, 12, 10, 23, ANTHRACITE).rect(2, 13, 9, 23, (96, 140, 170)).rect(2, 13, 4, 15, (150, 190, 214)).rect(2, 16, 3, 17, (150, 190, 214)).rect(8, 17, 8, 19, LED)
a.rows(1, 7, ('.3...3.', '232.232', '2122121', 'nnnnnnn'), KEY)
pane(a, 14, 18, 14, 3, ANTHRACITE, (21,))
a.rect(12, 12, 30, 12, LED)
with_hats(4, a.mark(light=(20, 12), eaves=(1, 12), eaves_end=(33, 12)).snow(1), 12, 13, ANTHRACITE, (114, 88, 70))

# ---- 22nd: a shell that hangs over the grass, a green roof, and the drones asleep on it
a = Drawing(40, 24)
for y in range(5, 22):
    r = 19 * math.sqrt(max(0, 1 - ((y - 15) / (11.0 if y < 15 else 8.2)) ** 2))
    a.rect(round(19.5 - r), y, round(19.5 + r), y, KEY['p'])
    a.rect(max(round(19.5 - r), round(19.5 + r) - (3 if y < 15 else 5 + (y - 15) * 4)), y, round(19.5 + r), y, KEY['P'])
for x in range(40):                    # the roof grows over the edge
    top = next((y for y in range(24) if a.cells[y][x]), 24)
    deep = (3, 2, 4, 3, 2, 3, 5, 3)[x % 8] - (1 if 12 < x < 27 else 0)
    if top < 12:
        a.rect(x, top, x, top + deep - 1, GRASS[1]).rect(x, top, x, top, GRASS[2]).rect(x, top + deep - 1, x, top + deep - 1, GRASS[0])
a.rows(4, 11, ('..yyyy..', '.yffffy.', 'yffffffy', 'yffffffy', 'yffffffy', 'yffffffy', 'yffffffy', 'yffffffy', 'yffffffy', 'yffffffy'), {**KEY, 'f': (70, 128, 138)})
a.rect(5, 21, 10, 21, CYAN).rect(4, 23, 13, 23, KEY['P']).rect(17, 23, 30, 23, MINT_LIGHT)
a.rows(9, 1, ('i..i..i', 'pppyppp', '.pPPPp.'), KEY).rows(22, 1, ('i..i..i', 'pppfppp', '.pPPPp.'), KEY).rect(15, 3, 21, 3, KEY['P']).rect(9, 4, 28, 4, KEY['P'])
a.rows(18, 19, ('NNNNNNNNNN', '.NNNNNNNN.'), KEY)
with_hats(5, a.mark(light=(23, 23)).snow(1), 15, 12, MINT_LIGHT, KEY['P'], floats=True)

# ---- The bench
def bench(age, *rows, seat, **marks):
    piece('YARD_BENCH', age, Drawing(24, 9).rows(0, 9 - len(rows), rows, KEY).mark(top=(11, 9 - len(rows) + seat), **marks))


bench(0, '..................bb....',                   # half a log on two stones, a wooden cup
         '..................bb....',
         '.llllllllllllllllllllll.',
         'lwbbbbbwwbbbbbbbwwbbbbbl',
         '.BBBbbBBBBBbbBBBBBBbbBB.',
         '...zzzZ..........zzzZ...',
         '...zzZZ..........zzZZ...', seat=2)
bench(1, '.v....................v.',                   # white, with a back
         '.vvvvvvvvvvvvvvvvvvvvvv.',
         '.v....................V.',
         '.vVVVVVVVVVVVVVVVVVVVVV.',
         '.v....................V.',
         'vvvvvvvvvvvvvvvvvvvvvvvv',
         '.V....................V.',
         '.V....................V.', seat=5)
bench(2, 'a......................a',                   # iron, brass knobs, a curl for an arm
         'gg.gg.gg.gg.gg.gg.gg.ggg',
         'g.g..g..g..g..g..g..g..g',
         'gg.gg.gg.gg.gg.gg.gg.ggg',
         'g......................g',
         'cccccccccccccccccccccccc',
         '.CCCCCCCCCCCCCCCCCCCCCC.',
         '.gg..................gg.',
         'gg....................gg', seat=5)
bench(3, '.................rrrrr..',                   # a plank on breeze blocks, the cool box
         '.................eeeee..',
         '.................rrrRR..',
         'eeeeeeeeeeeeeeeeeeeeeeee',
         'kkkkkkkkkkkkkkkkkkkkkkkk',
         '..tttttt........ttttTT..',
         '..tT.TtT........tT.TtT..',
         '..tttttt........ttttTT..', seat=3)
bench(4, '...................2.3..',                   # cedar on a block, light under it, a pot of grass
         '..................23232.',
         '..................nnnnn.',
         '.cccccccccccccccccnnnnn.',
         '.CCCCCCCCCCCCCCCCCnnnnn.',
         '....LLLLLLLLLLLLL.nnnnn.',
         '....UUUUUUUUUUUUU.nnnnn.',
         '....UUUUUUUUUUUUU.nnnnn.', seat=3, light=(10, 7))
bench(5, 'p......................p',                   # it hangs in the air and bends a little
         'ppp..................ppP',
         '.pppppp..........pppppP.',
         '..PPpppppppppppppppPPP..',
         '.....PPPPPPPPPPPPPP.....',
         '.......ffffffffff.......',
         '........................',
         '..........ffff..........', seat=3, light=(11, 8))
