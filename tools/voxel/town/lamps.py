"""LAMP: beside his path, every 110 cells. Each age carries its own light: fire, candle, gas,
tungsten, LED, living light. In the 17th it stands only at his door and at the quarters."""
from town_kit import *  # noqa: F403

# ---- A: a torch wedged upright with stones, a tarred bundle lashed to a crooked stake
TORCH = {"h": FLAME_HOT, "f": FLAME, "e": FLAME_EDGE, "k": BARK_DARK, "r": STRAW_DARK, "w": WOOD, "d": WOOD_DARK, "s": GRANITE_LIGHT, "g": GRANITE}
STAKE = (
    ".kkkkkk..",
    ".krkkrk..",
    "..krrk...",
    "..krrk...",
    "...wd....",
    "...wd....",
    "...wd....",
    "....wd...",
    "....wd...",
    "....wd...",
    "...wd....",
    ".s.wd.gs.",
    "sssggssgg",
)
FLAMES = (
    ("....e....", "....f....", "..e.ff...", "..efhf...", ".efhhfe..", ".efhhhfe."),
    ("..e......", "...f..e..", "...ff....", "..fhhf...", ".efhhhe..", ".efhhhfe."),
    ("......e..", "....ff...", "...ffh...", "..ffhhfe.", "..fhhhfe.", ".efhhhfe."),
)
torch = []
for flame in FLAMES:
    a = Drawing(9, 19).rows(0, 0, flame + STAKE, TORCH)
    torch.append(a.mark(light=(4, 4)))
piece('LAMP', 0, *torch, every=170)

# ---- B: the lantern that is there
piece('LAMP', 1, old('LANTERN').mark(light=(5, 5)).snow(1))

# ---- C: gas. A fluted iron post, a brass finial, a four-sided head wider at the top, the lamplighter's bar
GAS = glow((214, 255, 190), AT_NIGHT)
MANTLE = glow((244, 255, 228), AT_NIGHT)
BRASS_C = (214, 170, 80)
IRON_LIGHT = (80, 100, 92)
a = Drawing(11, 24).rows(0, 0, (
    ".....b.....",
    ".....b.....",
    "....kkk....",
    "..kkkkkkk..",
    ".bbbbbbbbb.",
    "..kggkggk..",
    "..kgmkmgk..",
    "..kgmkmgk..",
    "...kgkgk...",
    "...kkkkk...",
    "....bkb....",
    "bkkkkkkkkkb",
    ".....k.....",
    "....blb....",
    "....klk....",
    "....klk....",
    "....klk....",
    "....klk....",
    "....klk....",
    "....blb....",
    "...kklkk...",
    "...klllk...",
    "..kklllkk..",
    "..kkkkkkk..",
), {"k": IRON, "l": IRON_LIGHT, "b": BRASS_C, "g": GAS, "m": MANTLE})
piece('LAMP', 2, a.mark(light=(5, 6)).snow(1))

# ---- D: a swan neck of steel, a mint enamel hood, a yellow bulb, a block of concrete at the foot
CHROME = (176, 180, 188)
MINT = (168, 220, 200)
MINT_DARK = (122, 178, 162)
CONCRETE = (196, 192, 180)
CREAM, CREAM_DARK = (244, 236, 208), (208, 198, 170)
a = Drawing(14, 27)
a.rows(0, 0, (
    ".....ccccc....",
    "...ccsssssc...",
    "..cs......sc..",
    "..cs.......sc.",
    "..MM.......cs.",
    ".MMMm......cs.",
    "MMMMMm.....cs.",
    "cccccc.....cs.",
    ".yyyy......cs.",
    "..yy.......cs.",
), {"c": CHROME, "s": STEEL, "M": CREAM, "m": CREAM_DARK, "y": LAMPLIGHT})
for y in range(10, 25):
    a.rect(11, y, 11, y, CHROME).rect(12, y, 12, y, STEEL)
a.rect(10, 22, 13, 23, MINT).rect(13, 22, 13, 23, MINT_DARK)
a.rect(9, 25, 13, 26, CONCRETE).rect(10, 24, 12, 24, CONCRETE).rect(13, 25, 13, 26, STEEL)
piece('LAMP', 3, a.mark(light=(2, 8)).snow(1))

# ---- E: a thin mast, a flat cool strip, a little solar leaf tilted on top, a sleeve of cedar. Kind 1: dimmed, behind him
LED = glow((220, 236, 255), AT_NIGHT)
LED_DIM = glow((104, 132, 168), AT_NIGHT)
SLATE = (52, 56, 64)
SLATE_LIGHT = (126, 134, 148)
PANEL = (96, 140, 170)
PANEL_LIGHT = (150, 190, 214)
CEDAR = (150, 118, 92)
CEDAR_DARK = (114, 88, 70)
strips = []
for led in (LED, LED_DIM):
    a = Drawing(14, 27)
    a.rows(8, 0, ("...PPPP", "PPPPppp", "pp....."), {"P": PANEL_LIGHT, "p": PANEL})
    a.rect(11, 2, 11, 26, SLATE_LIGHT).rect(12, 3, 12, 25, SLATE)
    a.rect(0, 4, 11, 4, SLATE).rect(0, 5, 8, 6, led).rect(9, 5, 10, 5, SLATE)
    a.rect(10, 19, 12, 25, CEDAR).rect(12, 19, 12, 25, CEDAR_DARK)
    a.rect(9, 26, 13, 26, SLATE)
    strips.append(a.mark(light=(3, 5)).snow(1))
piece('LAMP', 4, *strips)

# ---- F: a seed of light with two leaves, and nothing under it but what it sheds
CYAN = glow((120, 236, 250))
MINT_LIGHT = glow((150, 255, 200))
CORE = glow((236, 255, 244))
LEAF = (104, 176, 82)
LEAF_LIGHT = (156, 214, 104)
ORB = (
    "...ccc...",
    ".ccmmmcc.",
    ".cmmwmmc.",
    "cmmwwwmmc",
    "cmmwwwmmc",
    ".cmmwmmc.",
    ".ccmmmcc.",
    "...ccc...",
)
SPRIG = ("....l.LL.", "..LLllLL.", "...LLl...")
MOTES = (
    ((4, 1), (2, 5)), ((3, 2), (5, 6)), ((5, 3), (4, 7)), ((4, 5), (2, 8)),
)
orbs = []
for f, bob in enumerate((1, 0, 1, 2)):
    a = Drawing(9, 22)
    a.rows(0, bob, SPRIG, {"l": LEAF, "L": LEAF_LIGHT}).rows(0, bob + 3, ORB, {"c": CYAN, "m": MINT_LIGHT, "w": CORE})
    for x, y in MOTES[f]:
        a.rect(x, bob + 11 + y, x, bob + 11 + y, MINT_LIGHT if y < 4 else CYAN)
    orbs.append(a.mark(light=(4, bob + 6)))
piece('LAMP', 5, *orbs, every=320)
