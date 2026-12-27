"""SIGN: the board beside his house, on one post at its right end. The house leads, the board follows: it is small, and
each age keeps only the one or two things that make it that age. The number is written on it as it is drawn, in the middle
of the board and at the same height in all six ages, so it doesn't jump when the sign is changed. "100%" is 20 cells wide
and 7 high, so columns 1 to 21 and rows 7 to 14 of a board have to stay empty. Under row 16 there is air: he walks there.
writing() says in what colour."""
from town_kit import *  # noqa: F403

W, H = 26, 36
TEXT = (round(11.5 - FIELD[0] / 2), round(11 - FIELD[1] / 2))     # the middle of a board of 23, whatever the field is

# 17th: a split log on two ropes, and a torch on the trunk that holds it. The fire lights the wood: it is as bright at
# night as by day, and less so further from it
WOOD_LIT, WOOD_HALF, WOOD_FAR, ROPE = glow((206, 160, 100)), glow((192, 146, 88)), glow((164, 118, 66)), (214, 190, 142)
def hut_sign(fire):
    a = Drawing(W, H)
    a.rect(23, 6, 25, 35, BARK).rect(25, 6, 25, 35, BARK_DARK).rect(22, 33, 25, 35, BARK).rect(25, 33, 25, 35, BARK_DARK).rect(23, 20, 23, 23, BARK_LIGHT)
    a.rect(1, 3, 12, 4, BARK).rect(11, 2, 23, 3, BARK).rect(12, 2, 17, 2, BARK_LIGHT).rect(21, 4, 23, 4, BARK)
    a.rect(0, 6, 22, 15, WOOD_LIT)
    for y in range(6, 16):                                    # along the grain, not in a line
        a.rect(0, y, 14 + (1, 0, 2)[y // 2 % 3], y, WOOD_HALF).rect(0, y, 2 + (0, 2, 1)[y // 2 % 3], y, WOOD_FAR)
    a.rect(0, 6, 0, 7, None).rect(0, 11, 0, 12, None).rect(0, 15, 1, 15, None).rect(22, 6, 22, 6, None).rect(22, 14, 22, 15, None)
    a.rect(2, 16, 21, 16, BARK)
    a.rect(4, 4, 4, 7, ROPE).rect(18, 4, 18, 7, ROPE)
    a.rect(23, 5, 25, 5, IRON).rows(23, 0, fire, {"e": FLAME_EDGE, "f": FLAME, "h": FLAME_HOT})
    return a.mark(text=TEXT, light=(24, 2)).snow(1)
piece('SIGN', 0, hut_sign((".f.", ".ff", "ffh", "fhh", "ehe")), hut_sign(("...", "f..", "ff.", "hhf", "ehe")), hut_sign(("..f", ".f.", "fhf", "hhf", "ehe")), every=170)
writing(0, (16, 11, 11))

# 18th: an inn's, gilt on green, from an iron arm, and a lantern on the post
GREEN, GILT, GILT_DARK, GILT_LIT = (34, 74, 60), (240, 190, 90), (178, 128, 50), glow((244, 194, 92))
a = Drawing(W, H)
a.rect(23, 5, 24, 35, IVORY).rect(25, 5, 25, 35, IVORY_DARK).rect(22, 32, 24, 35, IVORY)
a.rect(23, 0, 25, 4, IRON).rect(24, 1, 24, 3, LAMPLIGHT).rect(23, 2, 25, 3, LAMPLIGHT)
a.rect(1, 4, 23, 4, IRON).rect(0, 2, 0, 3, IRON).rect(1, 1, 2, 1, IRON).rect(3, 2, 3, 2, IRON)              # the arm and its curl
a.rect(4, 5, 4, 5, GILT_DARK).rect(18, 5, 18, 5, GILT_DARK)
a.rect(2, 6, 20, 15, GILT).rect(0, 8, 22, 13, GILT).rect(1, 7, 21, 14, GREEN)
a.rect(0, 7, 0, 7, GILT).rect(22, 7, 22, 7, GILT).rect(0, 14, 0, 14, GILT).rect(22, 14, 22, 14, GILT)
a.rect(2, 16, 20, 16, GILT_DARK).rect(7, 17, 15, 17, GILT_DARK)
a.rect(13, 6, 20, 6, GILT_LIT).rect(22, 7, 22, 12, GILT_LIT)                                               # as far as its light goes
piece('SIGN', 1, a.mark(text=TEXT, light=(24, 2)).snow(1))
writing(1, (252, 212, 120), glows=True)

# 19th: white on blue enamel, bolted to a cast column, and gas over it
ENAMEL, ENAMEL_LIT, RIM_LIT = (34, 62, 122), glow((40, 70, 130)), glow((238, 246, 224))
GAS, BRASS_19, BRICK, BRICK_DARK, IRON_LIGHT = glow((214, 255, 190), AT_NIGHT), (214, 170, 80), (150, 70, 56), (112, 50, 44), (70, 88, 82)
a = Drawing(W, H)
a.rect(23, 2, 25, 32, IRON).rect(24, 3, 24, 31, IRON_LIGHT).rect(24, 0, 24, 1, BRASS_19).rect(23, 1, 25, 1, BRASS_19).rect(22, 20, 25, 20, IRON).rect(22, 31, 25, 31, IRON)
a.rect(21, 32, 25, 35, BRICK).rect(21, 32, 25, 32, IVORY_DARK).rect(21, 34, 25, 34, BRICK_DARK)
a.rect(2, 2, 23, 2, IRON).rect(1, 1, 1, 3, BRASS_19).rect(22, 3, 22, 4, IRON).rect(21, 3, 21, 3, IRON)
a.rect(0, 6, 22, 15, IVORY).rect(1, 7, 21, 14, ENAMEL)
for x in (6, 16):
    a.rect(x, 3, x, 3, IRON).rect(x - 2, 4, x + 2, 4, IRON).rect(x - 1, 5, x + 1, 5, GAS)
    a.rect(x - 2, 6, x + 2, 6, RIM_LIT).rect(x - 3, 7, x + 3, 9, ENAMEL_LIT).rect(x - 2, 10, x + 2, 11, ENAMEL_LIT)
for x in (0, 22):
    a.rect(x, 5, x, 6, BRASS_19).rect(x, 15, x, 16, BRASS_19)
piece('SIGN', 2, a.mark(text=TEXT, light=(16, 5)).snow(1))
writing(2, (244, 250, 236), glows=True)

# 20th: a motel's. The bulbs run along the arrow, to his door
NEON_PINK, BULB, BULB_OFF = glow((255, 96, 150)), glow((255, 224, 140)), (120, 100, 78)
MINT, CREAM, TAR, CHROME, CHROME_DARK = (168, 220, 200), (244, 236, 208), (44, 46, 56), (176, 180, 188), (130, 134, 146)
def motel_sign(k):
    a = Drawing(W, H)
    a.rect(23, 5, 24, 35, CHROME).rect(25, 5, 25, 35, CHROME_DARK).rect(21, 34, 25, 35, TAR)
    a.rect(4, 1, 25, 3, CREAM).rect(23, 4, 25, 4, CREAM).rect(3, 2, 24, 2, TAR)
    a.rect(0, 2, 0, 2, NEON_PINK).rect(1, 1, 1, 3, NEON_PINK).rect(2, 0, 3, 4, NEON_PINK)      # its head
    for n, x in enumerate(range(23, 4, -2)):
        a.rect(x, 2, x, 2, BULB if (n - k) % 3 == 0 else BULB_OFF)
    a.rect(1, 6, 21, 15, MINT).rect(0, 7, 22, 14, MINT).rect(1, 7, 21, 14, TAR)
    a.rect(2, 16, 20, 16, NEON_PINK)
    return a.mark(text=TEXT, light=(11, 16)).snow(1)
piece('SIGN', 3, *[motel_sign(k) for k in range(3)], every=180)
writing(3, (255, 128, 176), glows=True)

# 21st: a black screen on a thin mast that lives on its own leaf of sun
PANEL, LED, CEDAR, CEDAR_DARK = (14, 18, 26), glow((220, 236, 255)), (150, 118, 92), (114, 88, 70)
SHELL, SHELL_DARK, SUN, SUN_DARK = (240, 240, 236), (190, 192, 190), (112, 170, 216), (66, 112, 160)
a = Drawing(W, H)
a.rect(23, 3, 23, 32, SHELL).rect(24, 3, 24, 32, SHELL_DARK).rect(22, 9, 22, 12, SHELL_DARK)
a.rect(20, 0, 25, 0, SUN).rect(18, 1, 25, 1, SUN).rect(16, 2, 23, 2, SUN).rect(15, 3, 20, 3, SUN_DARK)      # it leans towards the sun
a.rect(0, 6, 22, 15, PANEL).rect(1, 16, 21, 16, LED)
a.rect(20, 33, 25, 35, CEDAR).rect(20, 34, 25, 34, CEDAR_DARK)
piece('SIGN', 4, a.mark(text=TEXT, light=(11, 16)).snow(1))
writing(4, (120, 255, 150), glows=True)      # whole figures: in dots 38 reads as 30

# 22nd: a hologram. A small lamp in the ground, two thin rays that open upwards, and the number hangs in the air: no frame, no
# board, one sees the world behind it. What keeps it readable is the deep blue edge that the renderer draws round it
RAY, FAINT_AIR, AIR = glow((92, 206, 236)), glow((58, 146, 188)), glow((240, 254, 255))
PEARL, PEARL_DARK = (244, 240, 248), (206, 204, 222)
a = Drawing(W, H)
for x, every in ((2, 1), (10, 4), (17, 4), (24, 1)):    # the inner ones are only sparks. The lamp is where the others have their post
    for y in range(18, 34):
        if (y - 18) % every == 0:
            u = round(22.5 + (x - 22.5) * (35 - y) / 17)
            a.rect(u, y, u, y, RAY if y > 24 else FAINT_AIR)
a.rect(21, 34, 24, 34, AIR).rect(20, 35, 25, 35, PEARL_DARK).rect(20, 34, 20, 34, PEARL).rect(25, 34, 25, 34, PEARL)
piece('SIGN', 5, a.mark(text=(round(13 - FIELD[0] / 2), TEXT[1]), light=(22, 32)))
writing(5, (240, 254, 255), glows=True)
