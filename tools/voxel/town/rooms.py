"""What stands in his own house, by age. firmware/src/voxel/world_room.c puts it there: floor, walls, window, heaps, the sheets on
the wall and the shelf are the renderer's own blocks and cost no drawing. Here is only what an age has of its own.
ROOM_MACHINE: what he computes with, and what is always cooking on it.
ROOM_PROJECT: the thing he has begun and not finished.
ROOM_BENCH: what lies on his bench.
ROOM_SHELF: in the first two ages what he reckons with, later one thing he has kept from every age before: the house remembers.
ROOM_HANGS: under the ceiling, where the glass has room for a high one.
ROOM_CAT: the cat, when she isn't in the window outside (CAT_OUT in fronts.py)."""
from town_kit import *  # noqa: F403

SCREEN = (14, 24, 20)
ALU, ALU_DARK = (176, 180, 188), (120, 126, 136)
SOOT = (52, 56, 64)
CARD = (40, 44, 52)
CAST = (62, 62, 72)
BRASS_C, BRASS_C_DARK = (214, 170, 80), (150, 112, 50)
HIDE, HIDE_DARK = (206, 190, 150), (176, 156, 116)
PARCH, PARCH_DARK = (236, 224, 190), (196, 176, 134)
PEBBLE, PEBBLE_DARK, CLAY = (200, 196, 186), (120, 114, 108), (150, 104, 78)
MINT_E, MINT_E_DARK, CREAM = (168, 220, 200), (134, 190, 170), (244, 236, 208)
PEARL, PEARL_DARK = (236, 232, 244), (196, 194, 214)
LEAF, LEAF_LIGHT, LEAF_DARK = (96, 160, 90), (140, 196, 110), (62, 118, 70)
TOMATO = (214, 54, 46)
EARTH, EARTH_DARK = (126, 98, 66), (98, 76, 52)
HIS_DOOR = (222, 117, 82)
LED_GREEN = glow((110, 240, 150))
LED_CYAN = glow((120, 236, 250))
CYAN_PALE = glow((200, 250, 255))
LED_PINK = glow((255, 96, 150))
LED_WHITE = glow((220, 236, 255))
GAS = glow((214, 255, 190))
TUNG = glow((255, 220, 140))
MINT_LIGHT = glow((150, 255, 200))
EGG, YOLK = (250, 250, 244), (255, 190, 50)
GLASSY, GLASSY_DARK = (170, 210, 214), (120, 170, 180)
POTION = glow((120, 220, 140))


def line(a, x0, y0, x1, y1, c, wide=1):
    n = max(abs(x1 - x0), abs(y1 - y0), 1)
    for i in range(n + 1):
        x, y = round(x0 + (x1 - x0) * i / n), round(y0 + (y1 - y0) * i / n)
        a.rect(x, y, x + wide - 1, y, c)
    return a


def ring(a, cx, cy, r, r_in, c):
    for y in range(a.h):
        for x in range(a.w):
            if r_in * r_in < (x - cx) ** 2 + (y - cy) ** 2 <= r * r:
                a.cells[y][x] = c
    return a


def abacus(a, x, y, w, rows, colors, wood, light, dark, rod):
    """an open frame, one sees the wall through it; beads three by three, apart from each other"""
    h = 4 * len(rows) + 4
    for j in range(len(rows)):
        a.rect(x, y + 4 + j * 4, x + w - 1, y + 4 + j * 4, rod)
    a.rect(x, y, x + w - 1, y + 1, wood).rect(x, y, x + w - 1, y, light).rect(x, y + h - 2, x + w - 1, y + h - 1, wood).rect(x, y + h - 1, x + w - 1, y + h - 1, dark)
    a.rect(x, y, x + 1, y + h - 1, wood).rect(x, y, x, y + h - 1, light).rect(x + w - 2, y, x + w - 1, y + h - 1, wood).rect(x + w - 1, y, x + w - 1, y + h - 1, dark)
    for j, beads in enumerate(rows):
        c, shade = colors[j]
        for i in beads:
            a.rect(x + 2 + i, y + 3 + j * 4, x + 4 + i, y + 5 + j * 4, c).rect(x + 4 + i, y + 3 + j * 4, x + 4 + i, y + 5 + j * 4, shade)
    return a


def scrolls(a, places, ribbon=(176, 60, 52)):
    """rolled up, lying: from their end one sees how they are rolled"""
    for x, y, w in places:
        a.rect(x, y, x + w - 1, y + 2, PARCH).rect(x, y + 2, x + w - 1, y + 2, PARCH_DARK).rect(x, y, x + 2, y + 2, PARCH_DARK).rect(x + 1, y + 1, x + 1, y + 1, (120, 92, 62))
        a.rect(x + w // 2 + 1, y, x + w // 2 + 1, y + 2, ribbon)
    return a


# ================= 17th: fire. A pot over it, pebbles on sticks, and wings he will never dare =================
fire = []
for f in (0, 1, 2):
    a = Drawing(22, 26)
    line(a, 10, 1, 2, 23, WOOD_DARK, 2)
    line(a, 11, 1, 19, 23, WOOD, 2)
    a.rect(10, 0, 12, 1, BARK_DARK)
    a.rect(11, 2, 11, 8, (150, 124, 80))
    a.rect(5, 9, 17, 9, (96, 94, 100)).rect(6, 10, 16, 14, CARD).rect(7, 15, 15, 15, CARD).rect(6, 10, 7, 13, (70, 72, 80))
    a.rect(7, 8, 15, 8, (196, 170, 96))
    a.rect(8 + f * 2, 7, 9 + f * 2, 7, (226, 208, 150)).rect(13 - f, 8, 13 - f, 8, (226, 208, 150))
    a.rect(6, 21, 16, 22, FLAME_EDGE).rect(7, 19, 15, 20, FLAME).rect(9, 17, 13, 18, FLAME).rect(10, 18, 12, 20, FLAME_HOT)
    a.rect(8 + f, 17, 8 + f, 18, FLAME_EDGE).rect(14 - f, 16 + f % 2, 14 - f, 17, FLAME).rect(11, 16 - (f == 1), 11, 16, FLAME_HOT)
    line(a, 4, 22, 17, 23, BARK_DARK, 2)
    for x0, c in ((2, PEBBLE_DARK), (6, (88, 84, 82)), (10, PEBBLE_DARK), (14, (88, 84, 82)), (17, PEBBLE_DARK)):
        a.rect(x0, 24, x0 + 3, 25, c).rect(x0 + 1, 23, x0 + 2, 23, c)
    a.mark(steam=(11, 5))
    fire.append(a)
piece('ROOM_MACHINE', 0, *fire, every=170)

RUST, BONE = ((150, 66, 48), (112, 48, 38)), ((226, 218, 198), (186, 176, 156))
a = Drawing(30, 22)                    # his scrolls, in a basket, tally sticks and a jug
for x, y in ((1, 4), (8, 6), (4, 0)):
    a.rect(x, y, x + 2, 13, PARCH).rect(x + 2, y, x + 2, 13, PARCH_DARK).rect(x, y, x + 2, y, PARCH_DARK).rect(x + 1, y, x + 1, y, (120, 92, 62)).rect(x, y + 4, x + 2, y + 4, (176, 60, 52))
a.rect(0, 12, 11, 21, (176, 140, 92)).rect(0, 12, 11, 12, (206, 170, 116)).rect(10, 13, 11, 21, (140, 108, 68))
for j in range(3):
    for i in range(3):
        a.rect(2 + i * 4 - j % 2 * 2, 14 + j * 3, 3 + i * 4 - j % 2 * 2, 14 + j * 3, (140, 108, 68))
for n in range(3):
    line(a, 14 + n * 2, 21, 16 + n * 2, 9 + n, BARK_LIGHT if n % 2 else BARK)
a.rect(22, 13, 28, 21, CLAY).rect(23, 11, 27, 12, CLAY).rect(27, 13, 28, 21, (118, 78, 58)).rect(22, 15, 28, 15, (186, 138, 104)).rect(29, 14, 29, 17, (118, 78, 58))
piece('ROOM_BENCH', 0, a)

a = Drawing(36, 30)                    # a wing on a trestle: bones like a bat's, hide on the first three spaces, the last ones still bare
_joint, _tips = (31, 11), ((1, 1), (0, 10), (4, 19), (13, 24), (23, 24))
for n in range(3):
    (x1, y1), (x2, y2) = _tips[n], _tips[n + 1]
    for y in range(a.h):
        for x in range(a.w):
            d = (x1 - _joint[0]) * (y2 - _joint[1]) - (x2 - _joint[0]) * (y1 - _joint[1])
            u = ((x - _joint[0]) * (y2 - _joint[1]) - (x2 - _joint[0]) * (y - _joint[1])) / d
            v = ((x1 - _joint[0]) * (y - _joint[1]) - (x - _joint[0]) * (y1 - _joint[1])) / d
            if u >= 0 and v >= 0 and u + v <= .94 - .5 * min(u, v):
                a.rect(x, y, x, y, HIDE if v < u else HIDE_DARK)
for n, (x, y) in enumerate(_tips):
    line(a, _joint[0], _joint[1], x, y, BARK_LIGHT if n < 3 else BARK, 1)
line(a, 31, 10, 1, 0, BARK_LIGHT)
a.rect(29, 9, 33, 13, BARK_DARK).rect(30, 10, 32, 12, BRASS_C)
line(a, 31, 14, 27, 29, BARK, 2)
line(a, 32, 14, 33, 29, BARK_DARK, 2)
a.rect(29, 22, 33, 22, BARK_DARK)
piece('ROOM_PROJECT', 0, a)


# ================= 18th: candle. A still that bubbles, the abacus and his scrolls, an orrery one planet short =================
still = []
for f in (0, 1, 2):
    a = Drawing(21, 26)
    a.rect(3, 19, 13, 20, CAST).rect(4, 21, 5, 25, CAST).rect(11, 21, 12, 25, CAST).rect(2, 25, 6, 25, CAST).rect(10, 25, 14, 25, CAST)
    a.rect(5, 18, 11, 18, FLAME_EDGE).rect(6 + f, 17, 7 + f, 17, FLAME).rect(9 - f, 17, 9 - f, 17, FLAME_HOT)
    a.disc(8, 12, 5.2, GLASSY)
    for y in range(11, 18):
        for x in range(2, 15):
            if a.cells[y][x] == GLASSY and (x - 8) ** 2 + (y - 12) ** 2 <= 17:
                a.cells[y][x] = POTION
    a.rect(4 + f * 2, 12 - (f == 1), 5 + f * 2, 12 - (f == 1), CYAN_PALE).rect(11 - f, 14, 11 - f, 14, CYAN_PALE)
    a.rect(7, 3, 9, 7, GLASSY).rect(8, 4, 8, 7, GLASSY_DARK).rect(6, 1, 10, 3, BRASS_C)
    line(a, 10, 2, 18, 9, BRASS_C, 2)
    line(a, 11, 3, 18, 10, BRASS_C_DARK)
    a.rect(16, 12, 20, 17, GLASSY).rect(17, 15, 19, 16, POTION).rect(18, 11 + f, 18, 11 + f, POTION).rect(16, 18, 20, 18, GLASSY_DARK)
    a.rect(15, 19, 20, 25, WOOD).rect(15, 19, 20, 19, BARK_LIGHT)
    a.mark(steam=(8, 0))
    still.append(a)
piece('ROOM_MACHINE', 1, *still, every=260)

a = Drawing(34, 17)                    # a candle, his scrolls in a jar and in a pile, the quill
a.rect(2, 2, 2, 3, FLAME_HOT).rect(2, 4, 2, 4, FLAME).rect(1, 5, 3, 12, IVORY).rect(3, 5, 3, 12, IVORY_DARK).rect(1, 7, 1, 8, (250, 249, 245)).rect(0, 13, 4, 14, BRASS_C).rect(1, 15, 3, 16, BRASS_C_DARK)
for x, y in ((8, 2), (11, 0), (14, 3)):
    a.rect(x, y, x + 2, 10, PARCH).rect(x + 2, y, x + 2, 10, PARCH_DARK).rect(x, y, x + 2, y, PARCH_DARK).rect(x + 1, y, x + 1, y, (120, 92, 62)).rect(x, y + 4, x + 2, y + 4, (176, 60, 52))
a.rect(7, 9, 17, 16, (52, 96, 140)).rect(7, 9, 17, 9, IVORY).rect(7, 13, 17, 13, IVORY).rect(16, 10, 17, 16, (38, 70, 106))
scrolls(a, ((19, 14, 12), (20, 11, 11), (21, 8, 9)))
line(a, 32, 13, 33, 4, IVORY)
piece('ROOM_BENCH', 1, a)


def planet(a, x, y, r, light, dark):
    """round, and lit by its sun"""
    a.disc(x, y, r, dark)
    for j in range(a.h):
        for i in range(a.w):
            if a.cells[j][i] == dark and (i - x + (.8 if x > 15 else -.8)) ** 2 + (j - y) ** 2 <= (r - .5) ** 2:
                a.cells[j][i] = light


orrery = []
for f in range(8):
    a = Drawing(32, 30)
    a.rect(15, 14, 16, 24, BRASS_C).rect(16, 14, 16, 24, BRASS_C_DARK).rect(14, 19, 17, 20, BRASS_C).rect(11, 25, 20, 26, WOOD_DARK).rect(8, 27, 23, 27, BARK_LIGHT).rect(8, 28, 23, 29, WOOD)
    turn = f / 8 * 2 * math.pi
    back, fore = [], []
    for n, (r, its) in enumerate(((7.5, (1.6, (236, 160, 80), (180, 108, 56))), (11, (2.3, (96, 150, 200), (52, 92, 140))), (14, None))):
        th = turn * (2, 1, 1)[n] + (0.4, 2.4, 5.2)[n]
        (fore if math.sin(th) > 0 else back).append((15.5 + r * math.cos(th), 10.5 + r * .42 * math.sin(th), its))
    for q in range(64):                # the ring they run on
        x, y = 15.5 + 13 * math.cos(q * math.pi / 32), 10.5 + 5.4 * math.sin(q * math.pi / 32)
        if math.sin(q * math.pi / 32) < .1:
            a.rect(round(x), round(y), round(x), round(y), BRASS_C_DARK)
    for group in (back, None, fore):
        if group is None:
            a.disc(15.5, 10, 4.2, BRASS).disc(14.5, 9, 2.4, FLAME_HOT)
            for q in range(64):
                x, y = 15.5 + 13 * math.cos(q * math.pi / 32), 10.5 + 5.4 * math.sin(q * math.pi / 32)
                if math.sin(q * math.pi / 32) >= .1:
                    a.rect(round(x), round(y), round(x), round(y), BRASS_C)
            continue
        for x, y, its in group:
            line(a, 15, 11, round(x), round(y), BRASS_C_DARK)
            if its:
                planet(a, x, y, *its)
            else:                      # and here one is still to come: only the peg is there
                a.rect(round(x), round(y) - 3, round(x), round(y), BRASS_C)
    orrery.append(a)
piece('ROOM_PROJECT', 1, *orrery, every=360)

# ================= 19th: gas. The engine of brass wheels, with a column still missing; tea on top =================
engine = []
for f in range(4):
    a = Drawing(23, 30)
    a.rect(1, 7, 20, 8, CAST).rect(1, 26, 20, 27, CAST).rect(1, 7, 2, 27, CAST).rect(19, 7, 20, 27, CAST).rect(0, 28, 4, 29, CAST).rect(17, 28, 21, 29, CAST)
    a.rect(3, 9, 18, 25, (34, 36, 44))
    for n, x in enumerate((4, 8, 12, 16)):
        first = 9 if n < 3 else 19
        a.rect(x + 1, 9, x + 1, 25, (96, 98, 108))
        for y in range(first, 25, 3):
            turned = (y // 3 + n + (f if n == 2 else 0)) % 2
            a.rect(x, y, x + 2, y + 1, BRASS_C if turned else BRASS_C_DARK).rect(x + (f + y) % 3 if n == 2 else x + 1, y, x + (f + y) % 3 if n == 2 else x + 1, y, (255, 226, 150))
    a.rect(21, 13, 22, 14, CAST).rect(21 if f % 2 else 22, 15, 22, 16 + f % 2, BRASS_C)     # the crank
    # a teapot on top
    a.rect(7, 2, 13, 6, IVORY).rect(8, 1, 12, 1, IVORY).rect(9, 0, 11, 0, (70, 104, 150)).rect(7, 4, 13, 4, (70, 104, 150))
    a.rect(5, 3, 6, 4, IVORY).rect(4, 2, 5, 2, IVORY).rect(14, 2, 15, 2, IVORY_DARK).rect(15, 3, 15, 4, IVORY_DARK).rect(14, 5, 15, 5, IVORY_DARK)
    a.mark(steam=(4, 0))
    engine.append(a)
piece('ROOM_MACHINE', 2, *engine, every=300)

a = Drawing(32, 15)                    # ledgers, plans rolled up, the green lamp, a telegraph that lets its tape run
a.rect(0, 10, 9, 12, (112, 50, 44)).rect(1, 7, 8, 9, (58, 96, 78)).rect(0, 13, 9, 14, (96, 72, 56)).rect(0, 11, 9, 11, PARCH).rect(1, 8, 8, 8, PARCH)
a.rect(2, 4, 7, 6, (52, 92, 160)).rect(2, 4, 2, 6, IVORY).rect(7, 4, 7, 6, IVORY)
a.rect(12, 1, 19, 2, (66, 168, 110)).rect(11, 3, 20, 4, (46, 142, 90)).rect(12, 5, 19, 5, GAS).rect(15, 6, 16, 12, BRASS_C).rect(13, 13, 18, 14, BRASS_C_DARK)
a.rect(22, 9, 27, 14, WOOD_DARK).rect(23, 5, 26, 8, GLASSY).rect(24, 6, 25, 8, BRASS_C).rect(22, 9, 27, 9, BRASS_C)
tape = ((28, 10), (29, 10), (30, 11), (31, 12), (31, 13), (30, 14), (29, 13), (29, 14))
for x, y in tape:
    a.rect(x, y, x, y, IVORY)
piece('ROOM_BENCH', 2, a)

a = Drawing(30, 28)                    # a velocipede: the great wheel is done, the small one is a crate
ring(a, 11, 16, 10.6, 8.4, (30, 32, 40))
for q in range(6):
    th = q * math.pi / 3 + .2
    line(a, 11, 16, round(11 + 8.2 * math.cos(th)), round(16 + 8.2 * math.sin(th)), (206, 210, 216))
a.rect(10, 15, 12, 17, BRASS_C)
line(a, 11, 16, 12, 5, CAST, 2)
line(a, 12, 5, 19, 7, CAST, 2)
line(a, 19, 7, 25, 19, CAST, 2)
a.rect(9, 2, 15, 2, CAST).rect(8, 1, 9, 2, BRASS_C).rect(15, 1, 16, 2, BRASS_C).rect(12, 3, 13, 5, CAST)
a.rect(15, 4, 20, 5, BARK_DARK).rect(16, 3, 19, 3, BARK)
a.rect(21, 20, 29, 27, WOOD).rect(21, 20, 29, 20, BARK_LIGHT).rect(21, 23, 29, 23, WOOD_DARK).rect(25, 20, 25, 27, WOOD_DARK)
piece('ROOM_PROJECT', 2, a)

# ================= 20th: tungsten. A cabinet with two reels of tape, coffee on top; the television; a rocket half painted ====
cabinet = []
for f in range(4):
    a = Drawing(22, 30)
    a.rect(1, 7, 20, 29, MINT_E).rect(17, 7, 20, 29, MINT_E_DARK).rect(1, 7, 20, 7, ALU).rect(1, 28, 20, 29, ALU_DARK).rect(1, 7, 1, 29, (200, 240, 224))
    a.rect(2, 8, 17, 17, (60, 80, 78))
    for cx in (6, 13):
        a.disc(cx, 12, 3.6, IVORY).disc(cx, 12, 2.3, (112, 78, 58)).disc(cx, 12, .8, IVORY)
        th = f * math.pi / 4 + cx
        for q in range(2):
            a.rect(round(cx + 3 * math.cos(th + q * math.pi)), round(12 + 3 * math.sin(th + q * math.pi)), round(cx + 3 * math.cos(th + q * math.pi)), round(12 + 3 * math.sin(th + q * math.pi)), (60, 80, 78))
    a.rect(6, 16, 13, 16, (112, 78, 58)).rect(9, 17, 10, 17, (112, 78, 58))
    a.rect(3, 19, 15, 22, CARD)
    for n in range(10):
        on = (n * 7 + f * 3) % 5
        a.rect(4 + n % 5 * 2 + n % 5 // 3, 20 + n // 5, 4 + n % 5 * 2 + n % 5 // 3, 20 + n // 5, TUNG if on < 2 else LED_PINK if on == 2 else (86, 90, 100))
    for y in (24, 26):
        a.rect(3, y, 15, y, MINT_E_DARK)
    # the percolator
    a.rect(8, 2, 12, 6, ALU).rect(9, 2, 9, 6, (224, 228, 234)).rect(9, 1, 11, 1, ALU_DARK).rect(10, 0, 10, 0, GLASSY).rect(13, 3, 14, 3, BLACK).rect(14, 4, 14, 5, BLACK).rect(13, 6, 14, 6, BLACK)
    a.rect(6, 3, 7, 3, ALU).rect(5, 2, 6, 2, ALU)
    a.mark(steam=(10, 0))
    cabinet.append(a)
piece('ROOM_MACHINE', 3, *cabinet, every=220)

tv = []
for f in (0, 1):
    a = Drawing(32, 17)
    line(a, 7, 3, 3, 0, ALU_DARK)
    line(a, 8, 3, 12, 0, ALU_DARK)
    a.rect(0, 4, 15, 15, (140, 96, 60)).rect(0, 4, 15, 4, (176, 128, 86)).rect(1, 16, 2, 16, BLACK).rect(13, 16, 14, 16, BLACK)
    a.rect(1, 5, 11, 14, CARD)
    for n, c in enumerate((LED_WHITE, TUNG, LED_CYAN, LED_GREEN, LED_PINK)):
        a.rect(2 + n * 2, 6, 3 + n * 2 - (n == 4), 12, c)
    a.rect(2, 13, 10, 13, LED_WHITE if f else CARD)
    a.rect(13, 6, 14, 7, ALU).rect(13, 9, 14, 10, ALU).rect(13, 12, 14, 14, (98, 66, 42))
    a.rect(18, 13, 27, 16, ALU).rect(18, 13, 27, 13, (224, 228, 234))
    for n, x in enumerate((19, 22, 25)):
        a.rect(x, 8, x + 1, 12, GLASSY).rect(x, 10 - (f + n) % 2, x + 1, 11, TUNG)
    line(a, 31, 16, 28, 9, CARD)
    a.rect(28, 8, 28, 8, FLAME)
    tv.append(a)
piece('ROOM_BENCH', 3, *tv, every=500)

a = Drawing(22, 32)                    # the rocket: red nose, the lower half still in primer, one fin on the floor
PRIMER, PRIMER_DARK = (150, 152, 156), (120, 122, 128)
a.rect(9, 0, 10, 2, RED).rect(8, 3, 11, 5, RED).rect(8, 4, 8, 5, RED_DARK)
a.rect(7, 6, 12, 24, CREAM).rect(7, 6, 7, 24, (214, 204, 172))
for y in range(15, 25):
    a.rect(7, y, 12 if y > 16 else 9 + (y - 15) * 2, y, PRIMER)
    a.rect(7, y, 7, y, PRIMER_DARK)
a.rect(9, 8, 10, 9, (150, 190, 214)).rect(8, 8, 8, 9, ALU).rect(11, 8, 11, 9, ALU).rect(9, 7, 10, 7, ALU).rect(9, 10, 10, 10, ALU)
a.rect(7, 12, 12, 12, BLACK).rect(8, 12, 8, 12, IVORY).rect(10, 12, 10, 12, IVORY).rect(12, 12, 12, 12, IVORY)
for k in range(7):                     # the left fin
    a.rect(6 - min(k, 3), 19 + k, 6, 19 + k, RED)
a.rect(8, 25, 11, 26, CARD)
line(a, 7, 25, 4, 31, ALU_DARK)
line(a, 12, 25, 15, 31, ALU_DARK)
a.rect(16, 5, 16, 31, ALU_DARK).rect(19, 5, 19, 31, ALU_DARK)
for y in range(7, 31, 3):
    a.rect(16, y, 19, y, ALU)
a.rect(13, 9, 15, 9, ALU)
a.rect(0, 28, 3, 31, ALU).rect(0, 28, 3, 28, CREAM).rect(1, 25, 1, 27, WOOD)       # the pot of paint
piece('ROOM_PROJECT', 3, a)

# ================= 21st: LED. The rig with its three fans, an egg frying on it; two screens; a printer and half a boat ======
rig = []
for f in (0, 1):
    a = Drawing(20, 24)
    a.rect(0, 5, 19, 23, ALU_DARK).rect(1, 6, 18, 22, (24, 26, 32)).rect(0, 5, 19, 5, ALU)
    for n, c in enumerate((LED_CYAN, LED_PINK, LED_GREEN)):
        x0 = 2 + n * 6
        a.rect(x0, 7, x0 + 3, 21, CARD)
        for y0 in (9, 16):
            a.rect(x0, y0, x0 + 3, y0 + 3, c).rect(x0 + 1, y0 + 1, x0 + 2, y0 + 2, CARD)
            a.rect(x0 + 1 + (f + n) % 2, y0 + 1 + f, x0 + 1 + (f + n) % 2, y0 + 1 + f, c)
    a.rect(2, 3, 13, 4, CARD).rect(14, 3, 19, 3, CARD)        # the pan
    a.rect(4, 2, 11, 2, EGG).rect(5 + f, 1, 9 + f, 1, EGG).rect(7, 1, 8, 2, YOLK)
    a.mark(steam=(8, 0))
    rig.append(a)
piece('ROOM_MACHINE', 4, *rig, every=320)

screens = []
for f in (0, 1):
    a = Drawing(31, 21)
    for x0, kind in ((0, 0), (16, 1)):
        a.rect(x0, 0, x0 + 14, 12, SOOT).rect(x0 + 1, 1, x0 + 13, 11, SCREEN)
        a.rect(x0 + 6, 13, x0 + 8, 19, ALU_DARK).rect(x0 + 3, 20, x0 + 11, 20, ALU_DARK)
        if kind == 0:                  # lines of a terminal
            for j, w in enumerate((8, 4, 10, 6)):
                a.rect(x0 + 2, 2 + j * 2, x0 + 1 + w, 2 + j * 2, LED_GREEN)
            if f:
                a.rect(x0 + 2, 10, x0 + 3, 10, LED_GREEN)
        else:                          # the bar that never fills
            a.rect(x0 + 2, 4, x0 + 12, 8, LED_WHITE).rect(x0 + 3, 5, x0 + 11, 7, SCREEN).rect(x0 + 3, 5, x0 + 9 + f, 7, LED_CYAN)
    screens.append(a)
piece('ROOM_BENCH', 4, *screens, every=600)

PLA = (236, 236, 232)
printer = []
for f in (0, 1, 2, 3):
    a = Drawing(24, 27)
    a.rect(1, 3, 2, 22, SOOT).rect(21, 3, 22, 22, SOOT).rect(1, 2, 22, 3, SOOT).rect(0, 22, 23, 24, CARD).rect(2, 25, 3, 26, CARD).rect(20, 25, 21, 26, CARD)
    a.rect(3, 21, 20, 21, ALU)
    a.rect(7, 19, 17, 20, LED_CYAN).rect(6, 18, 18, 18, LED_CYAN).rect(5, 17, 19, 17, PLA)        # the hull, as far as it is
    x = 6 + (f if f < 3 else 1) * 5
    a.rect(3, 9, 20, 9, ALU_DARK).rect(x, 8, x + 3, 11, ALU).rect(x + 1, 12, x + 2, 13, LED_PINK)
    a.rect(15, 0, 19, 1, LED_PINK).rect(16, 2, 18, 2, LED_PINK)
    for y in range(3, 8):
        a.rect(x + 2 + (17 - x - 2) * (7 - y) // 5, y, x + 2 + (17 - x - 2) * (7 - y) // 5, y, LED_PINK)
    printer.append(a)
piece('ROOM_PROJECT', 4, *printer, every=380)

# ================= 22nd: living light. A stone that thinks, tomatoes ripen in its warmth; panes of light; a world he is making ===
stone = []
for f in range(4):
    a = Drawing(22, 30)
    up = (0, 1, 0, -1)[f]
    a.rect(6, 23, 15, 24, PEARL).rect(7, 25, 14, 27, PEARL_DARK).rect(5, 28, 16, 29, PEARL).rect(6, 23, 7, 24, (250, 248, 255))
    a.rect(4, 22, 17, 22, LED_CYAN).rect(7, 21, 14, 21, MINT_LIGHT)
    for k, half in enumerate((1, 1, 2, 2, 3, 3, 4, 3, 3, 2, 2, 1, 1)):
        y = 5 + k + up
        a.rect(11 - half, y, 10 + half, y, LED_CYAN).rect(11, y, 10 + half, y, CYAN_PALE)
        a.rect(10, y, 10, y, MINT_LIGHT)
    # the vine
    vine = ((16, 27), (17, 26), (17, 25), (18, 24), (18, 23), (17, 22), (17, 20), (18, 19), (19, 18), (19, 16), (18, 15), (18, 13), (19, 12), (19, 10), (18, 9))
    for x, y in vine:
        a.rect(x, y, x, y + 1, LEAF_DARK)
    for x, y, c in ((19, 21, LEAF), (15, 18, LEAF), (20, 14, LEAF_LIGHT), (16, 11, LEAF), (19, 7, LEAF_LIGHT), (17, 8, LEAF)):
        a.rect(x, y, x + 1, y + 1, c)
    for x, y, c in ((20, 17, TOMATO), (16, 14, TOMATO), (20, 24, TOMATO), (20, 10, (150, 200, 90))):
        a.rect(x, y, x + 1, y + 1, c)
    stone.append(a)
piece('ROOM_MACHINE', 5, *stone, every=420)

panes = []
for f in (0, 1):
    a = Drawing(31, 18)
    for x0, y0, w, h in ((0, 1, 12, 9), (14, 0, 9, 7)):
        a.rect(x0, y0, x0 + w, y0, LED_CYAN).rect(x0, y0 + h, x0 + w, y0 + h, LED_CYAN).rect(x0, y0, x0, y0 + h, LED_CYAN).rect(x0 + w, y0, x0 + w, y0 + h, LED_CYAN)
        for j in range(2, h - 1, 2):
            a.rect(x0 + 2, y0 + j, x0 + 2 + (j * 5 + x0 + f * 2) % (w - 4), y0 + j, MINT_LIGHT)
    # the seedling of his tree under glass
    a.rect(22, 7, 30, 7, GLASSY).rect(21, 8, 21, 15, GLASSY).rect(31 - 1, 8, 30, 15, GLASSY).rect(21, 16, 30, 17, PEARL_DARK)
    a.rect(25, 12, 26, 15, BARK).rect(23, 9, 28, 11, LEAF).rect(24, 8, 27, 8, LEAF_LIGHT).rect(23, 11, 24, 12, LEAF_DARK)
    a.rect(5, 12, 7, 15, PEARL).rect(3, 16, 9, 17, PEARL_DARK)
    panes.append(a)
piece('ROOM_BENCH', 5, *panes, every=700)

model = []                             # a small world in the air, a corner of it not built yet. His house is on it
for f in range(4):
    a = Drawing(26, 29)
    up = (0, 1, 1, 0)[f]
    a.rect(6, 27, 19, 28, PEARL_DARK).rect(8, 26, 17, 26, PEARL).rect(9, 25, 16, 25, LED_CYAN)
    y0 = 9 + up
    a.rect(2, y0, 23, y0 + 1, (104, 156, 66)).rect(2, y0, 23, y0, (150, 190, 88))
    for k, (x0, x1) in enumerate(((2, 23), (2, 23), (4, 21), (4, 21), (6, 19), (8, 17), (8, 17), (10, 15), (12, 13))):
        y = y0 + 2 + k
        a.rect(x0, y, x1, y, EARTH if (k // 2) % 2 == 0 else EARTH_DARK)
        a.rect(x0, y, x0 + 1, y, EARTH_DARK)
    for x0, y, x1 in ((20, y0, 23), (20, y0 + 1, 23), (20, y0 + 2, 23), (22, y0 + 3, 23), (20, y0 + 3, 21)):     # the corner that is missing
        for x in range(x0, x1 + 1):
            a.cells[y][x] = None
    a.rect(20, y0, 21, y0 + 1, LED_CYAN).rect(20, y0, 20, y0, None)
    a.rect(22, y0 - 4 + up, 23, y0 - 3 + up, LED_CYAN)          # a block on its way
    a.rect(6, y0 - 3, 6, y0 - 1, BARK).rect(4, y0 - 7, 8, y0 - 4, LEAF).rect(5, y0 - 8, 7, y0 - 8, LEAF_LIGHT).rect(4, y0 - 5, 5, y0 - 4, LEAF_DARK)
    a.rect(12, y0 - 3, 16, y0 - 1, PEARL).rect(13, y0 - 4, 15, y0 - 4, LEAF).rect(14, y0 - 2, 14, y0 - 1, HIS_DOOR)
    model.append(a)
piece('ROOM_PROJECT', 5, *model, every=520)

# ================= The two that are there in every age =================
CAT, CAT_DARK, CAT_EYE = (62, 58, 68), (44, 42, 52), (206, 226, 120)
cats = []
for eyes, tail in (("ekek", (".kkkkk..", ".kkkkk.k", ".kkkkkkk")), ("ekek", (".kkkkk.k", ".kkkkk.k", ".kkkkkkk")), ("kkkk", (".kkkkk..", ".kkkkk.k", ".kkkkkkk")), ("ekek", (".kkkkk..", ".kkkkk..", ".kkkkkkk"))):
    cats.append(Drawing(8, 8).rows(0, 0, ("k..k....", "kkkk....", eyes + "....", "kkkk....", ".kkkk...", *tail), {"k": CAT, "e": CAT_EYE}).rect(4, 5, 4, 7, CAT_DARK))
piece('ROOM_CAT', ALL, *cats, every=900)

# ================= What hangs from the ceiling, by its uppermost row =================
a = Drawing(38, 15)                    # a pole with herbs, a ham, garlic, more herbs
a.rect(0, 0, 37, 1, BARK).rect(0, 0, 37, 0, BARK_LIGHT)
for x, h, light, dark in ((1, 9, LEAF, LEAF_DARK), (8, 11, (150, 142, 78), (112, 104, 58)), (31, 10, LEAF_LIGHT, LEAF)):
    a.rect(x + 2, 2, x + 2, 4, BARK_DARK).rect(x + 1, 4, x + 3, h - 1, light).rect(x, 6, x + 4, h - 2, light).rect(x + 3, 5, x + 4, h - 2, dark).rect(x + 1, h, x + 1, h, dark).rect(x + 3, h, x + 3, h, dark)
a.rect(18, 2, 18, 3, BARK_DARK).rect(17, 4, 19, 6, (226, 208, 180)).rect(16, 6, 20, 12, (168, 74, 58)).rect(15, 8, 21, 11, (168, 74, 58)).rect(20, 8, 21, 11, (128, 52, 44)).rect(17, 13, 19, 13, (128, 52, 44)).rect(16, 8, 16, 9, (206, 112, 88))
for j in range(3):
    a.rect(26, 2 + j * 4, 28, 4 + j * 4, IVORY).rect(28, 2 + j * 4, 28, 4 + j * 4, IVORY_DARK).rect(27, 5 + j * 4, 27, 5 + j * 4, PARCH_DARK)
piece('ROOM_HANGS', 0, a)

a = Drawing(15, 21)                    # the balloon he thinks of, small, in the blue of his door
for y in range(14):
    half = (2.5, 4.5, 5.5, 6.5, 7.5, 7.5, 7.5, 7.5, 7.5, 6.5, 5.5, 4.5, 3.5, 2.5)[y]
    for x in range(15):
        u = (x - 7) / half
        if abs(u) < 1:
            stripe = int((u + 1) * 2.5)
            a.rect(x, y, x, y, BRASS_C if y in (5, 6) else ((52, 120, 164), PARCH, (52, 120, 164), PARCH_DARK, (36, 84, 118))[stripe])
line(a, 5, 14, 6, 17, BARK)
line(a, 9, 14, 8, 17, BARK)
a.rect(5, 17, 9, 20, BARK_LIGHT).rect(5, 17, 9, 17, (196, 150, 96)).rect(9, 18, 9, 20, BARK)
piece('ROOM_HANGS', 1, a)

a = Drawing(29, 15)                    # a gasolier with three globes
a.rect(14, 0, 14, 11, BRASS_C).rect(13, 7, 15, 10, BRASS_C).rect(15, 7, 15, 10, BRASS_C_DARK).rect(3, 9, 25, 9, BRASS_C).rect(3, 10, 25, 10, BRASS_C_DARK).rect(13, 12, 15, 12, BRASS_C_DARK)
for x in (0, 11, 22):
    y = 1 if x != 11 else 0
    if x != 11:
        a.rect(x + 3, y + 7, x + 3, 9, BRASS_C).rect(x + 1, y + 1, x + 5, y + 5, GAS).rect(x + 2, y, x + 4, y + 6, GAS).rect(x + 2, y + 7, x + 4, y + 7, BRASS_C)
a.rect(12, 12, 16, 14, GAS).rect(13, 11, 15, 11, BRASS_C)
piece('ROOM_HANGS', 2, a)

a = Drawing(25, 21)                    # a lamp like the first satellite: rods all round, a light at the end of each
for n in range(10):
    th = n * math.pi / 5 + .3
    line(a, 12, 10, round(12 + 9 * math.cos(th)), round(10 + 8 * math.sin(th)), BRASS_C_DARK if math.sin(th) > .3 else BRASS_C)
for n in range(10):
    th = n * math.pi / 5 + .3
    x, y = round(12 + 10 * math.cos(th)), round(10 + 8.6 * math.sin(th))
    a.rect(x, y, x + 1, y + 1, TUNG)
a.disc(12, 10, 3.4, BRASS_C).disc(11.4, 9.4, 1.8, (250, 222, 150)).rect(12, 0, 12, 6, BRASS_C_DARK)
piece('ROOM_HANGS', 3, a)

a = Drawing(35, 15)                    # three black shades on a rail, and what lights in them
a.rect(0, 0, 34, 0, SOOT)
for x, y in ((0, 7), (13, 4), (26, 8)):
    a.rect(x + 4, 1, x + 4, y, SOOT).rect(x + 3, y, x + 5, y + 1, CARD).rect(x + 1, y + 2, x + 7, y + 3, CARD).rect(x, y + 4, x + 8, y + 4, CARD).rect(x + 1, y + 2, x + 1, y + 3, ALU_DARK).rect(x + 2, y + 5, x + 6, y + 5, TUNG)
piece('ROOM_HANGS', 4, a)

a = Drawing(38, 16)                    # his garden, hanging; what shines in it is ripe
a.rect(0, 0, 37, 1, PEARL).rect(0, 1, 37, 1, PEARL_DARK)
for n, h in enumerate((8, 12, 6, 14, 9, 5, 11, 7, 13, 6)):
    x = 1 + n * 4 - n // 5
    for y in range(2, h):
        a.rect(x + (y // 2 + n) % 2, y, x + 1 + (y // 2 + n) % 2, y, (LEAF, LEAF_LIGHT, LEAF_DARK)[(n + y // 3) % 3])
    if n % 3 == 1:
        a.rect(x, h, x + 1, h + 1, MINT_LIGHT)
    elif n % 3 == 0:
        a.rect(x, h, x + 1, h + 1, TOMATO)
piece('ROOM_HANGS', 5, a)

# ================= On the shelf =================
a = Drawing(29, 17)                    # pebbles on sticks: his first abacus
abacus(a, 0, 1, 20, ((0, 4, 13), (0, 9, 13), (0, 4, 8, 13)), (RUST, BONE, ((108, 128, 132), (78, 96, 100))), BARK_LIGHT, (166, 124, 86), BARK_DARK, BARK_DARK)
scrolls(a, ((21, 14, 8), (21, 11, 8)))
piece('ROOM_SHELF', 0, a)
a = Drawing(29, 17)
abacus(a, 0, 1, 20, ((0, 4, 13), (0, 9, 13), (0, 4, 8, 13)), (((214, 62, 50), (156, 42, 38)), ((74, 150, 108), (50, 108, 78)), ((74, 126, 186), (50, 90, 138))), (150, 96, 58), (186, 130, 84), BARK_DARK, BRASS_C_DARK)
scrolls(a, ((21, 14, 8), (21, 11, 8), (22, 8, 7)))
piece('ROOM_SHELF', 1, a)
for age in range(2, 6):
    a = Drawing(29, 9)
    a.rect(0, 1, 6, 8, BARK).rect(1, 2, 5, 7, (60, 40, 28)).rect(0, 1, 6, 1, BARK_LIGHT)                    # the abacus,
    a.rect(1, 3, 2, 3, (214, 62, 50)).rect(5, 3, 5, 3, (214, 62, 50)).rect(1, 5, 1, 5, BRASS_C).rect(4, 5, 5, 5, BRASS_C).rect(1, 7, 3, 7, (106, 155, 204))
    a.disc(11, 4, 2.9, (70, 120, 170)).rect(10, 3, 11, 5, LEAF).rect(12, 2, 12, 3, LEAF).rect(9, 8, 13, 8, BARK).rect(11, 7, 11, 7, BRASS_C)          # the globe,
    if age > 2:                        # a brass wheel,
        a.disc(18, 5, 3, BRASS_C).rect(17, 4, 18, 5, CAST).rect(17, 1, 18, 1, BRASS_C).rect(14, 5, 14, 5, BRASS_C).rect(21, 5, 21, 5, BRASS_C)
    if age > 3:                        # a reel of tape,
        a.disc(25, 5, 3.4, ALU).disc(25, 5, 1.4, CARD).rect(23, 3, 23, 3, CARD).rect(27, 3, 27, 3, CARD).rect(25, 8, 25, 8, CARD)
    piece('ROOM_SHELF', age, a)
