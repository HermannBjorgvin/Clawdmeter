"""GOAL on the pitch in six ages, and the one wooden STAND of 1850. The mouth of every goal is 34 wide between the posts and 22
high or more, so he can stand in it (26 x 19). All goals are symmetrical: the middle of the drawing is the middle of the mouth.
1650 and 1750 two hard hats on the grass, 1850 posts and a rope, 1950 a heavy net on iron stays, 2026 a taut box, 2150 an arch
of light. The nets are drawn here, not by the board. Nets, rope and white paint are in colours that need no sun: they are there at
night, and snow doesn't turn every mesh white. STAND is only there in 1850. SEATS: where the builders' feet are in it, as
(column of their middle, row); their 16 x 15 drawing begins at column - 4 and ends in that row. The two high ones are behind."""
import math

from town_kit import *  # noqa: F403

IN, CLEAR = 34, 22                     # of the mouth: between the posts, under the bar

# ---- 1650, 1750: two hats on the grass, brims out, a few blades before them
a = Drawing(IN + 22, 6)
a.rows(0, 1, HARD_HAT, HAT_KEY)
a.put(Drawing(11, 4).rows(0, 0, HARD_HAT, HAT_KEY).flipped(), a.w - 11, 1)
for x, high in ((0, 2), (1, 1), (4, 1), (9, 1), (10, 3), (11, 2)):
    for px in (x, a.w - 1 - x):
        a.rect(px, 6 - high, px, 5, GRASS[1] if high > 1 else GRASS[0])
a.rect(2, 5, 8, 5, GRASS[0]).rect(a.w - 9, 5, a.w - 3, 5, GRASS[0])
piece('GOAL', (0, 1), a.snow(1))


# ---- 1850: two posts with a knob each, a rope slung between them, guy ropes to pegs
POST_LIGHT, POST, POST_SHADE = (178, 134, 90), (138, 96, 62), (94, 64, 44)
ROPE, ROPE_SHADE = glow((218, 196, 148)), glow((172, 144, 102))          # whitewashed: it is still there at night
W, H = IN + 18, CLEAR + 6
a = Drawing(W, H)
left, right = 6, W - 9                 # of the two posts, 3 wide
for y in range(4, H - 1):              # the guys, behind the posts
    d = round((y - 4) * 6 / (H - 6))
    for x in (left - d, right + 2 + d):
        a.rect(x, y, x, y, ROPE_SHADE)
for x in (0, W - 2):
    a.rect(x, H - 3, x + 1, H - 1, POST_SHADE).rect(x, H - 3, x + 1, H - 3, POST_LIGHT)
for x in (left, right):
    a.rect(x, 2, x, H - 1, POST_LIGHT).rect(x + 1, 2, x + 1, H - 1, POST).rect(x + 2, 2, x + 2, H - 1, POST_SHADE)
    a.rect(x + 1, 0, x + 1, 0, POST_LIGHT).rect(x, 1, x + 2, 1, POST)        # the knob
    a.rect(x, 3, x + 2, 3, ROPE).rect(x, 4, x + 2, 4, ROPE_SHADE).rect(x, 5, x + 2, 5, ROPE)      # lashed
    a.rect(x, H - 4, x + 2, H - 4, IRON).rect(x - 1, H - 1, x + 3, H - 1, POST_SHADE)
for x in range(left + 3, right):
    u = (x - left - 2.5) / (right - left - 3) * 2 - 1
    y = 3 + round(2.4 * (1 - u * u))
    a.rect(x, y, x, y, ROPE if (x // 2) % 2 else ROPE_SHADE)
piece('GOAL', 2, a.snow(1))


# ---- 1950 and 2026: white wood and iron, then white tube
BAR, BAR_SHADE = glow((230, 234, 242)), glow((174, 182, 198))     # floodlit: as white at night as by day
HEMP, HEMP_FAR = glow((160, 140, 108)), glow((134, 116, 92))              # the net of 1950
NYLON, NYLON_FAR = glow((160, 172, 192)), glow((130, 144, 168))           # and of 2026


def line(a, x0, y0, x1, y1, c):
    n = max(abs(x1 - x0), abs(y1 - y0), 1)
    for i in range(n + 1):
        x, y = round(x0 + (x1 - x0) * i / n), round(y0 + (y1 - y0) * i / n)
        a.rect(x, y, x, y, c)
    return a


def frame(a, x, w, h):
    """two posts 2 wide and the bar, from x, on the ground; lit from the left"""
    a.rect(x, 0, x + w - 1, 1, BAR).rect(x + 2, 1, x + w - 3, 1, BAR_SHADE)
    for px in (x, x + w - 2):
        a.rect(px, 0, px, h - 1, BAR).rect(px + 1, 1, px + 1, h - 1, BAR_SHADE)
    return a


# 1950: the net is heavy and hangs, iron stays hold it up from the sides
W, H = IN + 4 + 12, CLEAR + 2
x = 6
a = Drawing(W, H)
inner, outer = x + 2, x + IN + 1       # the mouth, both ends
for side, s in ((inner, 1), (outer, -1)):                 # side nets: from the front corners to the back of the net
    for y0, y1 in ((2, 6), (8, 11), (14, 16), (19, 20)):
        line(a, side, y0, side + 4 * s, y1, HEMP)


def sag(px, row, deep):
    u = (px - inner - 4) / (IN - 9) * 2 - 1
    return row + round(deep * (1 - u * u))


for row, deep in ((6, 2), (11, 2), (16, 1)):              # the meshes that run across hang
    for px in range(inner + 4, outer - 3):
        a.rect(px, sag(px, row, deep), px, sag(px, row, deep), HEMP if row == 6 else HEMP_FAR)
for px in range(inner + 4, outer - 3, 5):                 # and those that run down
    a.rect(px, sag(px, 6, 2), px, H - 3, HEMP_FAR)
a.rect(outer - 4, 6, outer - 4, H - 3, HEMP_FAR)
for px in range(inner + 6, outer - 3, 5):                 # from the bar back to the net
    a.rect(px, 2, px, sag(px, 6, 2) - 1, HEMP)
a.rect(inner + 4, H - 2, outer - 4, H - 2, IRON)          # the bar on the ground, at the back
frame(a, x, IN + 4, H)
for x0, x1 in ((x - 1, 0), (x + IN + 4, W - 1)):          # the stays
    line(a, x0, 1, x1, H - 2, STEEL)
    a.rect(x1, H - 2, x1, H - 1, STEEL_DARK).rect(x1 - (x1 > 0), H - 1, x1 + (x1 == 0), H - 1, STEEL_DARK)
piece('GOAL', 3, a.snow(1))

# 2026: a box of thin tube, the net pulled tight, a strip of light under the bar
LED_BAR = glow((220, 236, 255), AT_NIGHT)
W, H = IN + 4, CLEAR + 2
a = Drawing(W, H)
bl, br, bt, bb = 6, W - 7, 6, H - 4                       # the back of the box
for y in range(bt, bb + 1):                                # diamonds, the same to the left and to the right of the middle
    for x in range(bl, br + 1):
        u = min(x - bl, br - x)
        if (u + y - bt) % 6 == 0 or (u - y + bt) % 6 == 0:
            a.rect(x, y, x, y, NYLON_FAR)
a.rect(bl, bt, br, bt, NYLON).rect(bl, bb, br, bb, NYLON).rect(bl, bt, bl, bb, NYLON).rect(br, bt, br, bb, NYLON)
for px, cx in ((2, bl), (W - 3, br)):                     # the sides, seen aslant
    line(a, px, 2, cx, bt, NYLON)
    line(a, px, H - 1, cx, bb, NYLON)
    line(a, px, (2 + H - 1) // 2, cx, (bt + bb) // 2, NYLON_FAR)
frame(a, 0, W, H)
a.rect(2, 2, W - 3, 2, LED_BAR)
FOOT = (52, 56, 64)
a.rect(0, H - 2, 2, H - 1, FOOT).rect(W - 3, H - 2, W - 1, H - 1, FOOT)
piece('GOAL', 4, a.snow(1))

# ---- 2150: an arch of light out of two seeds in the ground. No corners, nothing behind it that hides anything
CORE, CYAN_EDGE, CYAN_DOT, SPARK = glow((196, 255, 232)), glow((34, 184, 214)), glow((70, 204, 224)), glow((255, 255, 255))
PEARL, PEARL_SHADE = (244, 240, 248), (184, 182, 206)
W, H, R = IN + 10, CLEAR + 5, 9
x0, x1 = 4, W - 5                                          # the bright thread; the edge of it lies inward
path = [(x0, y) for y in range(H - 3, R - 1, -1)]
for k in range(1, 60):
    t = math.pi / 2 * k / 59
    p = (round(x0 + R - R * math.cos(t)), round(R - R * math.sin(t)))
    if p != path[-1]:
        path.append(p)
path += [(px, 0) for px in range(x0 + R + 1, (W + 1) // 2)]
frames = []
for f in range(4):
    a = Drawing(W, H)
    bl, br, bt, bb = x0 + 6, x1 - 6, 6, H - 6               # the back of the net, farther off: broken threads
    for px in range(bl, br + 1):
        if (px - bl) % 4 < 2:
            a.rect(px, bt, px, bt, CYAN_DOT).rect(px, bb, px, bb, CYAN_DOT)
    for y in range(bt, bb + 1):
        if (y - bt) % 4 != 3:
            a.rect(bl, y, bl, y, CYAN_DOT).rect(br, y, br, y, CYAN_DOT)
    for k in range(1, 5):                                  # and from the corners of the mouth back to it
        for px, s in ((x0 + 1, 1), (x1 - 1, -1)):
            a.rect(px + k * s, 2 + k, px + k * s, 2 + k, CYAN_DOT).rect(px + k * s, H - 1 - k, px + k * s, H - 1 - k, CYAN_DOT)
    for y in range(bt + 4, bb - 1, 4):
        for px in range(bl + 4, br - 1, 4):
            a.rect(px, y, px, y, CYAN_DOT)
    for i, (px, py) in enumerate(path):
        for qx, s in ((px, 1), (W - 1 - px, -1)):
            if py < R:
                a.rect(qx, py + 1, qx, py + 1, CYAN_EDGE)
            if py > 0:
                a.rect(qx + s, py, qx + s, py, CYAN_EDGE)
    for i, (px, py) in enumerate(path):
        bright = (i - f * 4) % 16 < 4                       # light climbs both legs and meets over his head
        for qx, s in ((px, 1), (W - 1 - px, -1)):
            a.rect(qx, py, qx, py, SPARK if bright else CORE)
            if bright and py > R:
                a.rect(qx + s, py, qx + s, py, CORE)
            elif bright and py < R:
                a.rect(qx, py + 1, qx, py + 1, CORE)
    for cx in (x0, x1):
        a.rect(cx - 2, H - 2, cx + 2, H - 2, PEARL).rect(cx - 3, H - 1, cx + 3, H - 1, PEARL_SHADE).rect(cx - 1, H - 3, cx + 1, H - 3, CORE)
    frames.append(a)
piece('GOAL', 5, *frames, every=200)


# ---- STAND, 1850: a slate roof with a painted valance and a brass knob, two steps of planks on a timber trestle
SLATE_C, SLATE_C_LIGHT, SLATE_C_DARK = (62, 62, 72), (90, 90, 104), (46, 46, 56)
STONE_C, STONE_C_SHADE, BRASS_C = (222, 214, 196), (170, 160, 146), (214, 170, 80)
WALL, WALL_SEAM = (74, 50, 40), (58, 38, 32)
PLANK, PLANK_EDGE = (184, 140, 92), (128, 88, 58)
W, H = 46, 38
FLOOR_LOW, FLOOR_HIGH = H - 6, H - 13                     # the plank one stands on
SEATS = ((8, FLOOR_LOW - 1), (23, FLOOR_LOW - 1), (38, FLOOR_LOW - 1), (15, FLOOR_HIGH - 1), (31, FLOOR_HIGH - 1))    # column of the middle, row of the feet
a = Drawing(W, H)
a.rect(3, 11, W - 4, FLOOR_HIGH - 1, WALL)
for px in range(7, W - 4, 5):
    a.rect(px, 11, px, FLOOR_HIGH - 1, WALL_SEAM)
for y in range(3, 9):                                      # the roof, hipped
    inset = round((8 - y) * 1.6)
    a.rect(inset, y, W - 1 - inset, y, SLATE_C if y % 2 else SLATE_C_DARK)
    a.rect(inset, y, inset + 1, y, SLATE_C_LIGHT)
a.rect(8, 3, W - 9, 3, SLATE_C_LIGHT)
a.rect(W // 2 - 1, 0, W // 2, 1, BRASS_C).rect(W // 2 - 3, 2, W // 2 + 2, 2, BRASS_C).rect(W // 2 - 1, 0, W // 2 - 1, 0, (246, 214, 130))
for px in (8, W - 10):
    a.rect(px, 2, px + 1, 2, BRASS_C)
a.rect(0, 9, W - 1, 9, STONE_C)                            # the valance
for px in range(0, W - 2, 4):
    a.rect(px, 10, px + 2, 10, STONE_C).rect(px + 1, 11, px + 1, 11, STONE_C_SHADE)
a.rect(W - 2, 10, W - 1, 10, STONE_C)
# the steps, the higher one behind
a.rect(3, FLOOR_HIGH, W - 4, FLOOR_HIGH, PLANK).rect(3, FLOOR_HIGH + 1, W - 4, FLOOR_LOW - 1, PLANK_EDGE)
for y in range(FLOOR_HIGH + 3, FLOOR_LOW, 2):
    a.rect(3, y, W - 4, y, POST_SHADE)
a.rect(1, FLOOR_LOW, W - 2, FLOOR_LOW, PLANK).rect(1, FLOOR_LOW + 1, W - 2, FLOOR_LOW + 1, PLANK_EDGE)
a.rect(2, FLOOR_LOW + 2, W - 3, H - 1, WALL_SEAM)          # under it, dark, and the struts
for px in range(2, W - 10, 10):                            # struts
    line(a, px + 2, H - 1, px + 5, FLOOR_LOW + 2, PLANK_EDGE)
    line(a, px + 6, FLOOR_LOW + 2, px + 9, H - 1, PLANK_EDGE)
for px in range(2, W - 2, 10):
    a.rect(px, FLOOR_LOW + 2, px + 1, H - 1, POST)
for px in (1, W - 3):                                      # the posts that carry the roof, with a bracket each
    a.rect(px, 10, px, FLOOR_LOW, POST_LIGHT).rect(px + 1, 10, px + 1, FLOOR_LOW, POST_SHADE)
a.rect(3, 12, 4, 12, POST).rect(3, 13, 3, 13, POST).rect(W - 5, 12, W - 4, 12, POST).rect(W - 4, 13, W - 4, 13, POST)
GAS_GLOBE = glow((214, 255, 190), AT_NIGHT)                # a lamp in the middle and one at each post
for px in (4, W // 2 - 1, W - 6):
    a.rect(px, 12, px + 1, 12, IRON).rect(px, 13, px + 1, 14, GAS_GLOBE)
piece('STAND', (0, 1, 3, 4, 5), nothing())
piece('STAND', 2, a.mark(top=(SEATS[1][0], SEATS[1][1]), eaves=(1, 9), eaves_end=(W - 2, 9), light=(W // 2 - 1, 14)).snow(8))
