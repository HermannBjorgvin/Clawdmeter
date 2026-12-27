"""CART: what brings the stones and the wood, facing right. It stands beside what is being built.
PASSER: what goes by behind the path now and then, facing right; in the 22nd it hovers.
SCAFFOLD: round the house while it goes up, its decks under the two who hammer. BOUGH: the green one for the ridge."""
from town_kit import *  # noqa: F403

# The age's row of the palette (DIRECTION.md 4). Orange is only his.
YEL, YEL_D = (250, 206, 70), (204, 158, 40)                    # hard-hat yellow: hats, one stripe on the crew's things
# the crew's hat, as crew.py has it
BARK, WD, WDD, END, END_D = (112, 80, 52), WOOD, WOOD_DARK, (226, 190, 128), (176, 134, 84)
STONE, STONE_D = (176, 176, 168), (132, 132, 130)
BRICK, BRICK_D, BRASS = (150, 70, 56), (112, 50, 44), (214, 170, 80)
SOOT, TAR, CHROME, CHROME_D = (62, 62, 72), (60, 62, 70), (176, 180, 188), (122, 128, 140)
MINT_D, MINT_DD, CREAM = (168, 220, 200), (118, 176, 160), (244, 236, 208)
REND, REND_D, CEDAR, ANTH, GLASS = (240, 240, 236), (200, 204, 202), (150, 118, 92), (52, 56, 64), (150, 190, 214)
PEARL, PEARL_D, PEARL_DD = (244, 240, 248), (206, 204, 222), (152, 156, 190)
LEAF, LEAF_D, LEAF_L = (86, 140, 62), (54, 100, 52), (138, 184, 76)
RIB, RIB2 = (214, 66, 70), (96, 140, 220)
LED = glow((220, 236, 255))
CYAN = glow((120, 236, 250))
MINT = glow((150, 255, 200))
GAS = glow((214, 255, 190))
PINK = glow((255, 96, 150))
NET = (126, 154, 142)                                          # grey-green: it must not shout over the house


def line(a, x0, y0, x1, y1, c, thick=1):
    n = max(abs(x1 - x0), abs(y1 - y0), 1)
    for i in range(n + 1):
        x, y = round(x0 + (x1 - x0) * i / n), round(y0 + (y1 - y0) * i / n)
        a.rect(x, y, x, y + thick - 1, c)
    return a


def oval(a, cx, cy, rx, ry, c):
    for y in range(a.h):
        for x in range(a.w):
            if ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2 <= 1:
                a.rect(x, y, x, y, c)
    return a


def wheel(a, cx, cy, r, rim, hub, turn=0, fill=None):
    """spokes: upright and level, or slanting"""
    a.disc(cx, cy, r, rim)
    if r >= 2.4:
        a.disc(cx, cy, r - 1.1, fill or (44, 36, 34))
    k = int(r - .8)
    for i in range(-k, k + 1):
        if turn:
            if abs(i) <= k * .75:
                a.rect(cx + i, cy + i, cx + i, cy + i, rim).rect(cx + i, cy - i, cx + i, cy - i, rim)
        else:
            a.rect(cx + i, cy, cx + i, cy, rim).rect(cx, cy + i, cx, cy + i, rim)
    a.rect(cx, cy, cx, cy, hub)
    return a


def mate(a, x, foot, f=0):
    """one of the small ones, his feet on row foot; what is drawn after him is in front of him"""
    return a.put(painter(f), x, foot - 14)


# ---- CART

# 17th: a sledge of logs, a yellow strap round them
a = Drawing(30, 13)
line(a, 1, 11, 24, 11, WDD, 2)
line(a, 24, 11, 28, 7, WDD, 2)
a.rect(27, 6, 28, 6, WD).rect(5, 9, 6, 10, WD).rect(19, 9, 20, 10, WD).rect(2, 9, 23, 9, WD)


def log(a, x0, x1, y):
    a.rect(x0, y, x1, y + 2, BARK).rect(x0, y, x1, y, (146, 108, 70)).rect(x0, y + 2, x1, y + 2, WDD)
    a.rect(x1 - 1, y, x1 + 1, y + 2, END).rect(x1, y + 1, x1, y + 1, END_D)


log(a, 1, 10, 6)
log(a, 12, 22, 6)
log(a, 4, 18, 3)
log(a, 8, 14, 0)
a.rect(9, 0, 10, 8, YEL).rect(9, 8, 10, 8, YEL_D)
line(a, 28, 8, 29, 12, STRAW)
piece("CART", 0, a)

# 18th: a wheelbarrow of dressed stone
a = Drawing(28, 16)
line(a, 0, 6, 9, 9, WD, 2)
a.rect(0, 6, 2, 7, WDD)
for y in range(7, 12):
    a.rect(6 + (y - 7), y, 20 - (y - 7) // 2, y, WD)
a.rect(10, 8, 10, 11, WDD).rect(14, 8, 14, 11, WDD)
a.rect(5, 6, 21, 6, YEL).rect(5, 7, 21, 7, WDD)
for x, y, w in ((7, 3, 5), (13, 3, 4), (18, 3, 3), (9, 0, 4), (14, 0, 5)):
    a.rect(x, y, x + w - 1, y + 2, STONE).rect(x, y + 2, x + w - 1, y + 2, STONE_D).rect(x + w - 1, y, x + w - 1, y + 2, STONE_D)
a.rect(9, 12, 10, 15, WDD).rect(8, 15, 11, 15, WDD)
line(a, 17, 10, 23, 12, WDD)
wheel(a, 23, 12, 3.8, WDD, BRASS, fill=(196, 150, 96))
piece("CART", 1, a)


# 19th: a small steam crane; the bricks go up and down
def crane(up):
    a = Drawing(40, 20)
    a.rect(1, 14, 27, 15, IRON).rect(1, 15, 27, 15, YEL)
    a.rect(1, 10, 3, 13, SOOT)                                  # the counterweight
    a.rect(5, 6, 12, 13, (46, 92, 78)).rect(5, 6, 6, 13, (78, 132, 112)).rect(6, 5, 11, 5, BRASS)
    a.rect(5, 8, 12, 8, BRASS).rect(5, 12, 12, 12, BRASS).rect(8, 10, 9, 11, GAS if up else BRASS)
    a.rect(7, 1, 9, 4, BLACK).rect(6, 0, 10, 0, BRASS)
    a.rect(14, 9, 18, 13, BRICK).rect(14, 8, 19, 8, BRICK_D).rect(16, 10, 17, 11, BRASS)
    line(a, 18, 11, 33, 0, IRON, 2)
    line(a, 21, 13, 34, 2, IRON)
    for x, y in ((23, 9), (26, 7), (29, 5), (32, 3)):
        a.rect(x, y, x, y + 1, IRON)
    a.rect(32, 0, 35, 2, BRASS).rect(33, 1, 34, 1, IRON)
    y = 6 if up else 10
    line(a, 35, 2, 35, y - 1, STONE_D)
    line(a, 35, y - 1, 32, y + 1, STONE_D)
    line(a, 35, y - 1, 38, y + 1, STONE_D)
    for j in range(2):
        a.rect(31, y + 1 + j * 2, 39, y + 1 + j * 2, BRICK).rect(31, y + 2 + j * 2, 39, y + 2 + j * 2, BRICK_D)
        a.rect(33 + j * 2, y + 1 + j * 2, 33 + j * 2, y + 1 + j * 2, BRICK_D)
    a.rect(31, y + 5, 39, y + 5, WD)
    for x in (6, 14, 23):
        wheel(a, x, 17, 2.6, SOOT, BRASS, turn=0)
    return a.mark(steam=(8, 0))


piece("CART", 2, crane(False), crane(True), every=1400)


# 20th: a cement mixer, the drum turns
def mixer(f):
    a = Drawing(41, 20)
    a.rect(2, 14, 36, 15, CHROME_D)
    cx, cy, co, si = 15, 7.6, math.cos(.26), math.sin(.26)
    for y in range(0, 15):
        for x in range(0, 29):
            u = (x - cx) * co + (y - cy) * si                   # along the drum, its mouth up to the left
            v = -(x - cx) * si + (y - cy) * co
            r = 6.4 * math.sqrt(max(0, 1 - (u / 13.0) ** 2)) if -11.5 <= u <= 12 else -1
            if abs(v) <= r:
                band = int(u + v * .9 - f * 3) % 9 < 3
                dark = v > r * .4
                c = (YEL_D if dark else YEL) if band else (MINT_DD if dark else CREAM if v > -r * .5 else WHITE)
                a.rect(x, y, x, y, c)
    a.rect(2, 2, 4, 6, CHROME_D).rect(3, 3, 3, 5, TAR)          # the mouth
    line(a, 3, 7, 0, 12, CHROME, 2)                             # the chute
    a.rect(8, 12, 11, 13, CHROME_D).rect(21, 12, 24, 13, CHROME_D)
    a.rect(27, 5, 35, 15, MINT_D).rect(28, 4, 34, 4, MINT_D).rect(27, 13, 35, 15, MINT_DD)
    a.rect(36, 10, 38, 15, MINT_D).rect(39, 11, 39, 14, MINT_D).rect(36, 13, 39, 15, MINT_DD)
    a.rect(29, 6, 34, 9, CAR_GLASS).rect(29, 6, 30, 7, GLASS).rect(31, 3, 32, 3, YEL)
    a.rect(39, 11, 39, 12, LAMPLIGHT).rect(36, 16, 40, 16, CHROME).rect(27, 11, 38, 11, CHROME)
    for x in (7, 15, 33):
        a.disc(x, 16.4, 3.4, TAR).disc(x, 16.4, 1.7, CHROME)
        a.rect(x + (f == 1) - (f == 2), 16 - (f == 0), x + (f == 1) - (f == 2), 16 - (f == 0), TAR)
    return a


piece("CART", 3, mixer(0), mixer(1), mixer(2), every=220)


# 21st: a wall printer on a rail; the wall goes up a row at a time
def printer(k):
    a = Drawing(40, 20)
    a.rect(0, 18, 39, 18, CHROME).rect(0, 19, 39, 19, ANTH)
    for x in range(1, 40, 5):
        a.rect(x, 19, x + 1, 19, CHROME_D)
    rows, done, back = 3 + k // 2 * 2, k % 2, k // 2 % 2        # the wall; this row half or whole; which way it prints
    x0, x1 = 12, 38
    half = (x0 + x1) // 2
    for j in range(rows):
        top = j == rows - 1
        xa, xb = (x0, x1) if not top or done else ((half, x1) if back else (x0, half))
        for x in range(xa, xb + 1):
            if 3 <= j and 27 <= x <= 32:                         # the window it leaves open
                continue
            a.rect(x, 17 - j, x, 17 - j, REND if j % 2 else REND_D)
    head = (x0 if back else x1) if done else half
    arm = 17 - rows - 3
    a.rect(4, 2, 6, 14, CHROME).rect(6, 2, 6, 14, CHROME_D).rect(4, 1, 6, 1, LED)
    a.rect(3, arm, head + 1, arm + 1, ANTH).rect(3, arm - 1, 7, arm + 2, YEL)
    a.rect(head - 1, arm, head + 1, arm + 1, CHROME).rect(head, arm + 2, head, arm + 2, ANTH).rect(head, arm + 3, head, arm + 3, LED)
    a.rect(1, 14, 9, 16, REND).rect(1, 15, 9, 15, YEL).rect(2, 17, 3, 17, ANTH).rect(7, 17, 8, 17, ANTH)
    return a


piece("CART", 4, *[printer(k) for k in range(8)], every=450)


# 22nd: two drones, a block of pearl under each
def drone(a, x, y):
    for rx in (x + 2, x + 13):                                  # two rings that hold it up
        a.rect(rx - 2, y, rx + 2, y, CYAN).rect(rx, y + 1, rx, y + 1, PEARL_DD)
    oval(a, x + 7.5, y + 3.4, 7.6, 2.2, PEARL)
    a.rect(x + 2, y + 4, x + 13, y + 4, YEL).rect(x + 4, y + 5, x + 11, y + 5, PEARL_DD).rect(x + 7, y + 3, x + 8, y + 3, MINT)
    a.rect(x + 4, y + 6, x + 4, y + 7, MINT).rect(x + 11, y + 6, x + 11, y + 7, MINT)
    a.rect(x + 3, y + 8, x + 12, y + 11, PEARL_D).rect(x + 4, y + 8, x + 11, y + 8, PEARL).rect(x + 3, y + 11, x + 12, y + 11, PEARL_DD)
    a.rect(x + 5, y + 10, x + 10, y + 10, MINT)


fr = []
for f in (0, 1):
    a = Drawing(38, 20)
    drone(a, 1, f)
    drone(a, 21, 5 - f)
    fr.append(a)
piece("CART", 5, *fr, every=700)


# ---- PASSER

# 17th: a handcart, and one of them between its shafts
def handcart(f):
    a = Drawing(40, 21)
    mate(a, 28, 20 - f, f)
    a.rect(2, 12, 23, 13, WD).rect(2, 13, 23, 13, WDD).rect(2, 9, 3, 11, WDD).rect(22, 9, 23, 11, WDD)
    line(a, 23, 13, 28, 16 - f, WD)
    a.rect(4, 6, 9, 11, (146, 102, 64)).rect(4, 7, 9, 7, IRON).rect(4, 10, 9, 10, IRON).rect(5, 5, 8, 5, END_D)          # a cask
    a.rect(10, 8, 17, 11, STRAW_DARK).rect(11, 6, 15, 7, STRAW).rect(12, 5, 14, 5, STRAW).rect(12, 4, 13, 4, WDD)         # a sack
    a.rect(17, 7, 21, 11, (190, 168, 134)).rect(17, 9, 21, 9, BARK)
    a.rect(0, 12, 1, 12, IRON).rect(0, 13, 1, 15, (170, 110, 80))                                                        # the pot
    line(a, 19, 6, 19, 0, WD)                                   # a lantern on a stick, for the way home
    a.rect(19, 0, 23, 0, WD).rect(21, 1, 24, 1, IRON).rect(21, 2, 24, 4, LAMPLIGHT).rect(21, 5, 24, 5, IRON)
    wheel(a, 12, 15, 5.4, WDD, END, turn=f)
    return a


piece("PASSER", 0, handcart(0), handcart(1), every=350)


# 18th: the mail coach
def horse(f, coat, dark, mane):
    a = Drawing(17, 22)
    a.rect(4, 11, 14, 15, coat).rect(3, 12, 3, 14, coat).rect(4, 15, 14, 15, dark)
    for i in range(5):
        a.rect(11 + i // 2, 10 - i, 14 + i // 2, 10 - i, coat)
    a.rect(13, 5, 16, 7, coat).rect(15, 8, 16, 9, coat).rect(16, 9, 16, 9, dark).rect(13, 3, 13, 4, dark).rect(15, 6, 15, 6, BLACK)
    for i in range(6):
        a.rect(10 + i // 2, 10 - i, 11 + i // 2, 10 - i, mane)
    a.rect(1, 11, 3, 12, mane).rect(0, 13, 1, 17, mane).rect(6, 11, 7, 15, BLACK)
    for x, lean in ((4, -1), (7, 1), (11, -1), (14, 1)):
        x1 = x + (lean if f else 0)
        line(a, x, 16, x1, 20, dark if lean < 0 else coat)
        a.rect(x1, 21, x1, 21, BLACK)
    return a


def coach(f):
    a = Drawing(44, 22)
    HORSE, HORSE_D, MANE = (150, 102, 66), (118, 78, 52), (58, 40, 34)
    body, trim = (50, 92, 76), BRASS
    a.rect(2, 7, 17, 15, body).rect(1, 9, 1, 13, body).rect(3, 16, 16, 16, body).rect(1, 6, 18, 6, BLACK)
    a.rect(4, 8, 7, 11, LAMPLIGHT).rect(10, 8, 13, 11, LAMPLIGHT).rect(2, 13, 17, 13, trim)
    a.rect(3, 3, 9, 5, BARK).rect(3, 4, 9, 4, BRASS).rect(10, 4, 14, 5, (170, 80, 62)).rect(5, 2, 8, 2, WD)        # trunks
    mate(a, 17, 14, f)
    a.rect(17, 12, 27, 13, BLACK).rect(18, 14, 24, 15, body)
    for x, y in ((14, 7), (25, 8)):                             # two lamps: at his back and before his feet
        a.rect(x, y - 1, x + 2, y - 1, BRASS).rect(x, y, x + 2, y + 2, LAMPLIGHT).rect(x, y + 3, x + 2, y + 3, BRASS)
    line(a, 25, 14, 31, 13, WDD)
    a.put(horse(f, HORSE, HORSE_D, MANE), 27, 0)
    wheel(a, 6, 17, 4.4, (170, 54, 46), BRASS, turn=f)
    wheel(a, 21, 18, 3.4, (170, 54, 46), BRASS, turn=f)
    return a


piece("PASSER", 1, coach(0), coach(1), every=300)


# 19th: the steam train
def train(f):
    a = Drawing(44, 22)
    GREEN, GREEN_L = (40, 78, 66), (74, 122, 104)
    # the carriage
    a.rect(0, 7, 15, 17, BRICK).rect(0, 6, 15, 6, SOOT).rect(1, 5, 14, 5, SOOT).rect(0, 15, 15, 17, BRICK_D).rect(0, 14, 15, 14, BRASS)
    for x in (2, 7, 12):
        a.rect(x, 8, x + 2, 12, LAMPLIGHT)
    a.rect(16, 16, 18, 16, SOOT)
    # the engine: cab, boiler, chimney
    a.rect(19, 6, 27, 17, BRICK).rect(18, 4, 28, 5, SOOT).rect(21, 7, 25, 11, LAMPLIGHT).rect(19, 14, 27, 14, BRASS)
    a.rect(28, 10, 40, 16, GREEN).rect(28, 10, 40, 11, GREEN_L)
    for x in (30, 35, 39):
        a.rect(x, 10, x, 16, BRASS)
    a.rect(31, 8, 34, 9, BRASS).rect(32, 7, 33, 7, BRASS)
    a.rect(36, 4, 38, 9, BLACK).rect(35, 2, 39, 3, BLACK).rect(35, 3, 39, 3, BRASS)
    a.rect(41, 11, 41, 15, SOOT).rect(42, 11, 43, 12, GAS)
    a.rect(19, 17, 41, 17, BLACK)
    for i in range(4):
        a.rect(40, 17 + i, 40 + i, 17 + i, SOOT if i % 2 else IRON)
    for x in (3, 11):
        wheel(a, x, 19, 2.3, SOOT, BRASS, turn=f)
    for x in (22, 29, 36):
        wheel(a, x, 19, 2.6, (170, 54, 46), BRASS, turn=f)
    a.rect(22 + f * 2 - 1, 19 + f - 1, 36 + f * 2 - 1, 19 + f - 1, CHROME)
    return a.mark(steam=(37, 1))


piece("PASSER", 2, train(0), train(1), every=200)


# 20th: a car with fins, the top down
def fins(f):
    a = Drawing(44, 19)
    PINKP, PINKP_D = (240, 156, 186), (196, 112, 150)
    mate(a, 17, 12, f)
    # body: one long low slab, its corners rounded
    a.rect(2, 10, 40, 15, PINKP).rect(3, 9, 16, 9, PINKP).rect(28, 9, 39, 9, PINKP).rect(41, 11, 42, 15, PINKP).rect(2, 14, 41, 15, PINKP_D)
    for i in range(6):                                          # the fin
        a.rect(2, 9 - i, 3 + (5 - i) * 2, 9 - i, PINKP)
    a.rect(1, 3, 2, 6, glow((255, 66, 52))).rect(1, 9, 1, 14, CHROME_D)
    a.rect(4, 11, 39, 11, CHROME).rect(4, 12, 20, 12, CREAM)
    a.rect(15, 9, 29, 9, CHROME).rect(16, 10, 28, 10, PINKP_D)
    line(a, 31, 8, 29, 3, CHROME)
    a.rect(29, 4, 29, 4, GLASS).rect(29, 5, 30, 7, GLASS)
    a.rect(40, 9, 43, 9, CHROME).rect(41, 10, 43, 12, LAMPLIGHT).rect(41, 15, 43, 16, CHROME).rect(0, 15, 3, 16, CHROME)
    for x in (10, 34):
        a.disc(x, 15.5, 3.4, TAR).disc(x, 15.5, 2.2, WHITE).disc(x, 15.5, 1, CHROME_D)
        a.rect(x + f, 14 + f, x + f, 14 + f, CHROME_D)
    return a


piece("PASSER", 3, fins(0), fins(1), every=300)


# 21st: two delivery robots, one behind the other
def robot(a, x, y, f, parcel):
    a.rect(x + 1, y, x + 12, y, REND).rect(x, y + 1, x + 13, y + 7, REND).rect(x, y + 6, x + 13, y + 7, REND_D)
    a.rect(x + 1, y + 2, x + 8, y + 2, REND_D).rect(x + 9, y + 2, x + 13, y + 5, ANTH)
    a.rect(x + 10, y + 3, x + 10, y + 3, CYAN).rect(x + 12, y + 3, x + 12, y + 3, CYAN)
    a.rect(x + 1, y + 8, x + 12, y + 8, ANTH).rect(x, y + 5, x + 8, y + 5, LED)         # by night all one sees of it is this strip and its eyes
    for i, wx in enumerate((x + 2, x + 7, x + 11)):
        a.disc(wx, y + 9.4, 1.6, BLACK)
        a.rect(wx, y + 9 + (f + i) % 2, wx, y + 9 + (f + i) % 2, CHROME)
    line(a, x + 2, y - 6, x + 2, y - 1, CHROME_D)
    a.rect(x + 2, y - 8, x + 2, y - 8, LED if f else CYAN).rect(x + 1, y - 7, x + 3, y - 7, LED if f else CYAN)
    if parcel:
        a.rect(x + 4, y - 4, x + 10, y - 1, (190, 150, 100)).rect(x + 7, y - 4, x + 7, y - 1, (226, 196, 140))


fr = []
for f in (0, 1):
    a = Drawing(34, 19)
    robot(a, 1, 8 - f, f, True)
    robot(a, 19, 7 + f, 1 - f, False)
    fr.append(a)
piece("PASSER", 4, *fr, every=400)


# 22nd: a leaf of pearl that hovers, one of them under its glass
def skiff(f):
    a = Drawing(44, 22)
    mate(a, 21, 17 - f, f)
    for t in range(0, 61):                                      # the rim of the glass, a round bow
        u = math.pi * t / 60
        x, y = round(25.5 - 9.5 * math.cos(u)), round(14.5 - f - 12.5 * math.sin(u))
        a.rect(x, y, x, y, CYAN)
    a.rect(20, 3 - f, 21, 3 - f, LED).rect(19, 4 - f, 19, 5 - f, LED)
    for x in range(3, 44):                                      # the hull: a long curve, its tail up
        u = (x - 25) / 19.0
        top = 14 - (3 if x < 8 else 0) * (8 - x) // 2 - f
        deep = 5.2 * math.sqrt(max(0, 1 - u * u))
        if x < 8:
            top, deep = 13 - (8 - x) * 1 - f, 2.5
        y0, y1 = int(top), int(round(top + deep))
        a.rect(x, y0, x, y1, PEARL)
        if y1 - y0 >= 2:
            a.rect(x, y1 - 1, x, y1, PEARL_D).rect(x, y1, x, y1, PEARL_DD)
    a.rect(14, 16 - f, 38, 16 - f, MINT)
    for x, y, r in ((9, 11, 2.4), (13, 12, 1.9), (5, 8, 1.4)):
        a.disc(x, y - f, r, LEAF).disc(x - .5, y - 1 - f, r - 1, LEAF_L)
    a.rect(18, 20, 33, 20, CYAN if f else MINT).rect(22, 21, 29, 21, MINT if f else CYAN)
    for i, (x, y) in enumerate(((1, 9), (0, 15), (6, 18))):
        if (i + f) % 2:
            a.rect(x, y, x, y, MINT)
    return a


piece("PASSER", 5, skiff(0), skiff(1), every=600)


# ---- SCAFFOLD: 60 wide, centred on the house. The crew stand 13 rows up, at columns 15 and 44.

def deck(h):
    return h - 13


def ladder(a, x, top, bottom, rail, rung):
    a.rect(x, top, x, bottom, rail).rect(x + 4, top, x + 4, bottom, rail)
    for y in range(bottom - 2, top, -3):
        a.rect(x + 1, y, x + 3, y, rung)


# 17th: poles crossed in pairs and lashed with rope, a deck of split logs
a = Drawing(60, 28)
d = deck(28)
for x0, x1 in ((0, 14), (22, 6), (37, 53), (59, 45)):
    line(a, x0, 27, x1, 1, BARK)
    line(a, x0 + 1, 27, x1 + 1, 1, WDD)
for x0, x1 in ((0, 22), (37, 59)):
    a.rect(x0, d, x1, d, END_D).rect(x0 + 1, d + 1, x1 - 1, d + 1, WDD)
for x in (10, 49):
    a.rect(x - 1, 7, x + 2, 8, STRAW).rect(x, 9, x + 1, 9, STRAW_DARK)
for x in (7, 15, 44, 52):
    a.rect(x, d, x + 1, d + 1, STRAW)
ladder(a, 18, d, 27, BARK, END_D)
piece("SCAFFOLD", 0, a)

# 18th: squared timber, braced, planks
a = Drawing(60, 32)
d = deck(32)
for x in (2, 20, 39, 56):
    a.rect(x, d - 9 if x in (2, 56) else d, x + 1, 31, WD).rect(x + 1, d - 9 if x in (2, 56) else d, x + 1, 31, WDD)
for x0, x1 in ((0, 23), (37, 59)):
    a.rect(x0, d, x1, d, END).rect(x0, d + 1, x1, d + 1, WDD)
a.rect(2, d - 9, 9, d - 8, WD).rect(50, d - 9, 57, d - 8, WD)
for x0, x1 in ((3, 19), (55, 40)):
    line(a, x0, d + 2, x1, 30, WD)
line(a, 3, d - 1, 9, d - 7, WD)
line(a, 55, d - 1, 50, d - 7, WD)
ladder(a, 9, d, 31, WD, END)
piece("SCAFFOLD", 1, a)

# 19th: two lifts of timber and a hoist with a load of bricks
a = Drawing(60, 40)
d = deck(40)
for x in (3, 18, 40, 52):
    top = 6 if x in (3, 52) else d
    a.rect(x, top, x + 1, 39, WD).rect(x + 1, top, x + 1, 39, WDD)
for x0, x1 in ((0, 22), (37, 55)):
    a.rect(x0, d, x1, d, END).rect(x0, d + 1, x1, d + 1, WDD)
    a.rect(x0, d - 14, x0 + 12 if x0 == 0 else x1, d - 14, END) if x0 == 0 else a.rect(43, d - 14, x1, d - 14, END)
a.rect(0, d - 13, 12, d - 13, WDD).rect(43, d - 13, 55, d - 13, WDD)
for x0, x1 in ((4, 18), (51, 41)):
    line(a, x0, d + 2, x1, 38, WD)
    line(a, x0, d - 12, x0 + (9 if x0 < 30 else -8), d - 1, WD)
a.rect(3, d + 1, 4, d + 1, BRASS).rect(52, d + 1, 53, d + 1, BRASS)
a.rect(51, 0, 52, 7, WD).rect(44, 1, 59, 2, IRON)               # the hoist
line(a, 52, 8, 56, 2, IRON)
a.disc(58, 3, 1.4, BRASS)
line(a, 58, 4, 58, 17, STRAW_DARK)
a.rect(56, 18, 59, 18, IRON).rect(55, 19, 59, 20, BRICK).rect(55, 21, 59, 22, BRICK_D).rect(55, 23, 59, 23, WD)
piece("SCAFFOLD", 2, a)

# 20th: steel tube, crossed braces, yellow toe boards
a = Drawing(60, 30)
d = deck(30)
for x in (1, 19, 40, 58):
    a.rect(x, 2 if x in (1, 58) else d - 6, x, 29, CHROME)
    a.rect(x - 1, 29, x + 1, 29, TAR)
for x0, x1 in ((1, 19), (40, 58)):
    line(a, x0 + 1, d + 2, x1 - 1, 28, CHROME_D)
    line(a, x1 - 1, d + 2, x0 + 1, 28, CHROME_D)
    a.rect(x0, d - 6, x1, d - 6, CHROME)
    a.rect(x0 - 1, d, x1 + 1, d, CHROME_D).rect(x0 - 1, d - 1, x1 + 1, d - 1, YEL)
    for x in (x0, x1):
        a.rect(x, d - 6, x, d - 6, TAR).rect(x, d + 2, x, d + 2, TAR)
for x in (1, 58):
    a.rect(x, 2, x, 2, YEL)
ladder(a, 8, d, 29, CHROME, CHROME)
piece("SCAFFOLD", 3, a)

# 21st: tube, a thin net on the two ends, every other column open: the new house shows through
a = Drawing(60, 40)
d = deck(40)
for x0, x1 in ((0, 9), (50, 59)):
    for x in range(x0 + (2 if x0 == 0 else 3), x1 - (1 if x0 == 0 else 0), 2):
        a.rect(x, 4, x, 35, NET)
    for y in (3, 15, 27):
        a.rect(x0, y, x1, y, CHROME)
for x in (0, 9, 20, 39, 50, 59):
    a.rect(x, d if x in (20, 39) else 1, x, 39, CHROME)
    a.rect(x, 1 if x not in (20, 39) else d, x, 1 if x not in (20, 39) else d, YEL)
for x0, x1 in ((0, 22), (37, 59)):
    a.rect(x0, d, x1, d, CHROME_D).rect(x0, d - 1, x1, d - 1, YEL)
line(a, 10, d + 2, 19, 38, CHROME_D)
line(a, 49, d + 2, 40, 38, CHROME_D)
piece("SCAFFOLD", 4, a)

# 22nd: a frame of light, two arches and plates that hang in it
a = Drawing(60, 41)
d = deck(41)
for x0, sign in ((2, 1), (57, -1)):
    for y in range(12, 41):
        a.rect(x0, y, x0, y, CYAN)
    for t in range(0, 41):                                      # the bow at the top, curving in
        u = math.pi / 2 * t / 40
        x, y = round(x0 + sign * 17 * (1 - math.cos(u))), round(12 - 11 * math.sin(u))
        a.rect(x, y, x, y, CYAN)
    a.disc(x0 + sign * 17, 1.6, 1.6, MINT)
    a.rect(x0 - 2, 40, x0 + 2, 40, PEARL_D).rect(x0 - 1, 39, x0 + 1, 39, PEARL)
for x0 in (6, 37):
    a.rect(x0, d, x0 + 16, d, MINT).rect(x0 + 2, d + 1, x0 + 14, d + 1, PEARL_D).rect(x0 + 6, d + 3, x0 + 10, d + 3, CYAN)
for x in (4, 55):
    a.rect(x - 1, d, x, d, MINT)
for x, y in ((2, 16), (57, 16), (2, 30), (57, 30)):
    a.rect(x - 1, y - 1, x + 1, y + 1, PEARL).rect(x, y, x, y, MINT)
piece("SCAFFOLD", 5, a)


# ---- BOUGH: what they put on the ridge when it is done, at most 9 x 9

LEAF_L = snowy((138, 184, 77))

def tree(a, rows, lit=True):
    """half widths, from the top; lit on the left"""
    cx = a.w // 2
    for y, w in enumerate(rows):
        a.rect(cx - w, y, cx + w, y, LEAF)
        if w and lit:
            a.rect(cx - w, y, cx - w // 2 - 1, y, LEAF_L).rect(cx + w, y, cx + w, y, LEAF_D)
    return a


# 17th: the bare tip of a fir, tied to a stick with straw
a = Drawing(7, 9)
tree(a, (0, 1, 0, 2, 1, 3))
a.rect(3, 6, 3, 8, WD).rect(2, 6, 4, 6, STRAW).rect(4, 7, 5, 7, STRAW_DARK)
piece("BOUGH", 0, a.sway(1).snow(1))

# 18th: a bushy one, two ribbons flying
a = Drawing(9, 9)
tree(a, (0, 1, 2, 1, 3, 4))
a.rect(4, 6, 4, 8, WD).rect(3, 6, 5, 6, RIB)
for x, y in ((6, 6), (7, 7), (8, 7)):
    a.rect(x, y, x, y, RIB)
for x, y in ((2, 7), (1, 7), (0, 8)):
    a.rect(x, y, x, y, WHITE)
piece("BOUGH", 1, a.sway(1).snow(1))

# 19th: a wreath on a stick
a = Drawing(9, 9)
a.rows(0, 0, ("..lllgg..",
              ".lllgggg.",
              "lll...ggg",
              "lg.....gd",
              "gg.....gd",
              ".ggg.ggd.",
              "..ggggd..",
              "..rrwbb..",
              ".r..w..b."), {"l": LEAF_L, "g": LEAF, "d": LEAF_D, "r": RIB, "b": RIB2, "w": WD})
a.rect(2, 1, 2, 1, IVORY).rect(7, 3, 7, 3, IVORY)
piece("BOUGH", 2, a.sway(1).snow(1))

# 20th: a little tree hung with bulbs, a star on it
a = Drawing(9, 9)
tree(a, (0, 0, 1, 2, 1, 2, 3, 4), lit=False)
a.rect(3, 0, 5, 0, YEL).rect(4, 1, 4, 1, YEL).rect(4, 8, 4, 8, WDD)
for x, y, c in ((3, 3, PINK), (5, 4, CYAN), (3, 5, LAMPLIGHT), (6, 6, PINK), (2, 7, CYAN), (5, 7, LAMPLIGHT)):
    a.rect(x, y, x, y, c)
piece("BOUGH", 3, a.sway(1).snow(1))

# 21st: a young tree in a tub, to plant afterwards
a = Drawing(9, 9)
a.rows(0, 0, ("..llgg...",
              ".llllggg.",
              "llllgggdd",
              ".llggggd.",
              "..ggwdd..",
              "....w....",
              ".eeeeeee.",
              "..ccccc..",
              "..ccccc.."), {"l": LEAF_L, "g": LEAF, "d": LEAF_D, "w": WD, "e": REND, "c": CEDAR})
piece("BOUGH", 4, a.sway(1).snow(1))

# 22nd: a ring of leaves that hangs over its own light
fr = []
for f in (0, 1):
    a = Drawing(9, 9)
    a.rows(0, f, ("..lllll..",
                  "llm...mll",
                  "g.......g",
                  "ddm...mdd",
                  "..ddddd.."), {"l": LEAF_L, "g": LEAF, "d": LEAF_D, "m": MINT})
    a.rect(4, 6 + f, 4, 6 + f, CYAN).rect(2, 8, 6, 8, MINT)
    fr.append(a)
piece("BOUGH", 5, *fr, every=700)
