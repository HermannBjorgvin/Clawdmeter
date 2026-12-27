"""The props of the voxel world: small pixel drawings of our own. Never Clawd:
he comes from the official frames only (clawd.py). One cell is one of his
pixels.

A new one goes at the end, after the others: the number of a prop is also a die
(how the snow lies on it), so one in the middle changes all that follow.

  python3 tools/voxel/props.py sheet.png     all of them, five times as large
"""
import math
import random

from rows import Rows

LETTERS = {
    'A': '010 101 111 101 101', 'B': '110 101 110 101 110', 'C': '011 100 100 100 011', 'D': '110 101 101 101 110',
    'E': '111 100 110 100 111', 'F': '111 100 110 100 100', 'G': '0111 1000 1011 1001 0111', 'H': '101 101 111 101 101',
    'I': '1 1 1 1 1', 'K': '1001 1010 1100 1010 1001', 'L': '100 100 100 100 111', 'M': '10001 11011 10101 10001 10001',
    'N': '1001 1101 1011 1001 1001', 'O': '0110 1001 1001 1001 0110', 'P': '110 101 110 100 100', 'R': '110 101 110 101 101',
    'S': '011 100 010 001 110', 'T': '111 010 010 010 010', 'U': '101 101 101 101 111', 'W': '10001 10001 10101 11011 10001',
    'Y': '101 101 010 010 010', '1': '010 110 010 010 111', '2': '110 001 010 100 111', '3': '110 001 010 001 110',
    'V': '101 101 101 101 010', ' ': '00 00 00 00 00',
}


class Drawing:
    """w x h cells, None where there is nothing. Corners belong to a rect; all calls can be chained"""

    def __init__(self, w, h):
        self.w, self.h = (w, h)
        self.cells = [[None] * w for _ in range(h)]

    def rect(self, x0, y0, x1, y1, c):
        for y in range(max(0, y0), min(self.h - 1, y1) + 1):
            for x in range(max(0, x0), min(self.w - 1, x1) + 1):
                self.cells[y][x] = c
        return self

    def text(self, x, y, txt, c, letters=LETTERS):
        for ch in txt:
            L = letters[ch].split()
            for j, row in enumerate(L):
                for i, b in enumerate(row):
                    if b == '1':
                        self.rect(x + i, y + j, x + i, y + j, c)
            x += len(L[0]) + 1
        return self

    def disc(self, cx, cy, r, c):
        for y in range(self.h):
            for x in range(self.w):
                if (x - cx) ** 2 + (y - cy) ** 2 <= r * r:
                    self.cells[y][x] = c
        return self


def text_width(txt):
    return sum(len(LETTERS[c].split()[0]) + 1 for c in txt) - 1


DRAWINGS = {}                          # by name, in the order of PROP_* in world_data.h

# ---- New York
TAXI_YELLOW = (246, 190, 44)
TAXI_DARK = (206, 148, 26)
BLACK = (26, 26, 30)
CAR_GLASS = (70, 92, 116)
for f in (0, 1):
    a = Drawing(41, 16)
    a.rect(17, 0, 23, 1, (255, 240, 196))
    a.rect(12, 2, 28, 2, TAXI_DARK)
    a.rect(10, 3, 30, 6, TAXI_YELLOW)
    a.rect(12, 3, 18, 6, CAR_GLASS).rect(20, 3, 27, 6, CAR_GLASS).rect(28, 5, 29, 6, CAR_GLASS)
    a.rect(13, 3, 14, 4, (120, 146, 170)).rect(21, 3, 22, 4, (120, 146, 170))
    a.rect(1, 7, 39, 12, TAXI_YELLOW).rect(0, 8, 40, 11, TAXI_YELLOW).rect(1, 12, 39, 12, TAXI_DARK)
    a.rect(19, 7, 19, 11, TAXI_DARK)
    for x in range(3, 38):
        a.rect(x, 9, x, 9, BLACK if x % 2 else (250, 246, 236))
    a.rect(39, 8, 40, 9, (255, 250, 214)).rect(0, 8, 0, 9, (210, 50, 40)).rect(0, 11, 1, 11, (150, 150, 156))
    a.rect(39, 11, 40, 11, (150, 150, 156))
    for cx in (8, 32):
        a.disc(cx, 12, 3.4, BLACK).disc(cx, 12, 1.5, (150, 152, 158))
        for d in ((0, -1), (0, 1)) if f else ((-1, 0), (1, 0)):
            a.rect(cx + d[0], 12 + d[1], cx + d[0], 12 + d[1], (60, 60, 66))
    DRAWINGS['TAXI%d' % f] = a

IRON = (44, 58, 54)
a = Drawing(13, 35)
a.rect(2, 5, 2, 34, IRON).rect(1, 31, 3, 34, IRON).rect(3, 4, 8, 4, IRON).rect(2, 4, 2, 5, IRON).rect(8, 4, 12, 5, (66, 80, 76))
a.rect(8, 6, 12, 6, (255, 236, 176))
DRAWINGS['LAMP'] = a

RED = (204, 56, 46)
RED_DARK = (156, 38, 34)
a = Drawing(7, 10)
a.rect(2, 0, 4, 0, RED_DARK).rect(1, 1, 5, 2, RED).rect(2, 3, 4, 8, RED).rect(0, 4, 6, 5, RED).rect(3, 4, 3, 5, (230, 196, 90))
a.rect(1, 9, 5, 9, RED_DARK)
DRAWINGS['HYDRANT'] = a

a = Drawing(10, 13)
a.rect(1, 0, 8, 0, (52, 96, 176)).rect(0, 1, 9, 9, (44, 84, 160)).rect(1, 3, 8, 3, (24, 48, 100))
a.rect(3, 5, 6, 6, (236, 240, 246)).rect(1, 10, 1, 12, (30, 56, 110)).rect(8, 10, 8, 12, (30, 56, 110))
DRAWINGS['MAILBOX'] = a

a = Drawing(29, 34)
SUBWAY_GREEN = (38, 96, 74)
a.rect(3, 4, 4, 33, SUBWAY_GREEN).rect(24, 4, 25, 33, SUBWAY_GREEN).disc(3.5, 2, 2.3, (120, 226, 150))
a.disc(24.5, 2, 2.3, (120, 226, 150)).rect(0, 8, 28, 17, (22, 22, 26)).rect(0, 8, 28, 8, (236, 236, 230))
a.text(2, 11, 'SUBWAY', (250, 249, 245)).rect(3, 24, 25, 24, SUBWAY_GREEN).rect(3, 30, 25, 30, SUBWAY_GREEN)
for x in range(7, 24, 4):
    a.rect(x, 24, x, 33, SUBWAY_GREEN)
DRAWINGS['SUBWAY'] = a

WOOD = (128, 88, 58)
WOOD_DARK = (98, 66, 42)
a = Drawing(13, 19)
for i in range(4):
    a.rect(6 - i * 2 + (i > 2), i, 6 + i * 2 - (i > 2), i, (88, 82, 80))
for x in range(1, 12):
    a.rect(x, 4, x, 12, WOOD if x % 3 else WOOD_DARK)
a.rect(1, 6, 11, 6, (70, 60, 54)).rect(1, 10, 11, 10, (70, 60, 54))
for x in (2, 6, 10):
    a.rect(x, 13, x, 18, (64, 58, 56))
a.rect(1, 13, 11, 13, (64, 58, 56))
DRAWINGS['TANK'] = a

for f in (0, 1):
    RAT = (136, 126, 122)
    a = Drawing(24, 8)
    a.rect(2, 2, 3, 3, RAT).rect(1, 3, 8, 5, RAT).rect(0, 4, 0, 4, (232, 150, 150)).rect(2, 3, 2, 3, BLACK)
    a.rect(3, 1, 4, 2, (170, 150, 148)).rect(9, 4, 10, 4, RAT).rect(8, 3, 8, 4, RAT)
    a.rect(9, 5, 12, 5, (210, 150, 146))
    a.rect(2 + f, 6, 2 + f, 6, RAT).rect(6 - f, 6, 6 - f, 6, RAT).rect(7, 7 - f, 7, 7 - f, RAT)
    for i in range(9):
        a.rect(12 + i, 3 - i // 3, 12 + i, 4 + i // 3, (246, 204, 96))
    a.rect(21, 0, 22, 7, (196, 130, 70)).rect(15, 3, 16, 3, (206, 60, 44)).rect(18, 5, 19, 5, (206, 60, 44))
    a.rect(18, 2, 18, 2, (206, 60, 44))
    DRAWINGS['RAT%d' % f] = a


# ---- the race
STEEL = (116, 122, 134)
STEEL_DARK = (78, 82, 94)
a = Drawing(70, 37)
a.rect(0, 2, 69, 10, (34, 36, 44)).rect(0, 2, 69, 2, STEEL).rect(0, 10, 69, 10, STEEL).rect(0, 2, 2, 36, STEEL)
a.rect(67, 2, 69, 36, STEEL).rect(1, 11, 1, 36, STEEL_DARK).rect(68, 11, 68, 36, STEEL_DARK)
a.text(9, 4, 'CLAUDE GP', (250, 249, 245))
for i in range(5):
    a.rect(9 + 8 * i, 11, 14 + 8 * i, 22, (18, 18, 22)).rect(9 + 8 * i, 11, 14 + 8 * i, 11, STEEL_DARK)
DRAWINGS['GANTRY'] = a

a = Drawing(70, 37)
ORANGE = (217, 119, 87)
a.rect(0, 2, 69, 11, ORANGE).rect(0, 2, 69, 2, (240, 160, 130)).rect(0, 11, 69, 11, (150, 78, 54)).rect(0, 2, 3, 36, ORANGE)
a.rect(66, 2, 69, 36, ORANGE).rect(0, 3, 0, 36, (240, 160, 130)).rect(3, 12, 3, 36, (150, 78, 54))
a.rect(66, 12, 66, 36, (240, 160, 130)).text(35 - text_width('ULTRATHINK') // 2, 5, 'ULTRATHINK', (250, 249, 245))
DRAWINGS['ARCH'] = a

IVORY = (240, 236, 226)
# flags in the slipstream
for f in (0, 1):
    for n, c0, c1 in (('A', (217, 119, 87), (240, 160, 130)), ('B', IVORY, (26, 26, 30)), ('C', (106, 155, 204), (146, 190, 230))):
        a = Drawing(12, 15)
        a.rect(0, 0, 0, 14, (150, 150, 156))
        for x in range(1, 12):
            y = 1 + ((x + f * 3) // 3 & 1)
            for j in range(6):
                a.rect(x, y + j, x, y + j, (c1 if x // 2 + j // 2 & 1 else c0) if n == 'B' else c1 if (x + f * 3) // 3 & 1 else c0)
        DRAWINGS['FLAG%s%d' % (n, f)] = a

a = Drawing(94, 12)
a.rect(0, 2, 93, 3, IVORY).rect(2, 4, 91, 5, (150, 150, 156)).rect(0, 2, 93, 2, (250, 249, 245)).rect(0, 4, 1, 4, ORANGE)
a.rect(92, 4, 93, 4, ORANGE)
for x in range(4, 92, 22):
    a.rect(x, 6, x + 1, 11, (78, 82, 94)).rect(x, 0, x + 10, 1, ORANGE)
DRAWINGS['ROOF'] = a

a = Drawing(15, 40)
a.rect(7, 8, 8, 39, (116, 122, 134)).rect(0, 0, 14, 7, (58, 60, 70))
for y in (1, 4):
    for x in (1, 4, 7, 10, 12):
        a.rect(x, y, x + 1, y + 1, (255, 250, 214))
DRAWINGS['MAST'] = a

a = Drawing(58, 20)
PURPLE = (151, 117, 199)
PURPLE_DARK = (110, 82, 152)
PURPLE_LIGHT = (182, 152, 222)
for y in range(16):
    for x in range(56):
        u, w = (x - 27) / 27.5, (y - 7.5) / 7.9
        if u * u + w * w <= 1:
            a.rect(x + 1, y, x + 1, y, PURPLE_LIGHT if w < -0.45 else PURPLE_DARK if w > 0.5 else PURPLE)
a.rect(0, 1, 4, 4, PURPLE_DARK).rect(0, 11, 4, 14, PURPLE_DARK).rect(24, 16, 33, 18, (58, 60, 70))
a.rect(25, 17, 32, 17, (255, 240, 196)).text(29 - text_width('GOOD VIBES') // 2, 5, 'GOOD VIBES', (250, 249, 245))
DRAWINGS['BLIMP'] = a

# the big wheel behind the back straight
for f in range(3):
    a = Drawing(41, 46)
    for y in range(41):
        for x in range(41):
            r = math.hypot(x - 20, y - 20)
            if 16.4 < r < 18.2:
                a.rect(x, y, x, y, IVORY)
    for i in range(8):
        t = (i + f / 3) * math.pi / 4
        for q in range(2, 33):
            X, Y = round(20 + q * 0.5 * math.cos(t)), round(20 + q * 0.5 * math.sin(t))
            a.rect(X, Y, X, Y, (150, 150, 156))
        X, Y = round(20 + 17.6 * math.cos(t)), round(20 + 17.6 * math.sin(t))
        a.rect(X - 1, Y, X + 1, Y + 2, ((217, 119, 87), (106, 155, 204), (240, 190, 90), (151, 117, 199))[i % 4])
    a.disc(20, 20, 1.6, ORANGE)
    for k in range(25):
        a.rect(20 - k // 3, 21 + k, 20 - k // 3, 21 + k, (116, 122, 134))
        a.rect(20 + k // 3, 21 + k, 20 + k // 3, 21 + k, (116, 122, 134))
    DRAWINGS['WHEEL%d' % f] = a

for n in ('HAIKU', 'SONNET', 'OPUS', 'FABLE'):
    a = Drawing(text_width(n), 5)
    a.text(0, 0, n, (250, 249, 245))
    DRAWINGS['AD_' + n] = a


# ---- the crime scene
for d in '123':
    a = Drawing(7, 8)
    a.rect(1, 0, 5, 0, (250, 206, 70)).rect(1, 1, 5, 6, (250, 206, 70)).rect(0, 3, 6, 7, (250, 206, 70))
    a.rect(0, 7, 6, 7, (196, 150, 40)).text(2, 1, d, BLACK)
    DRAWINGS['TENT' + d] = a

for f in (0, 1):
    BUG = (118, 214, 96)
    BUG_DARK = (60, 140, 62)
    a = Drawing(14, 8)
    a.rect(3, 1, 9, 5, BUG).rect(2, 2, 10, 4, BUG).rect(6, 1, 6, 5, BUG_DARK).rect(4, 2, 4, 2, BUG_DARK)
    a.rect(8, 3, 8, 3, BUG_DARK).rect(4, 4, 4, 4, BUG_DARK).rect(11, 2, 12, 4, (46, 60, 52)).rect(12, 2, 12, 2, (255, 80, 60))
    a.rect(13, 0, 13, 0, BUG).rect(12, 1, 12, 1, BUG)
    for x in (3, 6, 9):
        a.rect(x + (f if x != 6 else -f), 6, x + (f if x != 6 else -f), 6, BUG_DARK)
        a.rect(x + (1 - f), 7, x + (1 - f), 7, BUG_DARK)
    DRAWINGS['BUG%d' % f] = a

TAPE = (250, 206, 60)
a = Drawing(132, 8)
a.rect(0, 0, 131, 6, TAPE)
for x in range(132):
    for y in range(7):
        if (x + y) // 4 % 2:
            a.rect(x, y, x, y, BLACK)
a.rect(37, 0, 94, 6, TAPE).text(66 - text_width('DO NOT MERGE') // 2, 1, 'DO NOT MERGE', BLACK).rect(0, 7, 131, 7, (150, 114, 34))
DRAWINGS['TAPE'] = a

# the victim: a green tick. Only the chalk is left of it


def distance_to_line(px, py, x0, y0, x1, y1):
    u = max(0, min(1, ((px - x0) * (x1 - x0) + (py - y0) * (y1 - y0)) / ((x1 - x0) ** 2 + (y1 - y0) ** 2)))
    return math.hypot(px - x0 - u * (x1 - x0), py - y0 - u * (y1 - y0))


a = Drawing(30, 21)
d = lambda x, y: min(distance_to_line(x, y, 5, 11, 11, 16), distance_to_line(x, y, 11, 16, 24, 4))
for y in range(21):
    for x in range(30):
        if 2.7 <= d(x, y) < 3.8:
            a.rect(x, y, x, y, (240, 240, 232))
DRAWINGS['CHALK'] = a


# ---- ball games, music
WHITE = (236, 240, 244)
a = Drawing(26, 40)
a.rect(21, 6, 23, 39, (70, 76, 90)).rect(17, 6, 21, 8, (70, 76, 90)).rect(0, 0, 18, 12, (48, 58, 76)).rect(0, 0, 18, 0, WHITE)
a.rect(0, 12, 18, 12, WHITE).rect(0, 0, 0, 12, WHITE).rect(18, 0, 18, 12, WHITE).rect(5, 5, 13, 5, (226, 86, 54))
a.rect(5, 10, 13, 10, (226, 86, 54)).rect(5, 5, 5, 10, (226, 86, 54)).rect(13, 5, 13, 10, (226, 86, 54))
a.rect(4, 13, 14, 13, (240, 110, 50))
for i in range(5):
    for x in range(5 + i // 2, 14 - i // 2):
        if (x + i) % 2:
            a.rect(x, 14 + i, x, 14 + i, WHITE)
DRAWINGS['HOOP'] = a

# ---- the jazz club
NEON = (106, 176, 255)
NEON_OFF = (38, 58, 104)
BRASS = (240, 190, 90)
BRASS_DARK = (178, 128, 50)
# the O has a loose contact
for f in (0, 1):
    n = text_width('THE BLUE NODE')
    a = Drawing(n, 5)
    a.text(0, 0, 'THE BLUE NODE', NEON)
    if f:
        x = text_width('THE BLUE N') + 1
        for y in range(5):
            for i in range(x, x + 4):
                if a.cells[y][i]:
                    a.cells[y][i] = NEON_OFF
    DRAWINGS['NEON%d' % f] = a

# hi-hat, crash
a = Drawing(31, 17)
a.rect(3, 3, 3, 16, (120, 122, 124)).rect(0, 2, 6, 2, BRASS).rect(1, 3, 5, 3, BRASS_DARK).rect(27, 0, 27, 16, (120, 122, 124))
a.rect(23, 0, 30, 0, BRASS).rect(24, 1, 29, 1, BRASS_DARK)
a.disc(15, 11.5, 5.6, (156, 38, 34)).disc(15, 11.5, 4.5, (240, 226, 196)).text(14, 9, 'C', (217, 119, 87))
a.rect(8, 5, 13, 8, (156, 38, 34)).rect(8, 5, 13, 5, IVORY).rect(17, 5, 22, 8, (156, 38, 34)).rect(17, 5, 22, 5, IVORY)
a.rect(20, 9, 25, 15, (156, 38, 34)).rect(20, 9, 25, 9, IVORY)
DRAWINGS['DRUMS'] = a

a = Drawing(11, 28)
MAPLE_WOOD = (150, 84, 40)
MAPLE_DARK = (98, 52, 26)
a.rect(5, 0, 5, 10, (40, 28, 24)).rect(4, 0, 6, 2, MAPLE_DARK).disc(5, 14, 3.6, MAPLE_WOOD).disc(5, 21, 5.2, MAPLE_WOOD)
a.rect(5, 10, 5, 24, (40, 28, 24)).rect(2, 21, 2, 22, MAPLE_DARK).rect(8, 21, 8, 22, MAPLE_DARK)
a.rect(5, 26, 5, 27, (120, 122, 124))
DRAWINGS['BASS'] = a

a = Drawing(5, 15)
a.rect(2, 2, 2, 14, (120, 122, 124)).rect(1, 0, 3, 2, (58, 60, 70)).rect(0, 14, 4, 14, (58, 60, 70))
DRAWINGS['MIC'] = a

a = Drawing(13, 13)
a.rect(0, 6, 12, 7, (112, 68, 38)).rect(6, 8, 6, 12, (74, 42, 24)).rect(3, 12, 9, 12, (74, 42, 24))
a.rect(3, 3, 4, 5, (156, 38, 34)).rect(3, 1, 4, 2, (255, 226, 110)).rect(8, 3, 10, 4, NEON).rect(9, 5, 9, 5, (240, 236, 226))
DRAWINGS['TABLE'] = a


# ---- green things: round leafy crowns lit from the upper left, in clumps, not noise


def crown(a, discs, pal, seed, ragged=0.22):
    rn = random.Random(seed)
    nz = {}

    def noise(x, y):
        k = (x // 2, y // 2)
        if k not in nz:
            nz[k] = rn.random() - 0.5
        return nz[k]

    for y in range(a.h):
        for x in range(a.w):
            hit = None
            for cx, cy, rx, ry in discs:
                u, v = (x + 0.5 - cx) / rx, (y + 0.5 - cy) / ry
                d = u * u + v * v
                if d < 1 + ragged * noise(x, y) * 2:
                    hit = (u, v, d)
            if hit:
                u, v, d = hit
                l = 0.55 - 0.38 * u - 0.62 * v + 0.42 * noise(x + 40, y + 9)
                a.rect(x, y, x, y, pal[max(0, min(len(pal) - 1, int(l * len(pal))))])
    return a


OAK_LEAVES = [(34, 74, 44), (50, 102, 52), (74, 132, 60), (112, 166, 74), (160, 200, 96)]
LIME_LEAVES = [(58, 92, 40), (88, 128, 50), (126, 164, 62), (168, 198, 84), (206, 224, 120)]
NEEDLES = [(20, 58, 48), (30, 80, 60), (44, 104, 72), (72, 134, 86)]
AUTUMN_LEAVES = [(120, 58, 34), (166, 84, 42), (208, 120, 56), (236, 164, 80)]
BARK = (104, 72, 48)
BARK_LIGHT = (136, 98, 66)
BARK_DARK = (70, 48, 34)
a = Drawing(29, 25)
a.rect(12, 14, 16, 24, BARK).rect(12, 14, 12, 24, BARK_LIGHT).rect(16, 14, 16, 24, BARK_DARK).rect(11, 23, 17, 24, BARK)
a.rect(9, 14, 11, 15, BARK).rect(17, 15, 19, 15, BARK_DARK)
crown(a, [(21.5, 11, 7, 5.6), (7, 11.5, 6.8, 5.4), (14.5, 12.5, 9, 5), (13.5, 6.8, 9.4, 6.6)], OAK_LEAVES, 3)
DRAWINGS['OAK'] = a

a = Drawing(21, 20)
a.rect(9, 11, 11, 19, BARK).rect(9, 11, 9, 19, BARK_LIGHT).rect(8, 19, 12, 19, BARK_DARK)
crown(a, [(15, 8.5, 5.6, 4.8), (5.6, 9, 5.4, 4.6), (10, 6.4, 7.4, 6.2)], LIME_LEAVES, 8)
DRAWINGS['LIME'] = a

a = Drawing(17, 24)
BIRCH = (226, 222, 210)
a.rect(7, 8, 8, 23, BIRCH).rect(8, 8, 8, 23, (180, 176, 166))
for y, x in ((11, 7), (14, 8), (17, 7), (20, 7)):
    a.rect(x, y, x, y, (60, 58, 56))
crown(a, [(11, 10, 4.4, 3.6), (5, 11, 4, 3.4), (8, 5.4, 5.4, 5.2)], LIME_LEAVES[1:], 12)
DRAWINGS['BIRCH'] = a


def pine(w, h, seed):
    a = Drawing(w, h)
    m = w // 2
    rn = random.Random(seed)
    a.rect(m - 1, h - 4, m + 1, h - 1, BARK).rect(m + 1, h - 4, m + 1, h - 1, BARK_DARK)
    t = 4
    th = (h - 3) / t
    # skirts, the lowest first
    for k in range(t - 1, -1, -1):
        y0 = int(k * th * 0.92)
        y1 = int(y0 + th * 1.35)
        wide = 1.5 + (w / 2 - 1.5) * (k + 1) / t
        for y in range(y0, min(h - 3, y1 + 1)):
            r = max(0.6, wide * ((y - y0 + 1) / (y1 - y0 + 1)) ** 0.9)
            x0, x1 = int(m + 0.5 - r), int(m + 0.5 + r)
            if y == y1:
                x0 += 1
            for x in range(x0, x1 + 1):
                u = (x - m) / max(1, r)
                c = 3 if u < -0.35 and y < y1 else 2 if u < 0.12 else 1
                if y >= y1 - 1:
                    c = max(0, c - 1) if (x + k) % 3 else c
                a.rect(x, y, x, y, NEEDLES[c])
    return a


DRAWINGS['PINE'] = pine(17, 26, 1)
DRAWINGS['PINE2'] = pine(13, 19, 2)

a = Drawing(17, 9)
crown(a, [(12.5, 5.4, 4.6, 4), (4.6, 5.6, 4.6, 3.8), (8.6, 4.6, 5.4, 4.6)], OAK_LEAVES[1:], 21)
for x, y in ((4, 4), (8, 3), (12, 5), (9, 6)):
    a.rect(x, y, x, y, (226, 86, 70))
DRAWINGS['BUSH'] = a

a = Drawing(13, 7)
crown(a, [(8.8, 4, 4.2, 3.4), (4, 4.4, 4, 3)], LIME_LEAVES, 25)
DRAWINGS['BUSH2'] = a

a = Drawing(9, 6)
GRASS = [(70, 120, 52), (104, 156, 66), (150, 190, 88)]
for x, y0, dx, c in ((1, 3, -1, 0), (2, 1, 0, 1), (4, 0, 0, 2), (5, 2, 0, 0), (6, 1, 1, 1), (7, 3, 1, 0)):
    for y in range(y0, 6):
        a.rect(x + (dx if y == y0 else 0), y, x + (dx if y == y0 else 0), y, GRASS[c])
DRAWINGS['TUFT'] = a

for n, c, c2 in (('FLO1', (236, 140, 72), (255, 214, 110)), ('FLO2', (240, 238, 230), (250, 206, 90)), ('FLO3', (168, 124, 214), (236, 214, 250))):
    a = Drawing(11, 8)
    for x, y in ((2, 2), (6, 0), (9, 3)):
        a.rect(x, y + 2, x, 7, (78, 130, 58)).rect(x - 1, y + 1, x + 1, y + 1, c).rect(x, y, x, y + 2, c)
        a.rect(x, y + 1, x, y + 1, c2)
    a.rect(4, 5, 4, 7, GRASS[1]).rect(7, 6, 7, 7, GRASS[2]).rect(1, 6, 1, 7, GRASS[0])
    DRAWINGS[n] = a

a = Drawing(9, 8)
a.rect(3, 4, 5, 7, (238, 228, 206)).rect(5, 4, 5, 7, (206, 194, 170)).rect(1, 2, 7, 3, (208, 58, 48))
a.rect(2, 1, 6, 1, (226, 84, 66)).rect(3, 0, 5, 0, (226, 84, 66)).rect(2, 2, 2, 2, (250, 240, 230))
a.rect(5, 1, 5, 1, (250, 240, 230)).rect(6, 3, 6, 3, (250, 240, 230))
DRAWINGS['SHROOM'] = a

a = Drawing(13, 7)
a.rect(2, 1, 9, 1, (170, 172, 168)).rect(1, 2, 11, 3, (146, 148, 146)).rect(0, 4, 12, 6, (120, 122, 124))
a.rect(3, 0, 7, 0, (190, 192, 186)).rect(2, 2, 5, 2, (190, 192, 186)).rect(8, 4, 11, 6, (96, 98, 104))
a.rect(1, 4, 4, 4, (104, 140, 72)).rect(3, 3, 4, 3, (120, 158, 80))
DRAWINGS['ROCK'] = a

a = Drawing(12, 11)
crown(a, [(8.4, 5.2, 3.5, 3.6), (3.6, 5.4, 3.5, 3.4), (6, 3.8, 4, 3.7)], OAK_LEAVES[:4], 31)
a.rect(5, 8, 6, 10, BARK_DARK)
DRAWINGS['FAR1'] = a

DRAWINGS['FAR2'] = pine(9, 13, 5)


# ---- the sea: something to sail past
a = Drawing(46, 30)
SAND = (232, 208, 150)
SAND_DARK = (196, 166, 108)
a.rect(6, 26, 41, 27, SAND).rect(2, 28, 44, 29, SAND_DARK).rect(10, 25, 34, 25, SAND).rect(4, 27, 12, 27, SAND)


def palm(a, x, y0, y1, lean, seed):
    for y in range(y0, y1 + 1):
        u = (y1 - y) / (y1 - y0)
        X = round(x + lean * u * u)
        a.rect(X, y, X + 1, y, BARK_LIGHT if y % 3 else BARK)
    X = round(x + lean)
    for dx, dy in ((-8, 3), (-6, -2), (7, -2), (9, 3), (0, -4), (-3, 5), (5, 5)):
        for i in range(12):
            u = i / 11
            px = X + 0.5 + dx * u
            py = y0 + dy * u + 3.2 * u * u * (1 if dy > -4 else 0.3) - 0.8 * math.sin(u * 3.1)
            a.rect(int(px), int(py), int(px) + 1, int(py), OAK_LEAVES[2 + (i % 4 == 0)] if dx <= 0 else OAK_LEAVES[1 + (i % 3 == 0)])
    a.rect(X, y0 + 1, X + 1, y0 + 2, (120, 78, 44))


palm(a, 15, 7, 25, -3, 1)
palm(a, 28, 11, 25, 5, 2)
DRAWINGS['ISLE'] = a

BEACON = (255, 232, 150)
a = Drawing(22, 38)
for y in range(8, 33):
    r = 3 + (y - 8) * 0.09
    a.rect(int(11 - r), y, int(10 + r), y, (214, 62, 50) if (y - 8) // 5 % 2 == 0 else (244, 240, 230))
    a.rect(int(10 + r) - 1, y, int(10 + r), y, (160, 42, 36) if (y - 8) // 5 % 2 == 0 else (200, 196, 190))
a.rect(7, 7, 14, 7, (70, 74, 86)).rect(8, 3, 13, 6, BEACON).rect(7, 2, 14, 2, (70, 74, 86))
a.rect(9, 1, 12, 1, (70, 74, 86)).rect(10, 0, 11, 0, (70, 74, 86)).rect(3, 33, 18, 34, (122, 124, 130))
a.rect(1, 35, 20, 37, (98, 100, 108)).rect(4, 33, 9, 33, (150, 152, 156)).rect(9, 28, 11, 32, (80, 56, 44))
DRAWINGS['LIGHT'] = a

for f in (0, 1):
    WHALE = (74, 110, 156)
    WHALE_BELLY = (208, 222, 236)
    a = Drawing(30, 19)
    a.rect(5, 11, 22, 18, WHALE).rect(3, 13, 4, 18, WHALE).rect(8, 10, 19, 10, WHALE).rect(22, 13, 25, 18, WHALE)
    a.rect(26, 11, 27, 15, WHALE).rect(28, 8, 29, 12, WHALE).rect(25, 8, 26, 10, WHALE).rect(24, 7, 25, 8, WHALE)
    a.rect(3, 16, 15, 18, WHALE_BELLY).rect(7, 13, 8, 14, BLACK).rect(8, 11, 16, 11, (112, 148, 190))
    X = 12
    SPRAY = (206, 232, 248)
    a.rect(X, 4 - f, X, 9, SPRAY).rect(X - 2, 3 - f, X - 1, 3 - f, SPRAY).rect(X + 1, 3 - f, X + 2, 3 - f, SPRAY)
    a.rect(X - 3, 4 - f, X - 3, 5, SPRAY).rect(X + 3, 4 - f, X + 3, 5, SPRAY)
    DRAWINGS['WHALE%d' % f] = a


# ---- up there: clouds like the one he rides in the official drawing: its two blues, flat all
# over, with steps of one cell, a line underneath, and its own two curls
CLOUD = (197, 210, 230)
CLOUD_LINE = (106, 153, 205)
CURLS = ('011001 100101 100001 011110', '0110000 1001000 1000001 1000010 0111100')


def cloud(w, h, puffs, curls):
    """puffs: x of the middle, height, half the width; curls: which, and where its top left corner is"""
    a = Drawing(w, h)
    for cx, high, half in puffs:
        r = min(half, high) * 0.62     # of its corners
        for y in range(h - high, h - 2):
            d = max(0, r - (y - (h - high)) - 0.5)
            inset = r - math.sqrt(max(0, r * r - d * d))
            a.rect(round(cx - half + inset), y, round(cx + half - inset) - 1, y, CLOUD)
    for up, inset in ((6, 6), (5, 3), (4, 1), (3, 0), (2, 1), (1, 2)):
        a.rect(inset, h - up, w - 1 - inset, h - up, CLOUD if up > 1 else CLOUD_LINE)
    a.rect(1, h - 2, 1, h - 2, CLOUD_LINE).rect(w - 2, h - 2, w - 2, h - 2, CLOUD_LINE).rect(w - 1, h - 3, w - 1, h - 3, CLOUD_LINE)
    for which, x, y in curls:
        for j, row in enumerate(CURLS[which].split()):
            for i, c in enumerate(row):
                if c == '1':
                    a.rect(x + i, y + j, x + i, y + j, CLOUD_LINE)
    return a


DRAWINGS['CLA'] = cloud(42, 16, [(10, 10, 6), (21, 16, 8), (32, 11, 6)], [(1, 17, 3), (0, 29, 8)])

DRAWINGS['CLB'] = cloud(28, 11, [(10, 8, 5), (18, 11, 6)], [(1, 15, 3)])


DRAWINGS['CLD'] = cloud(17, 8, [(9, 8, 5)], [(0, 6, 2)])

# the wind: like the wisps his own cloud leaves behind
DRAWINGS['WIND0'] = Drawing(22, 2).rect(0, 0, 2, 0, CLOUD).rect(5, 0, 15, 0, CLOUD).rect(12, 1, 21, 1, CLOUD_LINE)
DRAWINGS['WIND1'] = Drawing(16, 1).rect(0, 0, 9, 0, CLOUD).rect(12, 0, 13, 0, CLOUD)

a = Drawing(19, 29)
for y in range(20):
    r = 9.4 * math.sqrt(max(0, 1 - ((y - 8.5) / 9.2) ** 2)) if y < 13 else max(2, 8.2 - (y - 12) * 0.95)
    for x in range(int(9.5 - r), int(9.5 + r)):
        u = (x + 0.5 - 9.5) / max(1, r)
        k = int((math.asin(max(-1, min(1, u))) / math.pi + 0.5) * 6)
        c = (217, 119, 87) if k % 2 else (246, 238, 220)
        a.rect(x, y, x, y, tuple((int(v * (1 if u < 0.45 else 0.8)) for v in c)))
a.rect(6, 20, 6, 24, (90, 72, 56)).rect(12, 20, 12, 24, (90, 72, 56)).rect(6, 25, 12, 28, (150, 104, 62))
a.rect(6, 25, 12, 25, (190, 140, 86))
DRAWINGS['BALLOON'] = a

for f in (0, 1):
    a = Drawing(27, 9)
    BIRD = (54, 60, 82)
    for x, y in ((13, 1), (8, 3), (18, 3), (3, 5), (23, 5)):
        a.rect(x, y + 1, x, y + 1, BIRD).rect(x - 2, y + (0 if f else 2), x - 1, y + (0 if f else 1), BIRD)
        a.rect(x + 1, y + (0 if f else 1), x + 2, y + (0 if f else 2), BIRD)
    DRAWINGS['BIRDS%d' % f] = a


# ---- his home world: a cottage, seasons' worth of trees, a pond, a camp, and everybody who lives there
LETTERS.update({'0': '111 101 101 101 111', '7': '111 001 010 010 010', '.': '0 0 0 0 1'})
# These shine by themselves (GLOW)
LAMPLIGHT = (255, 214, 120)
FLAME_HOT = (255, 232, 122)
FLAME = (250, 156, 52)
FLAME_EDGE = (226, 88, 44)
FIREFLY = (214, 255, 120)
PINK = (250, 196, 208)
# 1: always, 2: glass by day, lamplight by night
GLOW = {LAMPLIGHT: 2, FLAME_HOT: 1, FLAME: 1, FLAME_EDGE: 1, FIREFLY: 1, BEACON: 1}
SWAY = {}


def flip(a):
    b = Drawing(a.w, a.h)
    b.cells = [r[::-1] for r in a.cells]
    return b


IVORY_DARK = (206, 200, 188)
PLASTER = (240, 226, 196)
PLASTER_DARK = (214, 196, 162)
SLATE = [(60, 84, 118), (78, 104, 140), (104, 134, 170)]
STRAW = (226, 190, 96)
STRAW_DARK = (190, 150, 66)
a = Drawing(48, 26)
a.rect(33, 0, 37, 9, (146, 148, 146)).rect(33, 0, 33, 9, (170, 172, 168)).rect(32, 0, 38, 0, (120, 122, 124))
a.rect(6, 12, 41, 25, PLASTER).rect(38, 12, 41, 25, PLASTER_DARK)
for x in (6, 18, 28, 41):
    a.rect(x, 12, x, 25, WOOD)
a.rect(6, 13, 41, 13, WOOD).rect(6, 24, 41, 25, (146, 148, 146))
for y in range(2, 13):
    k = (y - 2) / 10
    x0, x1 = round(9 - 7 * k), round(38 + 7 * k)
    for x in range(x0, x1 + 1):
        a.rect(x, y, x, y, SLATE[2] if y == 2 or x == x0 else SLATE[0] if y % 3 == 1 and (x + y // 3 * 3) % 6 or x > x1 - 2 else SLATE[1])
a.rect(21, 15, 26, 25, ORANGE).rect(22, 14, 25, 14, ORANGE).rect(26, 15, 26, 25, (178, 90, 64))
a.rect(25, 20, 25, 20, (255, 226, 110)).rect(20, 25, 27, 25, (170, 172, 168))
for x in (9, 31):
    a.rect(x - 1, 15, x + 7, 21, IVORY).rect(x, 16, x + 6, 20, LAMPLIGHT).rect(x + 3, 16, x + 3, 20, IVORY)
    a.rect(x, 18, x + 6, 18, IVORY).rect(x - 1, 22, x + 7, 22, WOOD_DARK)
    for i in range(9):
        a.rect(x - 1 + i, 21, x - 1 + i, 21, ((226, 86, 70), GRASS[2], PINK)[i % 3])
DRAWINGS['COTTAGE'] = a

a = Drawing(35, 16)
a.rect(6, 9, 7, 15, WOOD).rect(27, 9, 28, 15, WOOD).rect(0, 0, 34, 9, WOOD).rect(1, 1, 33, 8, (204, 166, 112))
a.rect(1, 8, 33, 8, (170, 132, 84)).text(3, 2, '127.0.0.1', (70, 44, 28))
DRAWINGS['SIGN'] = a

a = Drawing(24, 9)
a.rect(0, 3, 23, 3, IVORY_DARK).rect(0, 6, 23, 6, IVORY_DARK)
for x in range(1, 24, 4):
    a.rect(x, 1, x + 1, 8, IVORY).rect(x, 0, x, 0, IVORY).rect(x + 1, 2, x + 1, 8, IVORY_DARK)
DRAWINGS['FENCE'] = a

a = Drawing(8, 12)
a.rect(3, 5, 4, 11, WOOD).rect(0, 1, 6, 5, (206, 70, 56)).rect(1, 0, 5, 0, (206, 70, 56)).rect(0, 5, 6, 5, (156, 38, 34))
a.rect(7, 1, 7, 3, (250, 206, 90))
DRAWINGS['POST'] = a

a = Drawing(8, 18)
a.rect(1, 2, 2, 17, WOOD).rect(1, 1, 6, 1, WOOD).rect(5, 2, 5, 2, BLACK).rect(4, 3, 6, 3, BLACK).rect(3, 4, 7, 7, LAMPLIGHT)
a.rect(3, 4, 3, 7, BLACK).rect(7, 4, 7, 7, BLACK).rect(4, 8, 6, 8, BLACK)
DRAWINGS['LANTERN'] = a


def crowned(w, h, discs, pal, seed, tr):
    a = Drawing(w, h)
    m = w // 2
    a.rect(m - tr, h // 2, m + tr, h - 1, BARK).rect(m - tr, h // 2, m - tr, h - 1, BARK_LIGHT)
    a.rect(m + tr, h // 2, m + tr, h - 1, BARK_DARK)
    return crown(a, discs, pal, seed)


CHERRY_BLOSSOM = [(166, 84, 114), (208, 122, 150), (236, 164, 184), PINK, (255, 232, 236)]
DRAWINGS['CHERRY'] = crowned(29, 24, [(22, 10.5, 6.6, 5), (6.6, 11, 6.4, 4.8), (14.5, 11.6, 8.6, 4.8), (14, 6.4, 9.6, 6.2)], CHERRY_BLOSSOM, 41, 1)

DRAWINGS['CHERRY2'] = crowned(21, 19, [(15.4, 8.6, 5.2, 4.4), (5.4, 8.8, 5.2, 4.4), (10.4, 6.2, 7.4, 6)], CHERRY_BLOSSOM, 44, 1)

DRAWINGS['MAPLE'] = crowned(27, 24, [(20.6, 10.6, 6, 5), (6.2, 11, 6, 4.8), (13.5, 6.8, 9, 6.6)], AUTUMN_LEAVES, 51, 1)

a = Drawing(11, 17)
a.rect(5, 8, 5, 16, (78, 130, 58)).rect(2, 11, 4, 12, GRASS[1]).rect(6, 13, 8, 14, GRASS[1]).disc(5, 5, 4.9, (250, 196, 50))
a.disc(5, 5, 2.4, (104, 66, 38))
for x, y in ((5, 0), (0, 5), (10, 5), (1, 1), (9, 1), (1, 9), (9, 9)):
    a.rect(x, y, x, y, (255, 226, 110) if (x + y) % 2 else None)
DRAWINGS['SUNFLO'] = a

SHIRT = (70, 110, 170)
SHIRT_DARK = (52, 84, 138)
a = Drawing(25, 23)
a.rect(12, 9, 12, 22, WOOD).rect(2, 10, 22, 11, SHIRT).rect(8, 10, 16, 17, SHIRT).rect(15, 12, 16, 17, SHIRT_DARK)
a.rect(10, 10, 10, 17, SHIRT_DARK).rect(13, 10, 13, 17, SHIRT_DARK).rect(8, 14, 16, 14, SHIRT_DARK).rect(0, 9, 1, 12, STRAW)
a.rect(23, 9, 24, 12, STRAW).rect(9, 18, 15, 18, STRAW).rect(9, 4, 15, 9, (226, 200, 150)).rect(10, 6, 10, 6, BLACK)
a.rect(14, 6, 14, 6, BLACK).rect(11, 8, 13, 8, WOOD).rect(6, 3, 18, 3, WOOD_DARK).rect(9, 0, 15, 2, WOOD)
a.rect(9, 2, 15, 2, (206, 70, 56)).rect(19, 6, 22, 9, (96, 150, 206)).rect(23, 7, 23, 7, (250, 176, 60)).rect(21, 7, 21, 7, BLACK)
a.rect(17, 8, 18, 8, (66, 108, 160))
DRAWINGS['CROW'] = a

a = Drawing(15, 11)
a.disc(7, 5.4, 5.4, STRAW).disc(7, 5.4, 3.9, STRAW_DARK).disc(7, 5.4, 2.7, STRAW).disc(7, 5.4, 1.2, STRAW_DARK)
DRAWINGS['HAY'] = a

for f in range(4):
    a = Drawing(35, 35)
    MILL_STONE = (232, 226, 210)
    for y in range(15, 35):
        r = 4 + (y - 15) * 0.16
        a.rect(int(17 - r), y, int(17 + r), y, MILL_STONE).rect(int(17 + r) - 1, y, int(17 + r), y, PLASTER_DARK)
    a.rect(13, 12, 21, 14, (178, 84, 62)).rect(14, 11, 20, 11, (178, 84, 62)).rect(15, 28, 18, 34, WOOD_DARK)
    a.rect(16, 19, 17, 21, LAMPLIGHT)
    for q in range(4):
        th = (f / 4 + q) * math.pi / 2 + 0.2
        ux, uy = math.cos(th), math.sin(th)
        for i in range(2, 33):
            r = i * 0.5
            x, y = 17 + ux * r, 14 + uy * r
            a.rect(int(x + 0.5), int(y + 0.5), int(x + 0.5), int(y + 0.5), WOOD_DARK)
            if r > 5:
                for w in (1, 2, 3):
                    X, Y = int(x - uy * w + 0.5), int(y + ux * w + 0.5)
                    0 <= X < 35 and 0 <= Y < 35 and a.rect(X, Y, X, Y, IVORY if i // 3 % 2 else IVORY_DARK)
    a.rect(16, 13, 18, 15, WOOD_DARK)
    DRAWINGS['MILL%d' % f] = a

a = Drawing(11, 15)
for x, y0, c in ((2, 6, 0), (4, 2, 1), (6, 4, 2), (8, 7, 1), (1, 9, 1), (9, 10, 0)):
    a.rect(x, y0, x, 14, GRASS[c])
for x, y in ((4, 0), (6, 3), (8, 6)):
    a.rect(x, y, x + (x == 4), y + 3, (120, 78, 44))
DRAWINGS['REED'] = a

DUCK = (255, 214, 60)
DUCK_DARK = (226, 170, 40)
a = Drawing(14, 11)
a.disc(9, 3, 3, DUCK).rect(1, 5, 11, 9, DUCK).rect(0, 4, 1, 6, DUCK).rect(2, 10, 10, 10, DUCK_DARK).rect(3, 7, 7, 8, DUCK_DARK)
a.rect(12, 3, 13, 4, (240, 120, 50)).rect(10, 2, 10, 2, BLACK).rect(1, 9, 11, 9, DUCK_DARK)
DRAWINGS['DUCKR'] = a

DRAWINGS['DUCKL'] = flip(a)

a = Drawing(8, 6)
a.rect(4, 0, 6, 2, (250, 226, 130)).rect(0, 2, 5, 4, (250, 226, 130)).rect(1, 5, 4, 5, DUCK_DARK).rect(7, 1, 7, 1, (240, 120, 50))
a.rect(5, 1, 5, 1, BLACK)
DRAWINGS['KIDR'] = a

DRAWINGS['KIDL'] = flip(a)

for f in (0, 1):
    a = Drawing(19, 13)
    WOOL = (244, 240, 230)
    WOOL_DARK = (210, 204, 194)
    SHEEP_FACE = (74, 64, 62)
    a.rect(3, 2, 13, 8, WOOL).rect(2, 3, 14, 7, WOOL).rect(4, 1, 6, 1, WOOL).rect(8, 1, 12, 1, WOOL).rect(3, 8, 13, 9, WOOL_DARK)
    for x, y in ((5, 4), (9, 3), (11, 6), (6, 7), (3, 5)):
        a.rect(x, y, x + 1, y, WOOL_DARK)
    for x in (4, 6, 10, 12):
        a.rect(x, 10, x, 12, SHEEP_FACE)
    if f == 0:
        a.rect(14, 2, 17, 5, SHEEP_FACE).rect(13, 1, 15, 2, WOOL).rect(16, 3, 16, 3, IVORY).rect(13, 3, 13, 3, SHEEP_FACE)
    else:
        a.rect(14, 6, 17, 10, SHEEP_FACE).rect(13, 5, 15, 6, WOOL).rect(16, 8, 16, 8, IVORY).rect(17, 11, 18, 11, GRASS[2])
    DRAWINGS['SHEEP%dR' % f] = a
    DRAWINGS['SHEEP%dL' % f] = flip(a)

RABBIT = (170, 132, 100)
RABBIT_LIGHT = (206, 176, 146)
a = Drawing(11, 10)
a.rect(6, 0, 6, 3, RABBIT).rect(8, 0, 8, 3, RABBIT_LIGHT).rect(6, 3, 9, 6, RABBIT).rect(8, 4, 8, 4, BLACK)
a.rect(10, 5, 10, 5, PINK).rect(2, 5, 7, 9, RABBIT).rect(1, 6, 1, 8, RABBIT).rect(0, 6, 0, 7, IVORY)
a.rect(4, 8, 8, 9, RABBIT_LIGHT)
DRAWINGS['BUNNY0'] = a

a = Drawing(14, 8)
a.rect(6, 0, 8, 0, RABBIT).rect(7, 1, 9, 1, RABBIT_LIGHT).rect(9, 1, 12, 4, RABBIT).rect(11, 2, 11, 2, BLACK)
a.rect(13, 3, 13, 3, PINK).rect(2, 2, 9, 5, RABBIT).rect(1, 3, 1, 4, IVORY).rect(0, 5, 2, 6, RABBIT)
a.rect(9, 5, 12, 5, RABBIT_LIGHT).rect(3, 5, 8, 5, RABBIT_LIGHT)
DRAWINGS['BUNNY1'] = a

for n, c, c2 in (('BFLYA', (96, 150, 226), (190, 220, 250)), ('BFLYB', (250, 190, 70), (255, 232, 160))):
    a = Drawing(8, 7)
    a.rect(0, 0, 2, 2, c).rect(5, 0, 7, 2, c).rect(1, 3, 2, 4, c2).rect(5, 3, 6, 4, c2).rect(1, 1, 1, 1, c2).rect(6, 1, 6, 1, c2)
    a.rect(3, 1, 4, 5, BLACK)
    DRAWINGS[n + '0'] = a
    a = Drawing(8, 7)
    a.rect(2, 0, 2, 3, c).rect(5, 0, 5, 3, c).rect(3, 1, 4, 5, BLACK)
    DRAWINGS[n + '1'] = a

ROBIN = {'b': (150, 116, 84), 'd': (112, 86, 66), 'c': (190, 158, 122), 'r': (236, 66, 36), 'w': (240, 230, 210), 'K': BLACK, 'o': (250, 190, 80), 'l': WOOD_DARK}


def robin(*rows):
    """redder than Clawd, and light under its breast, or nobody would find it on his head: brown, dark and light, red, white, black, its beak and its legs"""
    a = Drawing(len(rows[0]), len(rows))
    for y, row in enumerate(rows):
        for x, c in enumerate(row):
            if c != '.':
                a.rect(x, y, x, y, ROBIN[c])
    return a


DRAWINGS['ROBIN'] = robin('....bbb.', '...bbKro', 'd..bbrr.', '.dbbrrrr', '..bbrrrr', '...bwww.', '....l.l.')
DRAWINGS['RFLY0'] = robin('..........', '.......bb.', 'd..bbbbbKo', '.dbbccrrr.', '...cccrr..', '..ccc.....', '..cc......')
DRAWINGS['RFLY1'] = robin('..cc......', '..ccc.....', '...ccc.bb.', 'd..bbbbbKo', '.dbbbrrrr.', '...wwrrr..', '..........')

for f in (0, 1):
    a = Drawing(16, 10)
    SNAIL = (226, 200, 150)
    SHELL = (206, 122, 84)
    SHELL_DARK = (150, 84, 58)
    a.rect(1, 8, 14, 9, SNAIL).rect(12, 5, 14, 8, SNAIL).rect(12 + f, 2, 12 + f, 4, SNAIL).rect(14 + f, 2, 14 + f, 4, SNAIL)
    a.rect(12 + f, 2, 12 + f, 2, BLACK).rect(14 + f, 2, 14 + f, 2, BLACK).disc(6.4, 4.6, 4.4, SHELL)
    a.disc(6.4, 4.6, 2.7, SHELL_DARK).disc(6.4, 4.6, 1.3, SHELL)
    DRAWINGS['SNAIL%d' % f] = a

CANVAS = [(70, 110, 88), (96, 140, 110), (130, 172, 136)]
a = Drawing(33, 17)
for y in range(17):
    r = 1 + y * 0.94
    x0, x1 = int(16.5 - r), int(16.5 + r)
    a.rect(x0, y, x1, y, CANVAS[1]).rect(x0, y, x0 + 1, y, CANVAS[2]).rect(x1 - 1, y, x1, y, CANVAS[0])
    if y > 4:
        q = (y - 4) * 0.42
        a.rect(int(16.5 - q), y, int(16.5 + q), y, (38, 44, 46))
a.rect(16, 0, 16, 3, WOOD)
DRAWINGS['TENT'] = a

for f in range(3):
    a = Drawing(13, 13)
    a.rect(1, 11, 11, 12, WOOD_DARK).rect(2, 10, 4, 10, WOOD).rect(8, 10, 10, 10, WOOD).rect(0, 12, 2, 12, (104, 72, 48))
    a.rect(10, 11, 12, 11, (136, 98, 66))
    H = [(7, 5), (5, 3), (6, 6)][f]
    for y in range(12 - H[0] - 3, 11):
        r = (1 - ((12 - 3 - y) / (H[0] + 2.0)) ** 1.4) * 4.2 if y < 10 else 3.4
        if r > 0.4:
            a.rect(int(6.2 - r + (f - 1) * 0.4), y, int(6.6 + r + (f - 1) * 0.4), y, FLAME_EDGE)
        if r > 1.6 and y > 4:
            a.rect(int(6.6 - r * 0.62), y, int(6.4 + r * 0.62), y, FLAME)
        if r > 2.6 and y > 6:
            a.rect(int(6.8 - r * 0.36), y, int(6.2 + r * 0.36), y, FLAME_HOT)
    DRAWINGS['FIRE%d' % f] = a

a = Drawing(25, 8)
a.rect(1, 2, 23, 7, BARK).rect(1, 2, 23, 2, BARK_LIGHT).rect(0, 3, 3, 6, (196, 160, 116)).rect(1, 4, 2, 5, WOOD)
a.rect(6, 5, 20, 5, BARK_DARK).rect(12, 1, 14, 1, GRASS[2]).rect(8, 2, 11, 2, GRASS[1]).rect(18, 0, 20, 0, (226, 84, 66))
a.rect(17, 1, 21, 1, (208, 58, 48)).rect(19, 1, 19, 1, IVORY)
DRAWINGS['LOG'] = a

a = Drawing(76, 8)
a.rect(0, 2, 75, 3, WOOD).rect(0, 2, 75, 2, BARK_LIGHT)
for x in range(2, 76, 12):
    a.rect(x, 0, x + 1, 7, WOOD).rect(x, 0, x + 1, 0, (204, 166, 112))
DRAWINGS['RAIL'] = a

for i, (w, c) in enumerate(((3, (188, 188, 196)), (4, (150, 150, 160)), (5, (110, 110, 122)))):
    a = Drawing(w, w)
    a.rect(0, 0, w - 1, w - 1, c)
    DRAWINGS['PUFF%d' % i] = a

for n, c in (('PETAL', PINK), ('LEAF', (236, 164, 80)), ('SPARK', FLAME), ('FIREFLY', FIREFLY), ('DROP', (150, 206, 236)), ('CHIP', (226, 236, 246))):
    a = Drawing(1, 1)
    a.rect(0, 0, 0, 0, c)
    DRAWINGS[n] = a

# one large flake: in winter he has that to jump at instead of a butterfly
for f, cells in enumerate((((1, 0), (0, 1), (1, 1), (2, 1), (1, 2)), ((0, 0), (2, 0), (1, 1), (0, 2), (2, 2)))):
    a = Drawing(3, 3)
    for x, y in cells:
        a.rect(x, y, x, y, (240, 244, 255))
    DRAWINGS['FLAKE%d' % f] = a

# ---- The scenes at home (world_scenes.c). The same animals once more, by rule
# from the drawings above: the other way round, upside down, and on foot


def upside_down(a):
    b = Drawing(a.w, a.h)
    b.cells = a.cells[::-1]
    return b


def waddling(a, feet, f):
    """on two orange feet, in turn, the body one cell to and fro"""
    b = Drawing(a.w + 1, a.h + 1)
    for y, row in enumerate(a.cells):
        for x, c in enumerate(row):
            b.cells[y][x + f] = c
    x0, x1 = feet[f]
    return b.rect(x0, a.h, x1, a.h, (240, 120, 50))


DRAWINGS['BUGL0'] = flip(DRAWINGS['BUG0'])
DRAWINGS['BUGL1'] = flip(DRAWINGS['BUG1'])
DRAWINGS['BUGUP'] = upside_down(DRAWINGS['BUG0'])
for n, feet in (('DUCK', ((4, 6), (8, 10))), ('KID', ((1, 2), (4, 5)))):
    for f in (0, 1):
        DRAWINGS['%sWR%d' % (n, f)] = waddling(DRAWINGS[n + 'R'], feet, f)
    for f in (0, 1):
        DRAWINGS['%sWL%d' % (n, f)] = flip(DRAWINGS['%sWR%d' % (n, f)])
DRAWINGS['BUNNY0L'] = flip(DRAWINGS['BUNNY0'])
DRAWINGS['BUNNY1L'] = flip(DRAWINGS['BUNNY1'])
# a dandelion seed: a crown of down on a stalk
a = Drawing(9, 9)
for x, y in ((0, 2), (1, 1), (2, 0), (4, 0), (6, 0), (7, 1), (8, 2), (3, 1), (5, 1), (2, 2), (6, 2), (1, 3), (7, 3)):
    a.rect(x, y, x, y, WOOL)
a.rect(3, 2, 5, 2, IVORY_DARK).rect(4, 3, 4, 8, IVORY_DARK)
DRAWINGS['SEED'] = a
# the last one sees of a bug
a = Drawing(9, 9)
a.rect(4, 0, 4, 8, (255, 250, 214)).rect(0, 4, 8, 4, (255, 250, 214)).rect(3, 3, 5, 5, (255, 250, 214))        # it glows
DRAWINGS['STAR'] = a

for n in ('OAK', 'LIME', 'BIRCH', 'PINE', 'PINE2', 'CHERRY', 'CHERRY2', 'MAPLE'):
    SWAY[n] = 1.0
for n in ('BUSH', 'BUSH2'):
    SWAY[n] = 0.5
for n in ('TUFT', 'FLO1', 'FLO2', 'FLO3', 'SUNFLO', 'REED'):
    SWAY[n] = 1.3
for c in (NEON, (255, 226, 110), (255, 250, 214)):
    GLOW.setdefault(c, 1)

# ---- Winter (world_winter.c). What is left of the garden when snow lies, and
# what he does about it. There is hardly a colour left that the board can count
# (256), so everything here is made of those above.
TWIG = (104, 72, 48)
TWIG_DARK = BARK_DARK
RED_BERRY = (226, 86, 70)
SNOW_LIT = (240, 244, 255)
SNOW = (226, 236, 246)
SNOW_SHADE = CLOUD
HAT_BAND = (206, 70, 56)


SNOWY = (150, 132, 120)                # the upper side of a bough: snow lies there (SNOW_WHERE_LIT in world_weather.c)


def bare(leafy, trunk, boughs, wood=TWIG):
    """The same tree without its leaves. All of it is inside the crown, one cell below its top, so while the
    leaves are on nobody sees that it is there. trunk: from x to x, and its top row; boughs: each from point to
    point. A row of them has to be quiet, so there are few, with air between them, and a bough that isn't steep is
    two cells high: snow and, under it, wood"""
    a = Drawing(leafy.w, leafy.h)

    def put(x, y, c):
        if 0 <= x < a.w and 1 <= y < a.h and leafy.cells[y][x] is not None and leafy.cells[y - 1][x] is not None and (c != SNOWY or a.cells[y][x] is None):
            a.cells[y][x] = c

    for points in boughs:
        for (xa, ya), (xb, yb) in zip(points, points[1:]):
            n = max(abs(xb - xa), abs(yb - ya))
            for i in range(n + 1):
                x, y = round(xa + (xb - xa) * i / n), round(ya + (yb - ya) * i / n)
                put(x, y, wood)
                a.cells[y][x] = wood if a.cells[y][x] == SNOWY else a.cells[y][x]
    for points in boughs:
        for (xa, ya), (xb, yb) in zip(points, points[1:]):
            n = max(abs(xb - xa), abs(yb - ya))
            for i in range(n + 1):
                x, y = round(xa + (xb - xa) * i / n), round(ya + (yb - ya) * i / n)
                if abs(xb - xa) > abs(yb - ya):
                    put(x, y - 1, SNOWY)
    x0, x1, top = trunk
    for y in range(top, a.h):
        for x in range(a.w):
            old = leafy.cells[y][x]
            if old in BARKS or (x0 <= x <= x1 and old is not None):
                a.cells[y][x] = old if old in BARKS else BARK_LIGHT if x == x0 and wood == TWIG else BARK_DARK if x == x1 and wood == TWIG else wood if wood == TWIG else BIRCH if x == x0 else (180, 176, 166)
    return a


BARKS = (BARK, BARK_LIGHT, BARK_DARK, BIRCH, (180, 176, 166), (60, 58, 56))
# two lower boughs that carry the snow, and two steep limbs over them that don't
DRAWINGS['OAKW'] = bare(DRAWINGS['OAK'], (12, 16, 12), (((13, 12), (10, 7), (8, 4)), ((15, 12), (18, 7), (20, 4)), ((12, 13), (8, 11), (2, 9)), ((16, 12), (20, 10), (26, 8))))
DRAWINGS['LIMEW'] = bare(DRAWINGS['LIME'], (9, 11, 10), (((9, 10), (8, 5), (6, 3)), ((11, 10), (12, 6), (14, 3)), ((9, 12), (5, 9), (1, 7)), ((11, 11), (15, 8), (19, 6))))
DRAWINGS['BIRCHW'] = bare(DRAWINGS['BIRCH'], (7, 8, 2), (((7, 12), (4, 10), (2, 10)), ((8, 10), (11, 8), (14, 8)), ((7, 6), (4, 4))), TWIG_DARK)
DRAWINGS['CHERRYW'] = bare(DRAWINGS['CHERRY'], (13, 15, 11), (((13, 11), (10, 6), (9, 3)), ((15, 11), (18, 6), (20, 4)), ((13, 13), (8, 10), (2, 8)), ((15, 12), (20, 9), (26, 7))))
DRAWINGS['CHERRY2W'] = bare(DRAWINGS['CHERRY2'], (9, 11, 9), (((9, 9), (7, 3)), ((11, 9), (14, 3)), ((9, 11), (5, 8), (1, 7)), ((11, 10), (15, 7), (19, 6))))
DRAWINGS['MAPLEW'] = bare(DRAWINGS['MAPLE'], (12, 14, 11), (((12, 11), (11, 6), (9, 3)), ((14, 11), (15, 7), (18, 3)), ((12, 14), (7, 11), (2, 9)), ((14, 12), (19, 9), (25, 7))))

# dry grass
STALK, STALK_LIGHT = SAND_DARK, SAND
a = Drawing(9, 6)
a.rect(2, 3, 2, 5, STALK).rect(1, 2, 1, 2, STALK).rect(4, 1, 4, 5, STALK_LIGHT).rect(5, 0, 5, 1, STALK_LIGHT).rect(6, 3, 6, 5, STALK).rect(7, 2, 7, 3, STALK)
DRAWINGS['DRY'] = a

# a wild rose, without its leaves but with its hips
a = Drawing(13, 10)
for x, y in ((6, 9), (6, 8), (5, 7), (5, 6), (4, 5), (3, 4), (2, 3), (1, 3), (7, 7), (8, 6), (9, 5), (10, 4), (11, 4), (6, 6), (6, 5), (7, 4), (7, 3), (7, 2)):
    a.rect(x, y, x, y, TWIG)
for x, y in ((0, 3), (6, 0), (11, 3), (7, 6)):
    a.rect(x, y, x + 1, y + 1, RED_BERRY)
DRAWINGS['HIPS'] = a

# a sunflower that has seen the autumn: the same one, or nobody knows it from a distance. Dry, and hardly a petal left
a = Drawing(11, 17)
OCHRE = (206, 158, 58)
a.rect(5, 9, 5, 16, STALK).rect(3, 11, 4, 11, TWIG).rect(2, 12, 3, 13, TWIG).rect(6, 12, 7, 12, TWIG).rect(7, 13, 8, 14, TWIG)
a.disc(5, 5, 3.6, OCHRE).disc(5, 5, 2.6, TWIG_DARK).rect(4, 4, 4, 4, TWIG).rect(6, 5, 6, 5, TWIG).rect(5, 6, 5, 6, TWIG)
for x, y in ((5, 1), (1, 4), (9, 5), (2, 8), (8, 8), (8, 2), (5, 9)):
    a.rect(x, y, x, y, OCHRE)
DRAWINGS['SUNFLOW'] = a

a = Drawing(11, 15)
for x, y0, c in ((2, 7, STALK), (4, 2, STALK_LIGHT), (6, 5, STALK), (8, 8, STALK_LIGHT), (9, 11, STALK)):
    a.rect(x, y0, x, 14, c)
for x, y in ((4, 0), (6, 3), (8, 6)):
    a.rect(x, y, x + (x == 4), y + 3, (120, 78, 44))
DRAWINGS['REEDW'] = a

# the first snowdrops, where the snail went to sleep: three bells that hang in a tuft as grey as the firs.
# Around a bell is a leaf and under it a shadow, or it would be white on white
a = Drawing(10, 8)
for y, row in enumerate(('.....nn...', '.nn.n..n..', 'n..ngnWWn.', 'nWWg.gccgn', 'gccgngss.n', 'gssgngnnWW', '.g.gngngcc', '..ggngngss')):
    for x, c in enumerate(row):
        if c != '.':
            a.rect(x, y, x, y, {'g': NEEDLES[2], 'n': NEEDLES[3], 'W': SNOW_LIT, 'c': SNOW_SHADE, 's': NEEDLES[1]}[c])
DRAWINGS['SNOWDROP'] = a


def snowman(looks):
    """looks: -1 to the left, 0 at you, 1 to the right. The light comes from the left whichever way that is"""
    a = Drawing(23, 21)
    for cx, cy, rx, ry in ((11, 15.2, 7.4, 5.9), (11, 7.9, 5.4, 4.4), (11, 3.2, 4.2, 3.6)):
        for y in range(a.h):
            for x in range(a.w):
                u, v = (x + 0.5 - cx - 0.5) / rx, (y + 0.5 - cy) / ry
                if abs(u) ** 2.6 + abs(v) ** 2.6 <= 1:
                    a.rect(x, y, x, y, SNOW_SHADE if u > 0.55 or v > 0.72 else SNOW if u > -0.1 or v > 0.4 else SNOW_LIT)
    a.rect(7, 6, 15, 6, HAT_BAND).rect(7, 7, 15, 7, RED_DARK).rect(8 if looks <= 0 else 12, 8, 9 if looks <= 0 else 13, 11, HAT_BAND)       # a scarf
    a.rect(2, 7, 5, 7, TWIG).rect(1, 5, 1, 7, TWIG).rect(0, 6, 0, 6, TWIG).rect(17, 8, 19, 8, TWIG).rect(20, 6, 20, 8, TWIG).rect(21, 7, 21, 7, TWIG)
    m = 11 + 2 * looks
    a.rect(m - 2, 2, m - 2, 3, BLACK).rect(m + 2, 2, m + 2, 3, BLACK)
    if looks:
        a.rect(min(m + 3 * looks, m + 6 * looks), 4, max(m + 3 * looks, m + 6 * looks), 4, (240, 120, 50)).rect(m + 3 * looks, 5, m + 3 * looks, 5, (240, 120, 50))
        a.rect(m + 2, 2, m + 2, 3, BLACK).rect(m - 2, 2, m - 2, 3, BLACK)
    else:
        a.rect(10, 4, 12, 4, (240, 120, 50)).rect(11, 5, 11, 5, (240, 120, 50))
    for y in (13, 16):
        a.rect(m, y, m, y, BLACK)
    return a


for n, looks in (('SNOWMANL', -1), ('SNOWMAN', 0), ('SNOWMANR', 1)):
    DRAWINGS[n] = snowman(looks)
# his hat: the scarecrow's, who goes without it as long as the snowman needs it, and the bird has taken its place
a = Drawing(13, 4)
a.rect(0, 3, 12, 3, WOOD_DARK).rect(3, 0, 9, 2, WOOD_DARK).rect(3, 2, 9, 2, HAT_BAND)
DRAWINGS['HAT'] = a
a = Drawing(25, 23)
for y in range(4, 23):
    for x in range(25):
        a.cells[y][x] = DRAWINGS['CROW'].cells[y][x]
a.rect(19, 6, 22, 9, None).rect(23, 7, 23, 7, None).rect(17, 8, 18, 8, None).rect(9, 3, 9, 3, STRAW).rect(11, 3, 12, 3, STRAW).rect(15, 3, 15, 3, STRAW)
a.rect(11, 0, 14, 3, (96, 150, 206)).rect(15, 1, 15, 1, (250, 176, 60)).rect(13, 1, 13, 1, BLACK).rect(9, 2, 10, 2, (66, 108, 160))
DRAWINGS['CROWW'] = a

# Advent: a tree in his garden, and a wreath for his door
a = Drawing(21, 32)
tree = pine(21, 29, 7)
for y in range(29):
    a.cells[y + 3] = tree.cells[y]
a.rect(10, 0, 10, 4, (255, 226, 110)).rect(8, 2, 12, 2, (255, 226, 110)).rect(9, 1, 11, 3, (255, 226, 110))
DRAWINGS['FIR'] = a
a = Drawing(8, 8)
a.disc(3.5, 3.5, 3.9, NEEDLES[2]).disc(3.5, 3.5, 1.6, None)
for x, y in ((1, 1), (6, 2), (0, 4), (2, 6)):
    a.rect(x, y, x, y, NEEDLES[3])
for x, y in ((2, 0), (6, 4), (1, 3)):
    a.rect(x, y, x, y, RED_BERRY)
a.rect(3, 6, 5, 6, HAT_BAND).rect(3, 7, 3, 7, HAT_BAND).rect(5, 7, 5, 7, HAT_BAND)
DRAWINGS['WREATH'] = a

for n in ('OAKW', 'LIMEW', 'BIRCHW', 'CHERRYW', 'CHERRY2W', 'MAPLEW', 'FIR'):
    SWAY[n] = 1.0                      # as with its leaves, or the two would come apart
for n in ('DRY', 'HIPS', 'SUNFLOW', 'REEDW', 'SNOWDROP'):
    SWAY[n] = 0.8


# ---- A corner of the park, in the orchard: the monument to Opus 4.5, and a bench
# A standing stone with the history of writing on it, from the first pictures to code: cut into it, and the longer
# ago, the more of it the rain has taken. The last line is new, its cuts are still deep, and gilded.
ROCK, ROCK_LIGHT, ROCK_WORN, ROCK_DARK = (122, 112, 100), (172, 160, 142), (134, 124, 109), (92, 84, 77)
CUT = ((99, 89, 80), (79, 70, 64), (58, 50, 48))
MOSS, MOSS_LIGHT = (82, 104, 46), (116, 134, 66)
# Taller than the other letters: somebody in a chair should be able to read them
CARVED = {'O': '0110 1001 1001 1001 1001 1001 0110', 'P': '110 101 101 110 100 100 100', 'U': '101 101 101 101 101 101 111', 'S': '011 100 100 010 001 001 110',
          '4': '101 101 101 111 001 001 001', '.': '0 0 0 0 0 0 1', '5': '111 100 100 110 001 001 110'}
STONE_FROM = (24, 21, 18, 15, 14, 13, 13, 13, 12, 12, 6, 3, 3, 2, 2, 2, 2, 1, 1, 2, 2, 1, 1, 1, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0)
STONE_TO = (28, 29, 30, 30, 31, 31, 31, 32, 32, 31, 31, 32, 32, 31, 32, 33, 33, 33, 32, 33, 33, 34, 34, 34, 33, 34, 34, 35, 35, 34, 34, 35, 35, 35)
WRITTEN = (                            # where, what, and how deep it still is
    (15, 5, '0011100 0100010 1001001 0100010 0011100', 1), (22, 2, '00100 01010 10001 01000 00100', 0), (25, 7, '01000 11001 00111 00110 00010', 0),       # an eye, the sun, a bird
    (5, 12, '00100 01010 01010 11111 10001', 1), (12, 11, '01110 10001 10001 01010 11011', 1), (19, 12, '10101 01110 00100 01110 10101', 1), (26, 11, '00100 11111 01010 00100 11011', 1),       # Greek, Cyrillic, Chinese: 文, writing
    (5, 18, '001 010 100 010 001', 2), (9, 17, '00001 00010 00100 01000 10000', 2), (16, 18, '100 010 001 010 100', 2), (23, 17, '011 010 110 010 011', 2), (28, 18, '110 010 011 010 110', 2),       # and </> {}
)
a = Drawing(36, 34)
for y, (x0, x1) in enumerate(zip(STONE_FROM, STONE_TO)):
    a.rect(x0, y, x1, y, ROCK)
for x, y, w in ((19, 7, 4), (17, 11, 7), (15, 4, 5), (4, 16, 6), (13, 16, 8), (24, 16, 6), (6, 22, 11), (20, 22, 9), (3, 31, 9), (18, 31, 11)):
    a.rect(x, y, x + w - 1, y, ROCK_WORN)
for y, (x0, x1) in enumerate(zip(STONE_FROM, STONE_TO)):       # it is rounded: light on the left, dark on the right
    a.rect(x0, y, x0 + (y % 5 != 2), y, ROCK_LIGHT).rect(x1 - 1 - (y % 7 in (2, 3, 4)), y, x1, y, ROCK_DARK)
for x, y, sign, deep in WRITTEN:
    rows = sign.split()
    is_cut = lambda i, j: 0 <= j < len(rows) and 0 <= i < len(rows[0]) and rows[j][i] == '1'
    for j in range(len(rows) + 1):
        for i in range(len(rows[0])):
            if is_cut(i, j):
                a.rect(x + i, y + j, x + i, y + j, CUT[deep])
            elif is_cut(i, j - 1) and not is_cut(i, j + 1) and not is_cut(i - 1, j) and not is_cut(i + 1, j):      # the lower side of a cut is in the light
                a.rect(x + i, y + j, x + i, y + j, (ROCK_WORN, (150, 139, 122), (150, 139, 122))[deep])
gold = Drawing(36, 34).text(4, 24, 'OPUS', ROCK, CARVED).text(22, 24, '4.5', ROCK, CARVED)
for y in range(23, 31):                # the edge of a cut is dark towards the light, and its floor brighter further down
    for x in range(35):
        if gold.cells[y][x]:
            a.rect(x, y, x, y, (226, 172, 84) if y < 26 else (244, 198, 104) if y < 29 else (255, 226, 150))
        elif gold.cells[y + 1][x] or gold.cells[y][x + 1]:
            a.rect(x, y, x, y, CUT[1])
for x, y in ((12, 8), (12, 9), (9, 10), (10, 10), (11, 10), (6, 10), (3, 13), (3, 14), (31, 12), (32, 20), (32, 21), (25, 0), (26, 0)):
    a.rect(x, y, x, y, MOSS_LIGHT)
for x, high in enumerate((5, 6, 4, 3, 2, 2, 1, 2, 1, 1, 0, 1, 1, 2, 1, 0, 0, 1, 1, 0, 1, 2, 1, 1, 0, 1, 1, 1, 2, 1, 2, 2, 3, 3, 4, 3)):       # moss
    if high:
        a.rect(x, 34 - high, x, 33, MOSS).rect(x, 34 - high, x, 34 - high, MOSS_LIGHT)
DRAWINGS['STONE'] = a

# the bench, as wide as he is with his laptop beside him, and dark, or nobody would see that. On it, since there is
# rubber, the duck to whom one used to explain it all
SEAT_H = 6
a = Drawing(40, 14)
a.rect(1, 0, 38, 2, WOOD_DARK).rect(1, 4, 38, 6, WOOD_DARK).rect(1, 0, 38, 0, WOOD).rect(1, 4, 38, 4, WOOD).rect(1, 7, 38, 7, IRON)
a.rect(0, 14 - SEAT_H, 39, 14 - SEAT_H, (150, 104, 62)).rect(0, 15 - SEAT_H, 39, 15 - SEAT_H, WOOD_DARK)
for x in (3, 19, 35):
    a.rect(x, 3, x + 1, 3, IRON)
for x in (3, 35):
    a.rect(x, 16 - SEAT_H, x + 1, 13, IRON)
duck = Drawing(7, 6)
for y, row in enumerate(('...yy..', '...yby.', '...yyoo', 'y.yyy..', 'yyyyyy.', '.ydddy.')):
    for x, c in enumerate(row):
        if c != '.':
            duck.rect(x, y, x, y, {'y': (250, 206, 70), 'd': (196, 150, 40), 'b': BLACK, 'o': (240, 120, 50)}[c])
DRAWINGS['BENCH'] = a
for n in ('ROBIN', 'RFLY0', 'RFLY1'):
    DRAWINGS[n + 'L'] = flip(DRAWINGS[n])
# ---- What passes between him and us, one thing at a time and all of it lower than his face (home_near)
CHALK = (196, 160, 116)                # the inside of a log
a = Drawing(18, 9)                     # his watering can
a.rect(5, 3, 11, 8, (120, 146, 170)).rect(10, 3, 11, 8, CAR_GLASS).rect(5, 5, 11, 5, CAR_GLASS).rect(4, 2, 12, 2, (120, 146, 170))
a.rect(6, 0, 10, 0, CAR_GLASS).rect(5, 1, 5, 1, CAR_GLASS).rect(11, 1, 11, 1, CAR_GLASS).rect(2, 3, 4, 3, CAR_GLASS).rect(1, 4, 1, 6, CAR_GLASS).rect(2, 7, 4, 7, CAR_GLASS)
for i in range(4):
    a.rect(12 + i, 6 - i, 13 + i, 6 - i, (120, 146, 170))
a.rect(15, 1, 16, 3, (120, 146, 170)).rect(17, 0, 17, 3, (150, 150, 156))
DRAWINGS['CAN'] = a

a = Drawing(21, 5)                     # the mole's, and who lives there
a.rect(7, 0, 13, 0, WOOD).rect(4, 1, 16, 1, WOOD).rect(2, 2, 18, 3, WOOD_DARK).rect(0, 4, 20, 4, WOOD_DARK)
for x, y in ((5, 2), (9, 1), (13, 3), (16, 2), (3, 3), (11, 4), (18, 4)):
    a.rect(x, y, x + 1, y, BARK_DARK)
DRAWINGS['HILL'] = a
a = Drawing(9, 6)
a.rect(2, 0, 6, 0, SHEEP_FACE).rect(1, 1, 7, 5, SHEEP_FACE).rect(5, 1, 5, 1, IVORY).rect(8, 2, 8, 2, (232, 150, 150)).rect(6, 3, 7, 3, BARK_LIGHT)
a.rect(0, 5, 1, 5, (232, 150, 150)).rect(7, 5, 8, 5, (232, 150, 150))
DRAWINGS['MOLE'] = a

a = Drawing(23, 7)                     # stones, long there
a.rect(4, 0, 10, 0, (190, 192, 186)).rect(2, 1, 12, 1, (170, 172, 168)).rect(1, 2, 13, 3, (146, 148, 146)).rect(0, 4, 14, 6, (120, 122, 124))
a.rect(10, 3, 13, 6, (96, 98, 104)).rect(3, 1, 7, 1, (120, 158, 80)).rect(2, 2, 5, 2, (104, 140, 72)).rect(3, 3, 4, 3, (104, 140, 72))
a.rect(16, 3, 20, 3, (170, 172, 168)).rect(15, 4, 21, 6, (120, 122, 124)).rect(20, 5, 22, 6, (96, 98, 104)).rect(16, 4, 18, 4, (146, 148, 146))
DRAWINGS['STONES'] = a

a = Drawing(17, 8)                     # a frog on its stone
a.rect(3, 5, 13, 5, (170, 172, 168)).rect(1, 6, 15, 6, (146, 148, 146)).rect(0, 7, 16, 7, (120, 122, 124))
a.rect(5, 2, 11, 4, GRASS[1]).rect(4, 3, 4, 4, GRASS[0]).rect(5, 4, 7, 4, GRASS[0]).rect(9, 0, 11, 1, GRASS[1]).rect(10, 0, 10, 0, BLACK).rect(8, 1, 12, 2, GRASS[1])
a.rect(9, 3, 12, 3, GRASS[2]).rect(10, 4, 10, 4, GRASS[2]).rect(12, 4, 13, 4, GRASS[1]).rect(5, 2, 7, 2, GRASS[2])
DRAWINGS['FROG'] = a

a = Drawing(20, 10)                    # where the wood for the fire is chopped
a.rect(3, 4, 13, 4, CHALK).rect(3, 5, 13, 9, BARK).rect(3, 5, 3, 9, BARK_LIGHT).rect(11, 5, 13, 9, BARK_DARK).rect(7, 6, 7, 8, BARK_DARK)
a.rect(4, 2, 4, 4, (236, 240, 244)).rect(5, 1, 6, 4, (150, 152, 158)).rect(7, 1, 8, 3, (116, 122, 134))
for i in range(10):                    # the handle
    a.rect(9 + i, 2 - (i > 2) - (i > 6), 10 + i, 2 - (i > 2) - (i > 6), CHALK)
a.rect(0, 9, 1, 9, CHALK).rect(15, 9, 17, 9, CHALK).rect(17, 8, 19, 8, CHALK)
DRAWINGS['BLOCK'] = a

a = Drawing(23, 9)                     # melons, and somebody has started on one
MELON, MELON_DARK, MELON_LIGHT = GRASS[1], (38, 96, 74), GRASS[2]
a.rect(3, 1, 10, 1, MELON_LIGHT).rect(1, 2, 12, 7, MELON).rect(2, 8, 11, 8, MELON_DARK).rect(0, 3, 0, 6, MELON).rect(13, 3, 13, 6, MELON_DARK)
for x in (3, 7, 11):
    a.rect(x, 2, x, 7, MELON_DARK)
a.rect(6, 0, 7, 0, WOOD).rect(4, 2, 5, 3, MELON_LIGHT)
for i in range(4):                     # a slice, standing up
    a.rect(15 + i, 5 + i, 22 - i, 5 + i, MELON_DARK if i == 3 else RED).rect(15 + i, 5 + i, 15 + i, 5 + i, MELON_DARK).rect(22 - i, 5 + i, 22 - i, 5 + i, MELON_DARK)
a.rect(17, 6, 17, 6, BLACK).rect(20, 5, 20, 5, BLACK).rect(19, 7, 19, 7, BLACK)
DRAWINGS['MELON'] = a

a = Drawing(23, 8)                     # a fern
for k, (c, reach, top) in enumerate(((0, 11, 3), (0, 10, 1), (1, 8, 0), (1, 11, 5), (2, 6, 2))):
    for side in (-1, 1):
        for i in range(reach + 1):
            y = round(7 - (7 - top) * min(1, i / (reach * .55)) + max(0, i - reach * .6) * .7)
            if 0 <= y < 8:
                a.rect(11 + side * i, y, 11 + side * i, min(y + (i % 2), 7), GRASS[c])
DRAWINGS['FERN'] = a


DRAWINGS['RUBBER'] = duck

# The robin of the monument (world_robin.c): it looks at us, it looks down at him, and it sleeps
DRAWINGS['ROBIN_AT_US'] = robin('..bbb..', '.bKrKb.', '.brorb.', 'brrrrrb', 'bwrrrwb', '.wwwww.', '..l.l..')
DRAWINGS['ROBIN_PEERS'] = robin('.......', '..bbb..', '.bbbbb.', 'bbKrKbb', 'brrorrb', '.wrrrw.', '..l.l..')
DRAWINGS['ROBIN_SLEEPS'] = robin('..bbb..', '.bbbbb.', 'bddbddb', 'brrrrrb', 'brrrrrb', '.wwwww.')

# The crane of the port (world_port.c): a boarded tower with its treadwheel inside, and the jib out over the water
a = Drawing(62, 52)
for i in range(37):                    # the jib, and what holds it up from below
    y = 17 - round(i * .42)
    a.rect(23 + i, y, 23 + i, y + 2, BARK_DARK).rect(23 + i, y, 23 + i, y, BARK_LIGHT)
for i in range(16):
    a.rect(26 + i, 26 - i, 27 + i, 27 - i, BARK_DARK)
a.rect(58, 3, 58, 28, (62, 54, 48)).rect(54, 29, 61, 36, WOOD).rect(54, 29, 61, 29, BARK_LIGHT).rect(54, 36, 61, 36, WOOD_DARK).rect(54, 32, 61, 32, WOOD_DARK)
for x in range(4, 27):
    a.rect(x, 16, x, 51, (WOOD, BARK_LIGHT, WOOD, BARK)[x % 4])
a.rect(2, 16, 28, 17, WOOD_DARK).rect(4, 31, 26, 31, WOOD_DARK).rect(4, 50, 26, 51, WOOD_DARK).rect(25, 18, 26, 51, BARK_DARK)
for y in range(15):                    # its roof
    a.rect(15 - 1 - y, 1 + y, 15 + 1 + y, 1 + y, RED_DARK if y % 3 == 2 else (176, 74, 50))
a.disc(14, 41, 8.4, (44, 32, 26))      # the wheel
for x, y in ((14, 33), (14, 49), (6, 41), (22, 41), (8, 35), (20, 35), (8, 47), (20, 47)):
    for k in range(9):
        a.rect(round(14 + (x - 14) * k / 8), round(41 + (y - 41) * k / 8), round(14 + (x - 14) * k / 8), round(41 + (y - 41) * k / 8), BARK_LIGHT)
a.rect(12, 21, 17, 27, (44, 32, 26)).rect(12, 27, 17, 27, BARK_LIGHT)
DRAWINGS['CRANE'] = a
# Of 1650: a post with a beam across it, and somebody has to turn the spokes
a = Drawing(62, 52)
TIMBER, TIMBER_LIGHT = (150, 104, 62), (170, 132, 84)
for i in range(16):                    # what holds it up behind
    a.rect(3 + i, 48 - i * 2, 6 + i, 50 - i * 2, WOOD_DARK)
a.rect(16, 8, 22, 51, TIMBER).rect(16, 8, 17, 51, TIMBER_LIGHT).rect(21, 8, 22, 51, WOOD_DARK)
for i in range(52):                    # the beam
    y = 14 - round(i * .22)
    a.rect(8 + i, y, 8 + i, y + 3, TIMBER).rect(8 + i, y, 8 + i, y, TIMBER_LIGHT).rect(8 + i, y + 3, 8 + i, y + 3, WOOD_DARK)
for i in range(18):
    a.rect(23 + i, 30 - i, 24 + i, 32 - i, WOOD_DARK)
a.rect(58, 7, 58, 26, SAND_DARK).rect(54, 27, 61, 36, (166, 84, 42)).rect(54, 27, 54, 36, (196, 130, 70)).rect(61, 27, 61, 36, WOOD_DARK)       # a barrel hangs from it
a.rect(54, 29, 61, 29, STEEL_DARK).rect(54, 34, 61, 34, STEEL_DARK)
a.rect(0, 50, 30, 51, WOOD_DARK).disc(19, 38, 4.4, WOOD_DARK).disc(19, 38, 2.4, TIMBER_LIGHT)
for x, y in ((19, 29), (19, 47), (10, 38), (28, 38)):
    for k in range(9):
        a.rect(round(19 + (x - 19) * k / 8), round(38 + (y - 38) * k / 8), round(19 + (x - 19) * k / 8), round(38 + (y - 38) * k / 8), TIMBER_LIGHT)
DRAWINGS['CRANE_OLD'] = a
# Of 1850: of one piece of iron, with a neck like a swan's
a = Drawing(62, 52)
IRON, IRON_LIGHT, IRON_DARK = (30, 80, 60), (70, 110, 88), (20, 58, 48)
_neck = [((1 - u) ** 3 * 15 + 3 * (1 - u) ** 2 * u * 13 + 3 * (1 - u) * u * u * 28 + u ** 3 * 57, (1 - u) ** 3 * 45 + 3 * (1 - u) ** 2 * u * 4 + 3 * (1 - u) * u * u * -3 + u ** 3 * 9, 6.4 - 4.6 * u)
         for u in (i / 90 for i in range(91))]
for _off, _r, _c in ((0, 0, IRON_DARK), (-.4, 1.1, IRON), (-1.2, 2.6, IRON_LIGHT), (-.2, 2.9, IRON)):
    for _x, _y, _thick in _neck:
        if _thick > _r:
            a.disc(_x + _off, _y + _off, _thick - _r, _c)
a.rect(58, 11, 58, 27, (38, 44, 46)).rect(54, 28, 61, 36, WOOD).rect(54, 28, 61, 28, BARK_LIGHT).rect(54, 36, 61, 36, WOOD_DARK).rect(57, 28, 58, 36, WOOD_DARK)
a.rect(3, 43, 27, 51, (122, 124, 130)).rect(3, 43, 27, 44, (150, 152, 158)).rect(3, 47, 27, 47, (98, 100, 108)).rect(25, 45, 27, 51, (98, 100, 108))
a.disc(23, 39, 4.6, IRON_DARK).disc(23, 39, 3.2, BRASS_DARK).disc(23, 39, 1.2, IRON_DARK)
DRAWINGS['CRANE_IRON'] = a
# The light he sails for in 1650: a tower of field stones with a basket on top. Its fire is a drawing of its own
a = Drawing(22, 38)
for y in range(12, 38):
    r = 5.4 + (y - 12) * .11
    for x in range(int(11 - r), int(10 + r) + 1):
        shade = (y // 3 * 7 + (x + y // 3 * 2) // 4) * 5 % 3
        a.rect(x, y, x, y, ((150, 139, 122), ROCK_WORN, ROCK_LIGHT)[shade] if x < int(10 + r) - 2 else ROCK)
    if y % 3 == 2:
        a.rect(int(11 - r), y, int(10 + r), y, ROCK)
a.rect(3, 11, 18, 13, ROCK).rect(3, 11, 18, 11, ROCK_LIGHT).rect(9, 30, 12, 37, BARK_DARK).rect(9, 20, 11, 22, (62, 54, 48))
a.rect(5, 8, 16, 10, (58, 60, 70)).rect(5, 6, 5, 8, (58, 60, 70)).rect(16, 6, 16, 8, (58, 60, 70))
DRAWINGS['LIGHT_OLD'] = a


# ---- The monument to GPT-3, where the wood begins: a parrot on a die. It says what is likely to come next, and the
# die says which. Drawn for its outline first: a short, deep, hooked beak that stands clear of the chest, a round head
# on its shoulders with one eye, upright with its claws on the die, the tail down the die's right side. Green copper in
# three steps of one blue-green, bluer and darker than leaves: pale where the rain washes it, dark below, one wing
# line. Nothing on it is gold, or it would be alive. It stands still, as a monument does.
LETTERS.setdefault('-', '00 00 11 00 00')
VERDIGRIS, VERDIGRIS_LIGHT, VERDIGRIS_DARK, VERDIGRIS_PIT = (64, 148, 150), (132, 204, 196), (34, 96, 108), (20, 56, 66)
PARROT_CELLS = ('.....LLLLL', '...LLMMMMMM', '..LMMMMMMMMM', 'LLMMMEMMMMMM', 'LMMMMMMMMMMM', 'MMMDMMMMMMMM', 'MMD.DMMMMMM', '.DD..DMMMM',
                '......MMMMML', '.....MMMMMMMML', '.....MMMMMDMMML', '.....MMMMDMMMMML', '.....MMMMDMMMMMMM', '.....MMMMDMMMMMMM',
                '......MMMMDMMMMMMM', '......MMMMDMMMMMMM', '.......MMMMDDMMMMMM', '.......DMMMMDDDMMMM', '.......DD.DD..DMMMM',
                '.......D..D...DMMMM', '...............DMMM', '...............DMMM', '...............DMM', '................DMM',
                '................DM', '................DM', '.................D')
a = Drawing(26, 37)
a.rect(6, 18, 17, 29, IVORY).rect(17, 19, 17, 29, IVORY_DARK).rect(6, 29, 17, 29, IVORY_DARK)
for px, py in ((2, 2), (8, 2), (5, 5), (2, 8), (8, 8)):
    a.rect(6 + px, 18 + py, 7 + px, 19 + py, BLACK)
for y, row in enumerate(PARROT_CELLS):
    for x, c in enumerate(row):
        if c != '.':
            a.rect(4 + x, y, 4 + x, y, {'L': VERDIGRIS_LIGHT, 'M': VERDIGRIS, 'D': VERDIGRIS_DARK, 'E': VERDIGRIS_PIT}[c])
a.rect(1, 30, 24, 35, ROCK).rect(1, 30, 24, 30, ROCK_LIGHT).rect(24, 31, 24, 35, ROCK_DARK).rect(0, 36, 25, 36, ROCK)
a.text((26 - sum(len(LETTERS[c].split()[0]) + 1 for c in 'GPT-3') + 1) // 2, 31, 'GPT-3', IVORY)
DRAWINGS['PARROT'] = a


def table():
    """for the board: colours, the rows of all of them (rows.py) and (name, w, h, first row, inks, how many runs) of every prop"""
    colors, rows, kinds = [], Rows(), []

    def index(c):
        if c not in colors:
            colors.append(c)
        return colors.index(c)

    for name, d in DRAWINGS.items():
        runs = []
        for y, row in enumerate(d.cells):
            x = 0
            while x < d.w:
                end = x
                while end < d.w and row[end] == row[x]:
                    end += 1
                if row[x] is not None:
                    runs.append((y, x, end, index(row[x])))
                x = end
        kinds.append((name, d.w, d.h, rows.add(d.w, d.h, runs)))
    rows.finish()
    return colors, rows, [(*k[:3], *rows.place(k[3])) for k in kinds]


def sheet(path, k=5, width=1500):
    from PIL import Image
    im = Image.new('RGB', (width, 4000), (52, 58, 66))
    x = y = 6
    tallest = 0
    for d in DRAWINGS.values():
        if x + d.w * k + 8 > width:
            x, y, tallest = 6, y + tallest + 8, 0
        for j, row in enumerate(d.cells):
            for i, c in enumerate(row):
                if c:
                    im.paste(c, (x + i * k, y + j * k, x + i * k + k, y + j * k + k))
        x += d.w * k + 10
        tallest = max(tallest, d.h * k)
    im.crop((0, 0, width, y + tallest + 8)).save(path)


if __name__ == '__main__':
    import sys
    sheet(sys.argv[1])
