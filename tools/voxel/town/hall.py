"""NAME: THE BLUE NODE over the band, in the writing of its age: a music hall's painted board under two gas globes (19th),
the neon that was always there (20th), a thin line of light (21st), solid letters of
light on a curve round the stage (22nd). PIANO: the upright of the music
hall and of the club, seen from the player's end of it: he sits to its left, and the keys are his. It stands in front
of the laptop. There is no club in the 17th and 18th (the fire is it), and no piano after the 20th."""
from town_kit import *  # noqa: F403


def spell(a, x, y, words, font, ink, gap=1, space=4):
    """letter by letter; ink(column, row, letter) says which colour, None leaves it open"""
    for ch in words:
        if ch == ' ':
            x += space - gap
            continue
        for j, row in enumerate(font[ch]):
            for i, c in enumerate(row):
                if c == '#':
                    colour = ink(i, j, ch)
                    if colour is not None:
                        a.rect(x + i, y + j, x + i, y + j, colour)
        x += len(font[ch][0]) + gap
    return a


def wide(words, font, gap=1, space=4):
    return sum(space - gap if c == ' ' else len(font[c][0]) + gap for c in words) - gap


# ---- 19th: a fat face, as on a playbill: the downstrokes two cells, the rest one, feet on everything
FAT = {
    'B': ('#####.', '.##.##', '.##.##', '.##.#.', '.####.', '.##.##', '.##.##', '.##.##', '#####.'),
    'L': ('####..', '.##...', '.##...', '.##...', '.##...', '.##...', '.##..#', '.##..#', '######'),
    'U': ('###.###', '.##..#.', '.##..#.', '.##..#.', '.##..#.', '.##..#.', '.##..#.', '.##.##.', '..###..'),
    'E': ('######', '.##..#', '.##...', '.##.#.', '.####.', '.##.#.', '.##...', '.##..#', '######'),
    'N': ('##...###', '.##...#.', '.###..#.', '.####.#.', '.#.####.', '.#..###.', '.#...##.', '.#....#.', '###...#.'),
    'O': ('..###..', '.##.##.', '##...##', '##...##', '##...##', '##...##', '##...##', '.##.##.', '..###..'),
    'D': ('#####..', '.##.##.', '.##..##', '.##..##', '.##..##', '.##..##', '.##..##', '.##.##.', '#####..'),
}
SMALL = {
    'T': ('#####', '#.#.#', '..#..', '..#..', '.###.'),
    'H': ('##.##', '.#.#.', '.###.', '.#.#.', '##.##'),
    'E': ('####', '.#.#', '.##.', '.#.#', '####'),
}

# gilt on a blue board; the gas is on it, so the gold is as bright at night as by day
GILT_HI, GILT, GILT_LOW = glow((255, 242, 190)), glow((252, 210, 112)), glow((226, 166, 70))
BOARD, BOARD_EDGE, SHADOW = (26, 52, 96), (44, 80, 132), (12, 22, 44)
BRASS_19, BRASS_DARK_19 = (214, 170, 80), (138, 98, 40)
GAS, GAS_CORE, GAS_RIM = glow((236, 255, 206)), glow((255, 255, 240)), glow((206, 236, 170))


def playbill(low):
    """low: the gas breathes. No higher than this: the square glass ends just over it"""
    w, h = 76, 21
    a = Drawing(w, h)
    top, foot = 6, h - 1
    # the board, with its corners scooped out
    a.rect(0, top, w - 1, foot, BRASS_19).rect(1, top + 1, w - 2, foot - 1, BOARD)
    a.rect(2, top + 2, w - 3, foot - 2, BOARD_EDGE).rect(3, top + 2, w - 4, foot - 2, BOARD)
    for x0, sx in ((0, 1), (w - 1, -1)):
        for y0, sy in ((top, 1), (foot, -1)):
            for i, j in ((0, 0), (1, 0), (0, 1)):
                a.rect(x0 + sx * i, y0 + sy * j, x0 + sx * i, y0 + sy * j, None)
            for i, j in ((2, 0), (2, 1), (1, 1), (0, 2), (1, 2)):
                a.rect(x0 + sx * i, y0 + sy * j, x0 + sx * i, y0 + sy * j, BRASS_19)
    a.rect(3, foot, w - 4, foot, BRASS_DARK_19)
    # THE, on a tablet of its own that stands on the board
    n = wide('THE', SMALL)
    tx = (w - n) // 2
    a.rect(tx - 4, 0, tx + n + 3, top, BRASS_19).rect(tx - 3, 1, tx + n + 2, top + 2, BOARD)
    a.rect(tx - 4, 0, tx - 4, 0, None).rect(tx + n + 3, 0, tx + n + 3, 0, None)
    spell(a, tx + 1, 2, 'THE', SMALL, lambda i, j, c: SHADOW)
    spell(a, tx, 1, 'THE', SMALL, lambda i, j, c: GILT_HI if j < 2 else GILT)
    # BLUE NODE: the shadow first, painted to the lower right
    words = 'BLUE NODE'
    left, y = (w - wide(words, FAT, 2, 6)) // 2, top + 3
    spell(a, left + 1, y + 1, words, FAT, lambda i, j, c: SHADOW, 2, 6)
    spell(a, left, y, words, FAT, lambda i, j, c: GILT_HI if j < 2 else GILT if j < 6 else GILT_LOW, 2, 6)
    # scrolls from the tablet down to the board
    for x0, s in ((tx - 5, -1), (tx + n + 4, 1)):
        for i, j in ((0, 2), (0, 3), (1, 4), (2, 5), (3, 5), (4, 5), (5, 4), (4, 3), (3, 3), (0, 4), (0, 5), (1, 5)):
            a.rect(x0 + s * i, j, x0 + s * i, j, BRASS_19)
    # a gas globe on each shoulder
    for x in (7, w - 8):
        a.rect(x - 2, 5, x + 2, 5, BRASS_DARK_19).rect(x - 1, 4, x + 1, 4, BRASS_19)
        a.rect(x - 1, 0, x + 1, 3, GAS_RIM if low else GAS).rect(x - 2, 1, x + 2, 2, GAS_RIM if low else GAS)
        a.rect(x - 1, 1, x + 1, 2, GAS if low else GAS_CORE).rect(x, 3, x, 3, GAS_CORE)
    return a


piece('NAME', 2, playbill(0), playbill(1), every=700)

# ---- 20th: the neon, as it is (the second has the loose contact)
piece('NAME', 3, old('NEON0'), old('NEON1'))

# ---- 21st: one thin line of light, round at the corners, and under it the node the club is called after
THIN = {
    'T': ('#####', '..#..', '..#..', '..#..', '..#..', '..#..', '..#..', '..#..', '..#..'),
    'H': ('#...#', '#...#', '#...#', '#...#', '#####', '#...#', '#...#', '#...#', '#...#'),
    'E': ('.####', '#....', '#....', '#....', '####.', '#....', '#....', '#....', '.####'),
    'B': ('####.', '#...#', '#...#', '#...#', '####.', '#...#', '#...#', '#...#', '####.'),
    'L': ('#....', '#....', '#....', '#....', '#....', '#....', '#....', '#....', '.####'),
    'U': ('#...#', '#...#', '#...#', '#...#', '#...#', '#...#', '#...#', '#...#', '.###.'),
    'N': ('#...#', '##..#', '##..#', '#.#.#', '#.#.#', '#.#.#', '#..##', '#..##', '#...#'),
    'O': ('.###.', '#...#', '#...#', '#...#', '#...#', '#...#', '#...#', '#...#', '.###.'),
    'D': ('###..', '#..#.', '#...#', '#...#', '#...#', '#...#', '#...#', '#..#.', '###..'),
}
ICE, ICE_LOW = glow((236, 250, 255)), glow((186, 232, 255))
AZURE, AZURE_LOW = glow((110, 196, 255)), glow((70, 156, 250))
EDGE = (18, 26, 66)                      # what keeps a thin light readable over red and gold
LINE, LINE_FAINT = glow((96, 176, 250)), glow((62, 112, 196))


def edged(a, x, y, words, font, ink, gap, space):
    """with a deep blue edge below and to the right, only where there is nothing"""
    under = Drawing(a.w, a.h)
    spell(under, x, y, words, font, ink, gap, space)
    for j in range(a.h):
        for i in range(a.w):
            if under.cells[j][i] is None and ((i and under.cells[j][i - 1] is not None) or (j and under.cells[j - 1][i] is not None)):
                a.rect(i, j, i, j, EDGE)
    return a.put(under)


def thin_light(k):
    words = 'THE BLUE NODE'
    n = wide(words, THIN, 2, 6)
    w = n + 4
    a = Drawing(w, 15)
    edged(a, 2, 0, words, THIN, lambda i, j, c: (AZURE if j < 5 else AZURE_LOW) if c in 'BLU' else (ICE if j < 5 else ICE_LOW), 2, 6)
    # BLUE's own E is blue as well
    bx = 2 + wide('THE ', THIN, 2, 6) + 2 + wide('BLU', THIN, 2, 6) + 2
    spell(a, bx, 0, 'E', THIN, lambda i, j, c: AZURE if j < 5 else AZURE_LOW, 2, 6)
    # the graph: a line, three nodes on it, and a pulse that runs from one to the next
    a.rect(4, 12, w - 5, 12, LINE_FAINT)
    nodes = (3, w // 2, w - 4)
    for x in nodes:
        a.rect(x - 1, 11, x + 1, 13, LINE).rect(x - 2, 12, x + 2, 12, LINE).rect(x, 12, x, 12, ICE)
    px = nodes[0] + (nodes[2] - nodes[0]) * (k * 2 + 1) // 12
    if all(abs(px - x) > 4 for x in nodes):
        a.rect(px - 2, 12, px + 2, 12, ICE_LOW)
    return a


piece('NAME', 4, *[thin_light(k) for k in range(6)], every=250)

# ---- 22nd: a hologram. Whole solid letters of light that stand in the air on a curve round the stage, the ends
# lower than the middle. One even light, nothing under it and nothing behind it
SOLID = {
    'T': ('######', '######') + ('..##..',) * 8,
    'H': ('##..##',) * 4 + ('######',) * 2 + ('##..##',) * 4,
    'E': ('######', '######', '##....', '##....', '#####.', '#####.', '##....', '##....', '######', '######'),
    'B': ('#####.', '######', '##..##', '##..##', '#####.', '#####.', '##..##', '##..##', '######', '#####.'),
    'L': ('##....',) * 8 + ('######',) * 2,
    'U': ('##..##',) * 8 + ('######', '.####.'),
    'N': ('##...##', '###..##', '###..##', '####.##', '##.#.##', '##.####', '##..###', '##..###', '##...##', '##...##'),
    'O': ('.####.', '######') + ('##..##',) * 6 + ('######', '.####.'),
    'D': ('####..', '#####.') + ('##..##',) * 6 + ('#####.', '####..'),
}
LIGHT = glow((214, 250, 255))
SAG = 6


def hologram():
    words = 'THE BLUE NODE'
    n = wide(words, SOLID, 2, 6)
    a = Drawing(n, 10 + SAG)
    x = 0
    for ch in words:
        if ch == ' ':
            x += 4                                            # a space of six, of which two are there already
            continue
        off = (x + len(SOLID[ch][0]) / 2 - n / 2) / (n / 2)   # -1 at the left end, 1 at the right
        spell(a, x, round(SAG * off * off), ch, SOLID, lambda i, j, c: LIGHT)
        x += len(SOLID[ch][0]) + 2
    return a


piece('NAME', 5, hologram())
piece('NAME', (0, 1), nothing())

# ---- The upright. He is to the left of it: the keyboard reaches out to him, we see the case's side and a little of its
# front, and it goes down to the floor in one piece, because behind it is what he used to type on
IVORY_KEY, IVORY_LOW, EBONY = (246, 240, 224), (196, 188, 170), (24, 20, 22)


def upright(wood, light, dark, deep, trim):
    a = Drawing(22, 22)
    # the case: its side, to the right, and the narrow of its front, to the left
    a.rect(9, 6, 20, 20, wood)
    a.rect(9, 6, 12, 20, dark).rect(13, 6, 13, 20, light).rect(20, 6, 20, 20, dark)
    a.rect(15, 7, 18, 11, deep).rect(16, 8, 18, 11, wood).rect(15, 12, 18, 12, light)                # a sunk panel, above and below
    a.rect(15, 15, 18, 18, deep).rect(16, 16, 18, 18, wood).rect(15, 19, 18, 19, light)
    # the lid and the plinth stand out
    a.rect(7, 4, 21, 4, light).rect(7, 5, 21, 5, wood).rect(8, 6, 21, 6, deep)
    a.rect(8, 20, 21, 20, light).rect(8, 21, 21, 21, deep)
    # below the keys: the knee board, set back in the shadow, and a turned leg in front of it
    a.rect(3, 15, 12, 20, deep).rect(4, 21, 12, 21, deep)
    a.rect(2, 15, 3, 20, wood).rect(2, 15, 2, 20, light).rect(1, 16, 4, 16, wood).rect(1, 19, 4, 19, wood).rect(1, 20, 4, 21, dark)
    a.rect(6, 19, 8, 19, trim).rect(8, 20, 8, 20, trim)                                              # a pedal
    # the keyboard: a shelf that reaches out. Its keys, long and white, the short black ones behind them
    a.rect(0, 11, 11, 11, IVORY_KEY)
    for x in (1, 3, 6, 8, 10):
        a.rect(x, 11, x, 11, EBONY)
    a.rect(0, 12, 11, 12, IVORY_KEY)
    for x in (2, 5, 8):
        a.rect(x, 12, x, 12, IVORY_LOW)
    a.rect(0, 13, 12, 13, light).rect(0, 14, 12, 14, dark)
    a.rect(11, 9, 12, 12, wood).rect(11, 9, 12, 9, light).rect(13, 10, 13, 14, deep)                # the cheek
    return a


# 19th: rosewood, a sheet of music on its desk, pleated silk, and two candles in brass arms on the front
ROSE, ROSE_LIGHT, ROSE_DARK, ROSE_DEEP = (150, 70, 46), (206, 118, 74), (108, 46, 34), (68, 28, 24)
SILK, SILK_DARK, PAPER, NOTE = (110, 168, 128), (68, 118, 96), (250, 244, 224), (168, 150, 140)
WAX, WICK = (246, 238, 214), glow((255, 250, 220))
for c in (FLAME_HOT, FLAME):
    glow(c)


def salon(k):
    a = upright(ROSE, ROSE_LIGHT, ROSE_DARK, ROSE_DEEP, BRASS_19)
    # silk behind fretwork, in the side
    a.rect(15, 7, 18, 11, SILK).rect(16, 7, 16, 11, SILK_DARK).rect(18, 7, 18, 11, SILK_DARK).rect(15, 12, 18, 12, BRASS_19)
    # the music
    a.rect(6, 7, 10, 9, PAPER).rect(7, 6, 11, 6, PAPER).rect(7, 10, 12, 10, BRASS_19)
    a.rect(7, 7, 9, 7, NOTE).rect(7, 9, 8, 9, NOTE)                                                 # two lines of it
    # a candle on a brass arm at each corner of the case
    for n, (x, foot) in enumerate(((7, 3), (19, 3))):
        lean = (0, 1, 0, -1)[(k + n * 2) % 4]
        a.rect(x - 1, foot, x + 1, foot, BRASS_19).rect(x, foot - 1, x, foot - 1, WAX)
        a.rect(x, 1, x, 1, WICK).rect(x + lean, 0, x + lean, 0, FLAME_HOT)
    return a


piece('PIANO', 2, *[salon(k) for k in range(4)], every=170)

# 20th: black lacquer that has seen a lot of nights: the front board is off and the hammers show, a green lamp burns on
# it, and somebody's glass has stood there since the first set
JET, JET_LIGHT, JET_DARK, JET_DEEP = (44, 40, 52), (112, 106, 134), (28, 24, 34), (16, 13, 20)
LAMP_GREEN, LAMP_GREEN_HI, LAMP_GLOW = glow((64, 184, 128)), glow((160, 240, 190)), glow((255, 232, 168))
AMBER, GLASS_LIT, FELT = (214, 134, 40), (214, 232, 240), (190, 48, 44)


def club_piano():
    a = upright(JET, JET_LIGHT, JET_DARK, JET_DEEP, BRASS_19)
    # inside: strings, and the row of red felt and wood
    a.rect(9, 7, 12, 10, JET_DEEP)
    for x in (9, 11):
        a.rect(x, 7, x, 7, BRASS_19).rect(x, 8, x, 8, FELT).rect(x, 9, x, 10, IVORY_KEY)
    for x in (10, 12):
        a.rect(x, 7, x, 8, BRASS_DARK_19).rect(x, 9, x, 9, FELT).rect(x, 10, x, 10, IVORY_KEY)
    # the lamp: a long green shade, low on the lid, and its light
    a.rect(9, 1, 13, 1, LAMP_GREEN_HI).rect(8, 2, 14, 2, LAMP_GREEN).rect(9, 3, 13, 3, LAMP_GLOW).rect(11, 3, 11, 3, BRASS_19)
    # the glass
    a.rect(17, 1, 19, 3, GLASS_LIT).rect(18, 2, 18, 3, AMBER).rect(17, 3, 19, 3, AMBER).rect(17, 1, 17, 1, (255, 255, 255))
    return a


piece('PIANO', 3, club_piano())
piece('PIANO', (0, 1, 4, 5), nothing())
