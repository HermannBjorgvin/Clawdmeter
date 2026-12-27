"""YARD: beside his house, what grows and lives there, three small things an age; one of them keeps the grass short.
MILL: far behind the fields, so a silhouette, and it moves in every age."""
from town_kit import *  # noqa: F403

# ---- MILL. The mill's marks aren't played where it stands, so the steam is in the frames.


def spin(a, cx, cy, turn, arms, length, c, start=2):
    """straight arms from a hub"""
    for q in range(arms):
        th = turn + q * 2 * math.pi / arms
        for i in range(start * 2, length * 2 + 1):
            a.rect(round(cx + i * .5 * math.cos(th)), round(cy + i * .5 * math.sin(th)), round(cx + i * .5 * math.cos(th)), round(cy + i * .5 * math.sin(th)), c)


# 17th: a post mill of split wood on a trestle, and nothing about it is straight
CLOTH, CLOTH_DARK = (222, 204, 160), (184, 162, 118)
post = []
for f in range(4):
    a = Drawing(36, 38)
    for y in range(27, 38):                                     # the trestle
        k = y - 27
        a.rect(18 - k, y, 19 - k, y, WOOD_DARK).rect(21 + k * 8 // 11, y, 22 + k * 8 // 11, y, WOOD_DARK)
    a.rect(19, 24, 21, 37, WOOD)
    for y in range(12, 28):                                     # the box, leaning
        lean = (27 - y) // 6
        a.rect(13 + lean, y, 26 + lean, y, BARK_DARK).rect(13 + lean, y, 17 + lean, y, WOOD_DARK)
    for y in range(6, 12):
        a.rect(20 - (y - 4), y, 21 + (y - 3), y, STRAW_DARK).rect(20 - (y - 4), y, 20, y, STRAW)
    a.rect(23, 20, 24, 22, BARK_DARK)
    turn = f / 4 * math.pi / 2 + .25
    for q in range(4):                                          # sails: a spar, and patched cloth beside it
        th = turn + q * math.pi / 2
        c, s = math.cos(th), math.sin(th)
        for i in range(8, 29):
            r = i * .5
            for w in (1, 2, 3):
                if w == 3 and (i + q * 3) % 9 < 3:
                    continue                                    # torn
                a.rect(round(16 + r * c - w * .8 * s), round(17 + r * s + w * .8 * c), round(16 + r * c - w * .8 * s), round(17 + r * s + w * .8 * c), CLOTH if w < 3 else CLOTH_DARK)
        spin(a, 16, 17, th, 1, 15, WOOD_DARK, 0)
    a.rect(15, 16, 17, 18, BARK_DARK)
    post.append(a)
piece('MILL', 0, *post, every=240)

# 18th: the windmill, as it has always been, with new canvas on its sails and its boards tarred brown: something white that
# turns before something dark is what one sees of it from the lane
CANVAS = {(206, 200, 188): (244, 246, 244), IVORY: (255, 255, 252), (232, 226, 210): (134, 108, 90), PLASTER_DARK: (106, 84, 72)}


def new_canvas(a):
    a.cells = [[CANVAS.get(c, c) for c in row] for row in a.cells]
    return a


piece('MILL', 1, *[new_canvas(old('MILL%d' % f)) for f in (3, 2, 1, 0)], every=180)

# 19th: the tower is brick now, and an engine helps: a tall chimney that steams
BRICK_RED, BRICK_DARK = (150, 70, 56), (112, 50, 44)
SOOT, BRASS_GOLD = (62, 62, 72), (214, 170, 80)
PUFF, PUFF_SHADE = (238, 240, 244), (204, 210, 222)
works = []
for f in range(4):
    a = Drawing(40, 42)
    for y in range(17, 42):                                     # the tower
        half = 6 + (y - 17) // 6
        a.rect(12 - half, y, 12 + half, y, BRICK_RED).rect(12 + half - 3, y, 12 + half, y, BRICK_DARK)
    a.rect(5, 26, 19, 26, IVORY).disc(12, 16, 6.2, SOOT).rect(5, 17, 19, 18, IVORY)
    for y in (22, 30):
        a.rect(10, y, 11, y + 2, LAMPLIGHT)
    a.rect(20, 30, 29, 41, BRICK_DARK)                          # the engine house
    a.rect(19, 29, 30, 30, SOOT)
    for x in (22, 26):
        a.rect(x, 33, x + 1, 36, LAMPLIGHT)
    a.rect(31, 13, 34, 41, BRICK_RED).rect(33, 13, 34, 41, BRICK_DARK).rect(30, 12, 35, 13, SOOT).rect(31, 17, 34, 17, BRASS_GOLD)
    for i in range(3):                                          # steam, white, never smog
        u = i + f / 4
        x, y, r = 32.5 + u * 2.2, 10 - u * 3, 1.2 + u * .75
        a.disc(x, y, r, PUFF_SHADE).disc(x - .4, y - .5, r - .5, PUFF)
    turn = f / 4 * math.pi / 2 + .4
    for q in range(4):
        th = turn + q * math.pi / 2
        c, s = math.cos(th), math.sin(th)
        for i in range(7, 25):
            r = i * .5
            for w in (1, 2):
                a.rect(round(12 + r * c - w * s), round(15 + r * s + w * c), round(12 + r * c - w * s), round(15 + r * s + w * c), IVORY if i % 4 else (190, 186, 172))
        spin(a, 12, 15, th, 1, 12, WOOD_DARK, 0)
    a.rect(11, 14, 13, 16, BRASS_GOLD)
    works.append(a)
piece('MILL', 2, *works, every=220)

# 20th: a silo, its round cap chequered red and white. Nothing on it moves
CHROME, CHROME_DARK, TAR = (176, 180, 188), (130, 134, 146), (60, 62, 70)
a = Drawing(19, 40)
for y in range(1, 10):
    half = int(math.sqrt(8.6 * 8.6 - (9 - y) ** 2) + .3)
    for x in range(9 - half, 10 + half):
        red = ((x + 3) // 4 + (y - 1) // 3) % 2
        a.rect(x, y, x, y, ((226, 62, 50), (178, 44, 40))[x > 13] if red else ((250, 248, 240), (206, 204, 204))[x > 13])
a.rect(8, 0, 10, 0, CHROME).rect(1, 10, 17, 39, (244, 236, 208)).rect(13, 10, 17, 39, (204, 196, 170)).rect(0, 10, 18, 10, CHROME_DARK)
for y in (17, 24, 31):
    a.rect(1, y, 17, y, CHROME).rect(13, y, 17, y, CHROME_DARK)
a.rect(7, 34, 11, 39, TAR).rect(3, 11, 3, 39, TAR).rect(5, 11, 5, 39, TAR)
for y in range(13, 39, 3):
    a.rect(4, y, 4, y, TAR)
piece('MILL', 3, a)

# 21st: a turbine, three thin blades
turbines = []
for f in range(4):
    a = Drawing(35, 41)
    a.rect(17, 15, 18, 40, WHITE).rect(18, 15, 18, 40, (190, 192, 186)).rect(16, 30, 18, 40, WHITE).rect(18, 30, 18, 40, (190, 192, 186))
    th = f / 4 * 2 * math.pi / 3 - math.pi / 2
    for q in range(3):
        t = th + q * 2 * math.pi / 3
        for i in range(2, 33):
            r = i * .5
            x, y = round(17 + r * math.cos(t)), round(14 + r * math.sin(t))
            a.rect(x, y, x + (i < 17), y, WHITE)
    a.rect(16, 13, 19, 15, WHITE).rect(17, 14, 18, 15, (146, 150, 160))
    turbines.append(a)
piece('MILL', 4, *turbines, every=120)

# 22nd: a ring that turns in the air, on nothing, with a garden on its back
PEARL, PEARL_SHADE = (244, 240, 248), (206, 204, 222)
MINT_GLOW, CYAN_GLOW = glow((150, 255, 200)), glow((120, 236, 250))
LEAF, LEAF_DARK, LEAF_LIGHT = (104, 156, 66), (70, 120, 52), (150, 190, 88)
rings = []
for f in range(8):
    a = Drawing(36, 42)
    bob = (0, 0, 1, 1, 1, 1, 0, 0)[f]
    cx, cy = 17.5, 17 + bob
    for y in range(42):
        for x in range(36):
            r = math.hypot(x - cx, y - cy)
            if 10.6 <= r <= 14.4:
                th = (math.atan2(y - cy, x - cx) / (2 * math.pi) * 3 - f / 8) % 1      # three lights go round
                lit = 11.6 <= r <= 13.4 and th < .36
                a.rect(x, y, x, y, (MINT_GLOW if th < .18 else CYAN_GLOW) if lit else PEARL if x - cx + y - cy < 4 else PEARL_SHADE)
    spin(a, 17.5, cy, f / 8 * 2 * math.pi / 3, 3, 8, PEARL_SHADE, 3)
    a.disc(cx, cy, 2.6, CYAN_GLOW).disc(cx - .5, cy - .5, 1.2, (220, 250, 255))
    for x, r, c in ((10, 1.8, LEAF_DARK), (13, 2.3, LEAF), (17.5, 2.8, LEAF_DARK), (22, 2.3, LEAF), (25, 1.8, LEAF_DARK), (16.6, 1.5, LEAF_LIGHT), (21, 1, LEAF_LIGHT)):
        y = cy - math.sqrt(14.4 * 14.4 - (x - cx) ** 2) + (-1.2 if c == LEAF_LIGHT else 0)
        a.disc(x, y, r, c)
    for x, y, n in ((9, 26, 6), (26, 26, 4)):                   # vines hang from it
        a.rect(x, y + bob, x, y + n + bob, LEAF_DARK).rect(x + 1, y + 2 + bob, x + 1, y + 2 + bob, LEAF)
    a.rect(15, 34 + bob, 20, 34 + bob, CYAN_GLOW).rect(16, 37, 19, 37, MINT_GLOW).rect(17, 40, 18, 40, CYAN_GLOW)      # what holds it up
    rings.append(a)
piece('MILL', 5, *rings, every=200)

# ---- YARD. One canvas in every age, so that nothing jumps when a century turns.

LEAF, LEAF_DARK, LEAF_LIGHT = (104, 156, 66), (70, 120, 52), (150, 190, 88)
SOIL, SOIL_DARK = (132, 90, 58), (96, 64, 44)
CREAM, CREAM_SHADE, CREAM_DEEP = (242, 236, 222), (208, 198, 180), (168, 156, 144)
COMB, BEAK = (204, 56, 46), (240, 176, 56)
INK = (44, 36, 40)


def yard():
    return Drawing(20, 16)


def on(a, x, rows, key, up=0):
    """a small thing in letters, standing on the ground (or so far above it)"""
    return a.rows(x, a.h - len(rows) - up, rows, key)


def frames(age, every, drawings):
    piece('YARD', age, *[d.snow(1) for d in drawings], every=every)


# 17th: turnips, a hen, and her chick
TURNIPS = ('.g..l.',
           'lg.glg',
           '.gg.g.',
           '..g.g.',
           '.pp.pp',
           '.ww.ww',
           'sssSss',
           'SSSSSS')
HEN_UP = ('..c.......',
          '.cc.......',
          '.oko....d.',
          'yooo...dod',
          '.roooooood',
          '..ooOOOooo',
          '..oooOOOo.',
          '...ooooo..',
          '....y.y...',
          '...yy.yy..')
HEN_PECK = ('..........',
            '..........',
            '.......dd.',
            '....oooodd',
            '..ooOOOooo',
            '.coooOOOoo',
            'ccoooooo..',
            'okoo.y.y..',
            '.y...y.y..',
            'y...yy.yy.')
CHICK = ('.hh.',
         'ykhh',
         '.hhh',
         '.y.y')
seq = []
for hen, hop in ((HEN_UP, 0), (HEN_UP, 0), (HEN_PECK, 0), (HEN_UP, 1), (HEN_PECK, 0), (HEN_PECK, 1)):
    a = yard()
    on(a, 0, TURNIPS, {'g': LEAF, 'l': LEAF_LIGHT, 'p': (156, 84, 144), 'w': CREAM, 's': SOIL, 'S': SOIL_DARK})
    on(a, 6, hen, {'o': CREAM, 'O': CREAM_SHADE, 'd': CREAM_DEEP, 'c': COMB, 'r': COMB, 'k': INK, 'y': BEAK})
    on(a, 16, CHICK, {'h': (248, 232, 140), 'k': INK, 'y': BEAK}, up=hop)
    seq.append(a)
frames(0, 420, seq)

# 18th: herbs, a straw skep on its stool, and a sheep that sees to the grass
HERBS = ('.v..',
         '.V.v',
         '.g.V',
         'vg.g',
         '.ggl',
         'lgGg',
         'GgGg')
SKEP = ('..s..',
        '.sss.',
        '.SSS.',
        'sssss',
        'SSSSS',
        'sskss',
        'wwwww',
        '.W.W.',
        '.W.W.')
SHEEP_UP = ('..ooo......',
            '.ooooo.....',
            'ffkfkff....',
            '..fff.ooo..',
            '..fffoooooo',
            '...oooooooo',
            '...OooooOOo',
            '....OOOOOO.',
            '....f.f.f.f',
            '....f.f.f.f')
SHEEP_GRAZE = ('...........',
               '.....ooo...',
               '....oooooo.',
               '...ooooooo.',
               '..Ooooooooo',
               '.ffOooooooo',
               'ffffOooOOO.',
               'kff.OOOOO..',
               'fff.f.f.f.f',
               '....f.f.f.f')
seq = []
for i, sheep in enumerate((SHEEP_GRAZE, SHEEP_GRAZE, SHEEP_GRAZE, SHEEP_GRAZE, SHEEP_UP, SHEEP_UP)):
    a = yard()
    on(a, 0, HERBS, {'v': (168, 124, 214), 'V': (130, 92, 180), 'g': LEAF, 'G': LEAF_DARK, 'l': LEAF_LIGHT})
    on(a, 3, SKEP, {'s': STRAW, 'S': STRAW_DARK, 'k': INK, 'w': WOOD, 'W': WOOD_DARK})
    on(a, 9, sheep, {'o': CREAM, 'O': CREAM_SHADE, 'f': (78, 62, 58), 'k': CREAM})
    for bx, by in (((1, 4), (7, 3)), ((2, 2), (9, 4)), ((5, 2), (8, 6)))[i % 3]:      # bees
        a.rect(bx, by, bx, by, (232, 180, 40)).rect(bx + 1, by, bx + 1, by, INK)
    seq.append(a)
frames(1, 650, seq)

# 19th: dahlias in one row, staked, and the push mower on its own strip of mown lawn
HEAD = ('.AA.',
        'AAAA',
        'AccA',
        'aAAa',
        '.aa.')
a = yard()
for x, top, dark, light in ((0, 3, (214, 96, 160), (246, 156, 204)), (4, 0, (188, 40, 72), (226, 80, 108)), (8, 4, (118, 62, 150), (166, 110, 196))):
    a.rect(x + 2, top + 5, x + 2, 15, WOOD)                     # its stake
    a.rect(x + 1, top + 5, x + 1, 15, LEAF_DARK)
    for y in range(top + 6, 12, 3):
        a.rect(x, y, x, y, LEAF_LIGHT).rect(x + 2, y + 1, x + 2, y + 1, LEAF)
    a.rows(x, top, HEAD, {'a': dark, 'A': light, 'c': (236, 184, 72)})
on(a, 0, ('.l..l..l..l.',
          'lggllgglggg.',
          'gGgGgGgGgGg.',
          'GgGGGgGGgGG.'), {'g': LEAF, 'G': LEAF_DARK, 'l': LEAF_LIGHT})
on(a, 14, ('....kk',
           '....k.',
           '....k.',
           '...k..',
           '...k..',
           '..k...',
           '..k...',
           'ggkg..',
           'ggggg.',
           'wmwkkk',
           'mwmkwk',
           'wmwkkk'), {'k': (62, 62, 72), 'g': (46, 106, 82), 'w': (236, 240, 244), 'm': (116, 122, 134)}, up=1)      # the reel in front, its wheel behind
on(a, 14, ('lLlLlL',), {'l': LEAF_LIGHT, 'L': (178, 214, 108)})
frames(2, 900, [a])

# 20th: the sprinkler going round, the flamingo, the petrol mower
FLAMINGO = ('..ppp...',
            '.ppkp...',
            'kwp.pp..',
            'k...pp..',
            '...pp...',
            '..pp....',
            '..pp....',
            '..pppp..',
            '..ppPPpp',
            '...pPPP.',
            '....pp..',
            '....l...',
            '....l...',
            '....l...',
            '...ll...')
MOWER = ('......kk',
         '.....c..',
         '....c...',
         '.ee.c...',
         'eEEc....',
         'gggcgg..',
         'gGGGGGg.',
         'kkGGGkk.',
         'kc...kc.')
SPRAY = (((0, 8), (1, 7), (2, 8), (0, 11), (4, 10), (6, 9)),
         ((0, 10), (1, 8), (3, 7), (4, 8), (5, 11), (6, 7)),
         ((2, 11), (1, 10), (4, 6), (5, 6), (6, 8), (0, 13)))
seq = []
for f in range(3):
    a = yard()
    for x, y in SPRAY[f]:
        a.rect(x, y, x, y, (196, 232, 252))
    on(a, 0, ('.ccc.',
              '..c..',
              '.ddd.',
              'd.d.d'), {'c': (176, 180, 188), 'd': (60, 62, 70)})
    on(a, 5, FLAMINGO, {'p': (244, 124, 170), 'P': (206, 82, 138), 'k': INK, 'w': CREAM, 'l': (232, 150, 170)})
    on(a, 12, MOWER, {'k': (60, 62, 70), 'c': (176, 180, 188), 'e': (60, 62, 70), 'E': (102, 106, 116), 'g': (64, 150, 140), 'G': (46, 116, 112)})
    seq.append(a)
frames(3, 260, seq)

# 21st: a raised bed, the heat pump, and on the lawn the mower that bumps about and turns round
CEDAR, CEDAR_DARK, ANTHRACITE = (150, 118, 92), (114, 88, 70), (52, 56, 64)
RENDER, RENDER_SHADE = (240, 240, 236), (196, 198, 196)
LED = glow((220, 236, 255))
BED = ('...t..',
       '.l.lt.',
       'lgltgl',
       'ggllgg',
       'GgGgGg',
       'cccccc',
       'CCCCCC',
       'cccccc',
       '.a..a.',
       '.a..a.')
PUMP = ('wwwwwww',
        'waaawww',
        'aAAAaws',
        'aAaAaws',
        'aAAAaws',
        'waaawww',
        'wwwwwww',
        'sssssss',
        '.a...a.',
        '.a...a.')
BOT = ('...r...',
       '..bbb..',
       '.bbbbdL',
       'aaaaaaa',
       '.kk..k.')
seq = []
for x, right in ((13, False), (12, False), (11, False), (11, True), (12, True), (13, True), (13, True), (13, False)):
    a = yard()
    on(a, 0, BED, {'l': LEAF_LIGHT, 'g': LEAF, 'G': LEAF_DARK, 't': (204, 56, 46), 'c': CEDAR, 'C': CEDAR_DARK, 'a': ANTHRACITE})
    on(a, 7, PUMP, {'w': RENDER, 's': RENDER_SHADE, 'a': ANTHRACITE, 'A': (116, 122, 134)})
    on(a, x, BOT if right else tuple(r[::-1] for r in BOT), {'b': (96, 140, 170), 'd': (150, 190, 214), 'L': LED, 'r': (204, 56, 46), 'a': ANTHRACITE, 'k': (30, 32, 40)}, up=1)      # its eye looks where it goes
    on(a, 9, ('lLlLlLlLlLl',), {'l': LEAF_LIGHT, 'L': (178, 214, 108)})
    seq.append(a)
frames(4, 500, seq)

# 22nd: gardens that hang in the air, moss that shines, and a hare come to see
HIGH = ('...m.....',
        '..mMm.l..',
        '.l.g.lgl.',
        'lgglgggg.',
        'wwwwwwwww',
        'gwwwwwwws',
        'g.wwwwssg',
        'm...cc..g',
        '........m')
LOW = ('..c....',
       '.cCc.l.',
       '.lg.lg.',
       'wwwwwww',
       'gwwwwsg',
       'm.cc..g',
       '......m')
HARE_A = ('.o.o....',
          '.o.o....',
          '.opop...',
          'oooo....',
          'okooooo.',
          'noooooot',
          '.oOoooOt',
          '.oOOOoO.',
          '.oo.ooo.')
HARE_B = ('.o......',
          '.o......',
          '.opoo...',
          'ooooppo.',
          'okooooo.',
          'noooooot',
          '.oOoooOt',
          '.oOOOoO.',
          '.oo.ooo.')
seq = []
for high, low, hare in ((0, 1, HARE_A), (0, 1, HARE_A), (1, 1, HARE_A), (1, 0, HARE_A), (1, 0, HARE_B), (0, 0, HARE_A)):
    a = yard()
    on(a, 0, ('..gg...........gg...',
              '.ggmg..g..g..ggmgg..',
              'GggggGGggGGGgGggggGG'), {'g': (70, 150, 110), 'G': (44, 108, 88), 'm': MINT_GLOW})
    a.rows(0, high, HIGH, {'w': PEARL, 's': PEARL_SHADE, 'g': LEAF, 'l': LEAF_LIGHT, 'm': MINT_GLOW, 'M': (220, 255, 236), 'c': CYAN_GLOW})
    a.rows(13, 2 + low, LOW, {'w': PEARL, 's': PEARL_SHADE, 'g': LEAF, 'l': LEAF_LIGHT, 'm': MINT_GLOW, 'c': CYAN_GLOW, 'C': (220, 250, 255)})
    on(a, 7, hare, {'o': PEARL, 'O': PEARL_SHADE, 'p': (246, 170, 190), 'k': INK, 'n': (246, 170, 190), 't': (255, 255, 255)}, up=1)
    seq.append(a)
frames(5, 600, seq)


# ---- YARD_WINTER: the same places while snow lies. Only what grows is another, and what one puts away; the hens, the sheep,
# the flamingo and the hare stay out. In white is what lies on it for sure; the renderer adds its own on every open top.

SNOWED, SNOWED_SHADE = (240, 244, 252), (198, 208, 228)
TWIG = (112, 84, 62)


def winter(age, every, drawings, snow=1):                        # 0: what lives has none on its back
    piece('YARD_WINTER', age, *[d.snow(snow) for d in drawings], every=every)


# 17th: a bare bed in its furrows, and the hens
seq = []
for hen, hop in ((HEN_UP, 0), (HEN_PECK, 0)):
    a = yard()
    on(a, 0, ('n.n.nn',
              'SnSnSS',
              'sssSss',
              'SSSSSS'), {'s': SOIL, 'S': SOIL_DARK, 'n': SNOWED})
    on(a, 6, hen, {'o': CREAM_SHADE, 'O': CREAM_DEEP, 'd': (140, 124, 112), 'c': COMB, 'r': COMB, 'k': INK, 'y': BEAK})      # a shade darker: they are white, and so is all the rest
    on(a, 16, CHICK, {'h': (248, 222, 110), 'k': INK, 'y': BEAK}, up=hop)
    seq.append(a)
winter(0, 1300, seq, 0)

# 18th: the hive under a cap of snow, nobody flies; the sheep digs for grass
seq = []
for sheep in (SHEEP_GRAZE, SHEEP_UP):
    a = yard()
    on(a, 0, ('.t..',
              '.t.t',
              't.tt',
              '.tt.'), {'t': TWIG})
    on(a, 3, ('..n..',
              '.nnn.',
              'nnnnN',
              'nsssN',
              'sssss',
              'SSSSS',
              'sskss',
              'wwwww',
              '.W.W.',
              '.W.W.'), {'n': SNOWED, 'N': SNOWED_SHADE, 's': STRAW, 'S': STRAW_DARK, 'k': INK, 'w': WOOD, 'W': WOOD_DARK})
    on(a, 9, sheep, {'o': (226, 214, 190), 'O': (186, 172, 150), 'f': (78, 62, 58), 'k': CREAM})
    seq.append(a)
winter(1, 3200, seq, 0)

# 19th: the dahlias are cut and lie under straw, their stakes stand; the spade is still in the bed
a = yard()
on(a, 0, ('..w...w...w..',
          '..w...w...w..',
          '..w...w...w..',
          '.ssssssssss..',
          'sssssssssssss',
          'SsssSssSsssSs',
          'SSSSSSSSSSSSS'), {'w': WOOD, 's': STRAW, 'S': STRAW_DARK})
on(a, 14, ('www',
           '.w.',
           '.w.',
           '.w.',
           '.w.',
           '.w.',
           '.w.',
           'iii',
           'iIi',
           'iIi'), {'w': (150, 110, 74), 'i': (62, 62, 72), 'I': (116, 122, 134)})
winter(2, 0, [a])

# 20th: the flamingo doesn't mind. The mower is under its cover, tied down
a = yard()
on(a, 3, FLAMINGO, {'p': (244, 124, 170), 'P': (206, 82, 138), 'k': INK, 'w': CREAM, 'l': (232, 150, 170)})
on(a, 11, ('.......kk',
           '......m..',
           '.....m...',
           '.cccmcC..',
           'ccccccCC.',
           'rrrrrrRR.',
           'ccccccCC.',
           'ccccccCC.',
           'kk....kk.'), {'c': (64, 130, 122), 'C': (44, 96, 94), 'r': CREAM, 'R': CREAM_SHADE, 'm': (176, 180, 188), 'k': (60, 62, 70)})
winter(3, 0, [a])

# 21st: an empty bed, the heat pump at work, and the mower asleep in its dock, snowed in, one small light on
seq = []
for f in range(2):
    a = yard()
    on(a, 0, tuple('.t..t.' if j == 0 else row for j, row in enumerate(BED[4:])), {'t': TWIG, 'c': CEDAR, 'C': CEDAR_DARK, 'a': ANTHRACITE})
    on(a, 7, PUMP if f else tuple(r.replace('aAAAa', 'aaAaa').replace('aAaAa', 'aAAAa') for r in PUMP), {'w': RENDER_SHADE, 's': (160, 164, 166), 'a': ANTHRACITE, 'A': (116, 122, 134)})
    on(a, 14, ('aaaa..',
               'a..a..',
               'a.nnn.',
               'annnnN',
               'abLbbN',
               'aaaaaa'), {'a': ANTHRACITE, 'n': SNOWED, 'N': SNOWED_SHADE, 'b': (96, 140, 170), 'L': glow((110, 240, 150))})
    seq.append(a)
winter(4, 300, seq)

# 22nd: they shine on, and what falls under them melts: a green ring in the white. The hare sits in it.
# All pearl is a shade darker here: behind it everything is white
PEARL_DEEP = (164, 164, 196)
seq = []
for high, low in ((0, 1), (1, 0)):
    a = yard()
    on(a, 0, ('....ggmgggggggmg....',
              '..ggggggggggggggg...',
              'gGggGGggmGGgGgggGGgg'), {'g': (86, 172, 118), 'G': (52, 124, 92), 'm': MINT_GLOW})
    a.rows(0, high, HIGH, {'w': PEARL_SHADE, 's': PEARL_DEEP, 'g': LEAF, 'l': LEAF_LIGHT, 'm': MINT_GLOW, 'M': (220, 255, 236), 'c': CYAN_GLOW})
    a.rows(13, 2 + low, LOW, {'w': PEARL_SHADE, 's': PEARL_DEEP, 'g': LEAF, 'l': LEAF_LIGHT, 'm': MINT_GLOW, 'c': CYAN_GLOW, 'C': (220, 250, 255)})
    on(a, 7, HARE_A, {'o': PEARL_SHADE, 'O': PEARL_DEEP, 'p': (246, 170, 190), 'k': INK, 'n': (246, 170, 190), 't': (255, 255, 255)}, up=1)
    seq.append(a)
winter(5, 1200, seq, 0)
