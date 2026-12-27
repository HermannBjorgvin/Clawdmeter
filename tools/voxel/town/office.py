"""The builders' office, where the detective's case is. firmware/src/voxel/world_office.c puts it there. The model on their table is
the front of his house (fronts.py), small; the crew and the foreman are those from crew.py, and the tape inside, the numbers and the
bug are in props.py.
CASE_TAPE: across their door, in the yellow of their hats.
CASE_BLOCK: what is missing: a piece of his wall. The bug has it.
CASE_HOLE: where it was, in the model.
CASE_PLAN: their plan of his house, with the place marked.
CASE_HANGS: under the ceiling, where the glass has room for a high one: what they lift things with."""
from town_kit import *  # noqa: F403

TAPE_Y, TAPE_DARK = (250, 206, 60), (214, 164, 44)
MARKED = (224, 58, 48)
WALLS = (((186, 134, 84), (150, 106, 66)), ((238, 228, 206), (206, 194, 170)), ((150, 70, 56), (112, 50, 44)),
         ((168, 220, 200), (122, 180, 160)), ((240, 240, 236), (200, 204, 208)), ((244, 240, 248), (204, 200, 220)))


def strip(a, x0, y0, x1, y1, first):
    """of tape, three high, slanting"""
    for x in range(x0, x1 + 1):
        y = y0 + round((y1 - y0) * (x - x0) / (x1 - x0))
        for j in range(3):
            a.rect(x, y + j, x, y + j, BLACK if (x + j + first) // 3 % 2 else TAPE_DARK if j == 2 else TAPE_Y)


a = Drawing(24, 17)
a.rect(0, 0, 1, 16, WOOD_DARK).rect(22, 0, 23, 16, WOOD_DARK)
strip(a, 0, 1, 23, 12, 0)
strip(a, 0, 12, 23, 1, 1)
piece('CASE_TAPE', ALL, a)

for age, (wall, shade) in enumerate(WALLS):
    piece('CASE_BLOCK', age, Drawing(7, 6).rect(0, 0, 5, 5, wall).rect(6, 0, 6, 5, shade).rect(0, 5, 6, 5, shade).rect(1, 2, 3, 2, shade))

a = Drawing(8, 8).rect(1, 1, 6, 6, (24, 24, 30))
for i in range(0, 8, 2):               # chalked round it, in their yellow
    a.rect(i, 0, i, 0, TAPE_Y).rect(7 - i, 7, 7 - i, 7, TAPE_Y).rect(0, 7 - i, 0, 7 - i, TAPE_Y).rect(7, i, 7, i, TAPE_Y)
piece('CASE_HOLE', ALL, a)

# A line, its paper, and the frame it is in: skin, paper, two blueprints, a screen, light
INK = ((84, 62, 60), (84, 62, 60), (222, 234, 252), (222, 234, 252), glow((120, 236, 250)), glow((120, 236, 250)))
PAPER = ((206, 190, 150), (240, 226, 188), (52, 92, 160), (52, 92, 160), (24, 34, 46), (70, 120, 150))
FRAME = ((128, 84, 52), (98, 66, 42), (44, 78, 140), (176, 180, 188), (52, 56, 64), (200, 250, 255))
ROOFS = (((4, 4), (9, 0), (28, 0), (33, 4)), ((2, 4), (6, 0), (31, 0), (35, 4)), ((3, 4), (10, 0), (17, 4), (17, 2), (34, 2), (34, 4)),
         ((2, 3), (2, 2), (35, 2), (35, 3)), ((9, 3), (9, 1), (35, 1), (35, 3)), ((3, 4), (10, 1), (27, 1), (34, 4)))
for age in ALL:
    a = Drawing(42, 18).rect(0, 0, 41, 17, FRAME[age]).rect(1, 1, 40, 16, PAPER[age])

    def draw(*points):
        for (x0, y0), (x1, y1) in zip(points, points[1:]):
            n = max(abs(x1 - x0), abs(y1 - y0), 1)
            for i in range(n + 1):
                x, y = 2 + x0 + round((x1 - x0) * i / n), 2 + y0 + round((y1 - y0) * i / n)
                a.rect(x, y, x, y, INK[age])

    draw(*ROOFS[age])
    draw((3, 4), (34, 4))
    draw((5, 4), (5, 12))
    draw((32, 4), (32, 12))
    draw((1, 12), (36, 12))
    draw((9, 12), (9, 7), (13, 7), (13, 12))                         # his door
    draw((17, 7), (20, 7), (20, 9), (17, 9), (17, 7))
    a.rect(11, 3, 18, 3, MARKED).rect(11, 9, 18, 9, MARKED).rect(11, 3, 11, 9, MARKED).rect(18, 3, 18, 9, MARKED)      # and that is where it fails
    piece('CASE_PLAN', age, a)

HOOK = {'r': (120, 92, 62), 'w': WOOD, 'W': WOOD_DARK, 'i': STEEL_DARK, 'I': STEEL, 'y': TAPE_Y, 'Y': TAPE_DARK, 'k': BLACK, 'l': glow((200, 250, 255)),
        'p': (236, 232, 244), 'P': (196, 194, 214)}
WOODEN = ('..........WW..........', '.........WwwW.........', '.........WiiW.........', '.........WwwW.........', '..........rr..........',
          '.........r..r.........', '.......rr....rr.......', '.....rr........rr.....', '...rr............rr...', '.rr................rr.',
          'wwwwwwwwwwwwwwwwwwwwww', 'WWWWWWWWWWWWWWWWWWWWWW', '.r..................r.')
IRON = tuple(r.replace('W', 'Y').replace('w', 'y').replace('r', 'i') if j < 10 else r.replace('w', 'I').replace('W', 'i').replace('r', 'i') for j, r in enumerate(WOODEN))
HOVERS = ('..ii..............ii..', 'iiiiiii........iiiiiii', '...p..............p...', '...pppppyyyyyyppppp...', '......pyykkyypp.......', '.......PPllPP.........',
          '.........ll...........', '........l..l..........', '.......l....l.........', '.....pppppppppp.......', '.....PPPPPPPPPP.......')
for age in ALL:
    rows = WOODEN if age < 2 else IRON if age < 5 else HOVERS
    piece('CASE_HANGS', age, Drawing(22, len(rows)).rows(0, 0, rows, HOOK))
