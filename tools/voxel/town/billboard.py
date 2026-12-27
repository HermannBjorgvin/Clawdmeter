"""BILLBOARD: the advertisement for OPUS 5.6, a big one beside his path. Its eye-catcher is the golden hoops of the monument:
to write a sign, a language model looks back at all before it, at each as much as it matters. So from the 6 a hoop goes to every
sign, thick and bright to those that matter. Name and hoops are the same cells in all six ages, and the 6 is the news in each of
them: it has just been stuck over whatever was there before.

Two layers of the same size, one before the other in the same place: BILLBOARD is what the age builds, BILLBOARD_NAME the name
with its hoops, cell by cell the same in all six; only its colours change, so one drawing would do for all of them.
It is a picture and stands still. Only fire flickers."""
from town_kit import *  # noqa: F403

W, H = 64, 51
HOOPS_ON, NAME_Y = 22, 25              # the row in which the hoops end, and the first one of the name
GLYPHS = {
    "O": (".####.", "######", "##..##", "##..##", "##..##", "##..##", "##..##", "##..##", "######", ".####."),
    "P": ("#####.", "######", "##..##", "##..##", "######", "#####.", "##....", "##....", "##....", "##...."),
    "U": ("##..##", "##..##", "##..##", "##..##", "##..##", "##..##", "##..##", "##..##", "######", ".####."),
    "S": (".#####", "######", "##....", "##....", "#####.", ".#####", "....##", "....##", "######", "#####."),
    "5": ("######", "######", "##....", "#####.", "######", "....##", "....##", "##..##", "######", ".####."),
    "6": (".####.", "######", "##....", "##....", "#####.", "######", "##..##", "##..##", "######", ".####."),
    ".": ("..",) * 8 + ("##",) * 2,
}
NAME = (("O", 5), ("P", 13), ("U", 21), ("S", 29), ("5", 39), (".", 46))
SIX = 50
# To the O, the P, the U, the S and the 5: left and right end, how high, how thick
HOOPS = ((7, 58, 16, 2), (16, 55, 13, 1), (23, 53, 10, 2), (32, 50, 7, 1), (41, 48, 4, 2))
MATTER = (0, 2, 4)


def lifted(a, row):
    """three cells higher: he walks by under the name. The legs are longer there"""
    b = Drawing(W, H)
    b.cells = [list(r) for r in a.cells[:row] + a.cells[row:row + 1] * 3 + a.cells[row:]]
    return b


def glyph(a, sign, x, y, c):
    return a.rows(x, y, GLYPHS[sign], {"#": c})


def name(age, letters, six, bright, quiet):
    a = hoops(Drawing(W, H), bright, quiet)
    for sign, x in NAME:
        glyph(a, sign, x, NAME_Y, letters)
    glyph(a, "6", SIX, NAME_Y, six)
    a.shared = a.flat = True           # the same cells in every age, and painted on what is behind: it has no tops of its own
    piece('BILLBOARD_NAME', age, a)


def along(k):
    """the cells of a hoop, from the 6 to its sign"""
    x0, x1, high, thick = HOOPS[k]
    middle, r = (x0 + x1 + 1) / 2, (x1 + 1 - x0) / 2
    cells = []
    for y in range(high):
        for x in range(x0, x1 + 1):
            u, v = x + .5 - middle, y + .5
            if (u / r) ** 2 + (v / high) ** 2 <= 1 and (abs(u) > r - thick or (u / (r - thick)) ** 2 + (v / (high - thick)) ** 2 > 1):
                cells.append((x, HOOPS_ON - y))
    return sorted(cells, key=lambda c: math.atan2(HOOPS_ON + .5 - c[1], (c[0] + .5 - middle) * high / r))


def hoops(a, bright, quiet, only=range(5)):
    for k in only:
        for x, y in along(k):
            a.rect(x, y, x, y, bright if k in MATTER else quiet)
    return a


# 1650: painted on planks between two trunks. It ran, and the 6 is a new board, nailed on. By torchlight
TARRED, TARRED_SEAM, LIME, OCHRE, OCHRE_FAINT = glow((86, 58, 40)), glow((66, 44, 32)), glow((236, 224, 190)), glow((232, 178, 78)), glow((146, 104, 62))
FRESH, FRESH_DARK, SOOT, ROPE = glow((214, 172, 112)), glow((186, 140, 84)), (34, 24, 24), (214, 190, 142)
FIRE = ((".f.", ".ff", "fhf", "fhh", "efe"), ("...", "ff.", "ffh", "hhf", "eff"), ("..f", ".ff", "fhf", "hhf", "ffe"))
a = Drawing(W, 48)
for x, top in ((3, 3), (57, 3)):
    a.rect(x, top, x + 2, 47, BARK).rect(x + 3, top + 1, x + 3, 47, BARK_DARK).rect(x - 1, 45, x + 4, 47, BARK_DARK)
for i, (y0, y1) in enumerate(((6, 12), (13, 20), (21, 28), (29, 36))):
    x0, x1 = (2, 0, 1, 0)[i], (61, 63, 62, 63)[i]
    a.rect(x0, y0, x1, y1, TARRED).rect(x0, y1, x1, y1, TARRED_SEAM)
a.rect(0, 13, 0, 15, None).rect(63, 33, 63, 36, None).rect(63, 13, 63, 14, None).rect(9, 5, 26, 5, TARRED)
name(0, LIME, SOOT, OCHRE, OCHRE_FAINT)
a.rect(14, 35, 14, 37, LIME).rect(8, 23, 8, 24, OCHRE).rect(24, 23, 24, 23, OCHRE)       # it ran
a.rect(49, 23, 57, 36, FRESH).rect(50, 37, 58, 37, FRESH_DARK).rect(58, 24, 58, 37, FRESH_DARK).rect(57, 23, 57, 23, TARRED)
for x, y in ((49, 24), (57, 25), (50, 36), (57, 36)):
    a.rect(x, y, x, y, IRON)
for x in (2, 56):
    a.rect(x, 9, x + 5, 9, ROPE)
a.rect(18, 43, 23, 47, WOOD).rect(18, 45, 23, 45, WOOD_DARK).rect(19, 42, 22, 42, LIME).rect(24, 41, 24, 47, WOOD_DARK).rect(24, 40, 25, 41, LIME)       # the pot and the brush
def torches(n):
    b = lifted(a, 39).mark(light=(5, 3)).snow(1)
    for x, k in ((3, n), (57, (n + 1) % 3)):
        b.rows(x, 0, FIRE[k], {"e": FLAME_EDGE, "f": FLAME, "h": FLAME_HOT})
    return b
piece('BILLBOARD', 0, *[torches(n) for n in range(3)], every=170)

# 1750: gilt on wine under a little roof of its own, like the board of a playhouse. The 6 is a tile on a hook
WINE, GILT, GILT_FAINT, TILE, TILE_DARK, MADDER = (104, 34, 50), glow((246, 200, 100)), glow((158, 100, 66)), glow((244, 238, 224)), glow((206, 196, 176)), glow((134, 36, 48))
a = Drawing(W, 48)
for x in (3, 58):
    a.rect(x, 7, x + 2, 47, IVORY).rect(x + 2, 7, x + 2, 47, IVORY_DARK).rect(x - 1, 43, x + 3, 47, IVORY).rect(x + 3, 43, x + 3, 47, IVORY_DARK)
for y in range(6):
    a.rect(max(0, 26 - y * 5), y, min(63, 37 + y * 5), y, SLATE[1]).rect(max(0, 26 - y * 5) + 6, y, min(63, 37 + y * 5) - 6, y, IVORY)
a.rect(26, 0, 37, 0, SLATE[2]).rect(29, 1, 34, 5, IRON).rect(30, 2, 33, 5, LAMPLIGHT)
a.rect(0, 6, 63, 6, IVORY_DARK).rect(2, 7, 61, 38, IVORY).rect(3, 7, 60, 37, WINE).rect(2, 38, 61, 38, IVORY_DARK)
name(1, GILT, MADDER, GILT, GILT_FAINT)
a.rect(49, 24, 57, 36, TILE).rect(57, 25, 57, 36, TILE_DARK).rect(49, 36, 57, 36, TILE_DARK).rect(53, 23, 53, 23, IRON)
piece('BILLBOARD', 1, lifted(a, 40).mark(light=(32, 4)).snow(1))

# 1850: a hoarding, pasted over and over. Wood type on paper, and over the last cipher somebody has pasted a slip, not quite straight. Gas
PAPER, PAPER_DARK, INK, CRIMSON, INK_FAINT = glow((236, 228, 200)), glow((206, 194, 160)), (36, 32, 36), glow((178, 38, 54)), glow((178, 166, 140))
GAS, BRASS_19, SLIP = glow((214, 255, 190), AT_NIGHT), (214, 170, 80), glow((250, 248, 232))
a = Drawing(W, 48)
for x in (2, 59):
    a.rect(x, 3, x + 2, 43, IRON).rect(x + 1, 0, x + 1, 2, BRASS_19).rect(x, 1, x + 2, 1, BRASS_19).rect(x - 1, 42, x + 3, 43, IRON).rect(x - 1, 44, x + 3, 47, (150, 70, 56)).rect(x - 1, 46, x + 3, 46, (112, 50, 44))
a.rect(4, 2, 59, 2, IRON)
for x in (14, 32, 50):
    a.rect(x, 3, x, 3, IRON).rect(x - 3, 4, x + 3, 4, IRON).rect(x - 2, 5, x + 2, 5, GAS)
a.rect(1, 7, 62, 38, WOOD_DARK)
a.rect(1, 9, 5, 17, (150, 176, 160)).rect(2, 20, 6, 31, (196, 160, 92)).rect(1, 33, 4, 37, (170, 130, 140)).rect(58, 8, 62, 16, (196, 160, 92)).rect(59, 28, 62, 36, (150, 176, 160))       # what was there before
a.rect(4, 7, 60, 37, PAPER).rect(4, 7, 4, 8, WOOD_DARK).rect(4, 37, 57, 37, PAPER_DARK).rect(58, 36, 60, 37, WOOD_DARK).rect(60, 35, 60, 35, WOOD_DARK).rect(57, 36, 59, 36, PAPER_DARK).rect(56, 37, 58, 38, PAPER_DARK)       # a corner has come loose
name(2, INK, CRIMSON, CRIMSON, INK_FAINT)
for y in range(23, 37):                # the slip
    lean = (36 - y) // 7
    a.rect(48 + lean, y, 56 + lean, y, SLIP).rect(57 + lean, y, 57 + lean, y, PAPER_DARK)
a.rect(36, 43, 41, 47, STEEL).rect(41, 43, 41, 47, STEEL_DARK).rect(37, 42, 40, 42, PAPER).rect(42, 42, 42, 47, WOOD).rect(42, 41, 43, 42, PAPER)       # the paste
piece('BILLBOARD', 2, lifted(a, 40).mark(light=(32, 5)).snow(1))

# 1950: beside a road one has to be quicker than the cars. The hoops are neon and too big for the board; the 6 is a sensation
TEAL, TEAL_DARK, CREAM, CHROME, CHROME_DARK, TAR = (42, 104, 116), (30, 74, 88), glow((250, 240, 210)), (176, 180, 188), (130, 134, 146), (44, 46, 56)
NEON_PINK, TUBE_FAINT, STAR, MINT = glow((255, 96, 150)), (98, 150, 158), glow((255, 206, 84)), (168, 220, 200)
a = Drawing(W, 48)
for x in (9, 52):
    a.rect(x, 38, x + 2, 47, CHROME).rect(x + 2, 38, x + 2, 47, CHROME_DARK).rect(x - 1, 46, x + 3, 47, TAR)
for x in range(12, 52):                # the trellis under it
    a.rect(x, 39 + (x - 12) % 5, x, 39 + (x - 12) % 5, CHROME_DARK).rect(x, 43 - (x - 12) % 5, x, 43 - (x - 12) % 5, CHROME_DARK)
a.rect(2, 15, 61, 38, MINT).rect(0, 17, 63, 36, MINT).rect(1, 16, 62, 37, MINT).rect(2, 16, 61, 37, TEAL).rect(1, 18, 62, 35, TEAL).rect(1, 33, 62, 35, TEAL_DARK).rect(2, 36, 61, 37, TEAL_DARK)
name(3, CREAM, (120, 28, 70), NEON_PINK, TUBE_FAINT)
for y, half in enumerate((0, 1, 1, 6, 5, 5, 6, 7, 8, 7, 6, 5, 5, 6, 1, 1, 0)):
    a.rect(53 - half, 22 + y, 53 + half, 22 + y, STAR)
piece('BILLBOARD', 3, lifted(a, 44).mark(light=(32, 38)).snow(1))

# 2026: a screen as large as a house, and one may skip it
PANEL, EDGE, WHITE_LED, BLUE_LED, FAINT_LED, GREEN_LED = glow((14, 18, 30)), (52, 56, 64), glow((240, 246, 255)), glow((104, 176, 255)), glow((44, 66, 104)), glow((110, 240, 150))
BUTTON, BAR, RED_LED = glow((70, 78, 96)), glow((60, 68, 84)), glow((255, 84, 96))
a = Drawing(W, 48)
a.rect(30, 39, 31, 47, (240, 240, 236)).rect(32, 39, 33, 47, (190, 192, 190)).rect(24, 46, 39, 47, CEDAR).rect(24, 47, 39, 47, CEDAR_DARK)
a.rect(1, 5, 62, 38, EDGE).rect(0, 6, 63, 37, EDGE).rect(1, 6, 62, 37, PANEL)
name(4, WHITE_LED, GREEN_LED, BLUE_LED, FAINT_LED)
a.rect(1, 37, 62, 37, BAR).rect(1, 37, 22, 37, RED_LED).rect(23, 36, 24, 37, WHITE_LED).rect(55, 7, 61, 13, BUTTON).rows(56, 8, ("#...#", "##..#", "###.#", "##..#", "#...#"), {"#": WHITE_LED})
piece('BILLBOARD', 4, lifted(a, 41).mark(light=(32, 38)).snow(1))

# 2150: a hologram. A small lamp in the ground, a few thin rays that open upwards, and the name hangs in the air. One sees the world
# behind it; so that one can read it before snow and before a pale sky, every letter has a deep blue edge at the right and below
RAY, FAINT_AIR, EDGE_AIR, AIR, MINT_LIGHT = glow((92, 206, 236)), glow((58, 146, 188)), glow((18, 62, 104)), glow((240, 254, 255)), glow((150, 255, 200))
PEARL, PEARL_DARK = (244, 240, 248), (206, 204, 222)
a = Drawing(W, H)
for sign, x in (*NAME, ("6", SIX)):
    glyph(a, sign, x + 1, NAME_Y + 1, EDGE_AIR)
for x, every in ((2, 1), (18, 3), (45, 3), (61, 1)):                    # from the lamp to there; the inner ones are only sparks
    for y in range(38, 49):
        if (y - 38) % every == 0:
            u = round(31.5 + (x - 31.5) * (49 - y) / 11)
            a.rect(u, y, u + (every == 1), y, RAY if y > 42 else FAINT_AIR)
name(5, AIR, MINT_LIGHT, RAY, FAINT_AIR)
a.rect(28, 49, 35, 49, PEARL).rect(27, 50, 36, 50, PEARL_DARK).rect(30, 49, 33, 49, AIR)
piece('BILLBOARD', 5, a.mark(light=(32, 47)))
