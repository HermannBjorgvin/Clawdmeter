"""SKY: the town on the hill beside the great tree, seen from far away. Every cell is 3 pixels of the panel, whatever the
distance, and none is ever doubled. Five in an age: 0 is the old hut at the trunk, the same in every one; then the homes (far
left), the work (left), the landmark of its age (right) and the church (far right), which stays from 1750 on until it is a
thing of light. Where they stand and when each is built is firmware/src/voxel/world_tree.c: they may be up to 40 cells wide,
and what is under the clock fades, so only light goes up there.
SKY_CREW: one of the small ones up there. SKY_CRANE: over a site where something is being built. SKY_FLYER: kinds of what
flies over it, to the right."""
from town_kit import *  # noqa: F403

# By day a window is glass of this colour, lit or not: so the walls are calm by day and the lights come out at night.
PANE = (112, 140, 162)
FIRE, GAS = glow((255, 158, 66), AT_NIGHT), glow((224, 255, 186), AT_NIGHT)
LED, SCREEN, SOFT = glow((222, 236, 255), AT_NIGHT), glow((104, 164, 255), AT_NIGHT), glow((176, 255, 214), AT_NIGHT)
PINKNEON, CYAN, MINT = glow((255, 96, 150)), glow((120, 236, 250)), glow((150, 255, 200))
DAUB, THATCH = ((166, 132, 90), (124, 96, 66)), ((216, 182, 100), (164, 128, 68))
POLE, CUT = ((146, 110, 74), (100, 74, 52)), (216, 180, 130)
FIR = ((68, 118, 78), (42, 84, 62))
LIME, SLATES = ((238, 230, 208), (194, 184, 164)), ((104, 130, 162), (72, 94, 126))
BRICK, SOOT = ((162, 82, 64), (116, 58, 50)), ((92, 92, 106), (64, 64, 76))
STONE, IRONS = ((190, 176, 152), (146, 134, 120)), ((88, 106, 104), (62, 76, 78))
CREAM, MINTY, ROSE = ((240, 230, 202), (190, 178, 158)), ((172, 216, 200), (122, 162, 156)), ((232, 184, 180), (184, 138, 142))
CHROME, TAR = ((214, 218, 226), (150, 156, 168)), (74, 76, 88)
GLASSY = ((124, 156, 180), (82, 116, 146))
RENDER, DARK = ((240, 241, 240), (190, 196, 204)), (62, 68, 80)
PEARL, LEAVES = ((246, 243, 250), (196, 196, 218)), ((150, 196, 90), (92, 148, 70))
YELLOW, GOLD = (250, 206, 70), (232, 190, 92)
# 2026 and 2150: glass that is seen in a pale sky, and what is made of light
GLASS, SHINE = ((60, 102, 150), (30, 58, 102)), (216, 238, 250)
SHADE, UNDER = (134, 136, 198), (70, 74, 140)
HOLO, HOLO_DIM, BEAM = glow((184, 126, 255)), glow((104, 206, 255)), glow((226, 255, 255))
KEY = {"t": THATCH[0], "T": THATCH[1], "d": DAUB[0], "D": DAUB[1], "k": (74, 56, 46), "f": FIRE, "p": POLE[0], "P": POLE[1], "c": CUT, "n": FIR[0], "N": FIR[1],
       "l": LIME[0], "L": LIME[1], "s": SLATES[0], "S": SLATES[1], "w": LAMPLIGHT, "o": PANE, "g": GOLD, "b": BRICK[0], "B": BRICK[1], "r": SOOT[0], "R": SOOT[1], "G": GAS,
       "a": STONE[0], "A": STONE[1], "i": IRONS[0], "I": IRONS[1], "e": CREAM[0], "E": CREAM[1], "m": MINTY[0], "M": MINTY[1], "h": CHROME[0], "H": CHROME[1], "K": TAR, "x": PINKNEON,
       "v": RENDER[0], "V": RENDER[1], "q": DARK, "j": LED, "J": SCREEN, "y": YELLOW, "z": PEARL[0], "Z": PEARL[1], "1": LEAVES[0], "2": LEAVES[1],
       "C": CYAN, "O": MINT, "3": SOFT,
       "4": GLASS[0], "5": GLASS[1], "6": SHINE, "7": SHADE, "8": UNDER, "9": HOLO, "0": HOLO_DIM, "W": BEAM}


def art(*rows):
    return Drawing(max(map(len, rows)), len(rows)).rows(0, 0, rows, KEY)


# The old hut: nobody ever takes it down
hut = art("....tttt.....", "...tttttT....", "..ttttttTT...", ".tttttttTTT..", ".tttttttTTTT.", "tttttttttTTTT", "tddddkdddDDTT", ".dfddkdddDDD.").mark(smoke=(5, 0))

# 1650: thatch and stakes, nothing high
stakes = art(
    "............p....P............",
    "............p....P............",
    ".P..Pp..p.Pppppppp.Pp..P.PP.PP",
    "pPppPppPppPpp....PpPppPPPPP.PP",
    "pPppPppPppPpp....PpPppPPPPPPPP",
    "pPppPppPppPpp.kk.PpPppPPPPPPPP",
    "PPPPPPPPPPPPp.kk.PPPPPPPPPPPPP",
    "pPppPppPppPpp.kk.PpPppPPPPPPPP",
    "pPppPppPppPpp.kk.PpPppPPPPPPPP",
    "pPppPppPppPpp.kk.PpPppPPPPPPPP")
well = art(            # the long pole lifts the bucket
    "......................",
    "..................p...",
    "................ppi...",
    "..............ppppi...",
    ".............ppp..i...",
    "........pPpppp....i...",
    "........ppppp.....i...",
    ".......pppp.......i...",
    "......pppP........i...",
    "....ppp..P........i...",
    "..pppp...P.......ccc..",
    "cccp.....P.......ccc..",
    "ccc......P............",
    "ccc......P..aaaaaAAA..",
    ".........P..aaaaaAAA..",
    ".........P..aaaaaAAA..")
hall = art(            # where all of them eat
    ".........ttkkkttt.........",
    ".......tttttttttttT.......",
    ".....tttttttttttttTTT.....",
    "....ttttttttttttttTTTT....",
    "...tttttttttttttttTTTTT...",
    "..ttttttttttttttttTTTTTT..",
    ".tttttttttttttttttTTTTTTT.",
    "ttttttttttttttttttTTTTTTTT",
    ".pdddddpdddddpddddPDDDDDP.",
    ".pdddddpdkkkdpddddPDDDDDP.",
    ".pddfddpdkkkdpdfddPDDDDDP.",
    ".pdddddpdkkkdpddddPDDDDDP.",
    ".pdddddpdkkkdpddddPDDDDDP.").mark(smoke=(12, 0))
wood = art(
    "..........N...........",
    ".........nnN..........",
    ".........nnN..........",
    "........nnnNN.........",
    "....N....nnN..........",
    "...nnN..nnnNN.........",
    "...nnN..nnnNN...N.....",
    "..nnnNNnnnnNNN.nnN....",
    "...nnN..nnnNN..nnN....",
    "..nnnNNnnnnNNNnnnNN...",
    "..nnnNNnnnnNNN.nnN....",
    ".nnnnNnnnnnNNNNnnNN...",
    "..nnnNNnnnnNNNnnnNN...",
    ".nnnnNnnnnnNNNNnnNNN..",
    "....P.....P.....P.....",
    "....P.....P.....P.....")

# 1750: limewash and slate
cottages = art(
    ".......bb...........BB........",
    "...ssssbbsssssssssssBBssSSS...",
    "..sssssbbsssssssssssBBssSSSS..",
    "ssssssssssssssssssssssssSSSSSS",
    "ssssssssssssssssssssssssSSSSSS",
    "ssssssssssssssssssssssssSSSSSS",
    ".lllllllllllllllllllllllLLLLL.",
    ".lllllollolllllwllwlllllLoLLL.",
    ".lllllollolllllwllwlllllLoLLL.",
    ".llkklllllllkklllllllkklLLLLL.",
    ".llkklllllllkklllllllkklLLLLL.",
    ".llkklllllllkklllllllkklLLLLL.").mark(smoke=(7, 0))
farm = art(
    "...ttttttttttTT.............",
    "..tttttttttttTTT............",
    ".ttttttttttttTTTT...........",
    "tttttttttttttTTTTT..........",
    "tttttttttttttTTTTT..........",
    "tttttttttttttTTTTT..........",
    ".llllllllllllLLLL.ttttttTTT.",
    ".llllllllllllLLLLtttttttTTTT",
    ".lllllkkkkkllLLLLtttttttTTTT",
    ".llollkkkkkllLLLLlllllllLLL.",
    ".llollkkkkkllLLLLlllkklwLLL.",
    ".lllllkkkkkllLLLLlllkklwLLL.",
    ".lllllkkkkkllLLLLlllkkllLLL.",
    ".lllllkkkkkllLLLLlllkkllLLL.")
inn = art(            # the tall house: its chimney smokes
    ".......ss...BB..",
    "......sssS..BB..",
    ".....ssssSS.BB..",
    "....sssssSSSBB..",
    "...ssssooSSSBB..",
    "..sssssooSSSSS..",
    ".ssssssssSSSSSS.",
    "sssssssssSSSSSSS",
    "sssssssssssSSSSS",
    ".llllllllllLLLL.",
    ".llwllllollLLLL.",
    ".llwllllollLLLL.",
    ".llllllllllLLLL.",
    ".llllllllllLLLL.",
    ".llollllwllLLLL.",
    ".llollllwllLLLL.",
    ".llllllllllLLLL.",
    ".lllllkklllLLLL.",
    ".llwllkklllLLLL.",
    ".llwllkklllLLLL.",
    ".lllllkklllLLLL.").mark(smoke=(12, 0))

# 1750 to 2026: the church. It is not large: what comes after it is
church = art(
    "...gg............",
    "...S.............",
    "...S.............",
    "..ssS............",
    "..ssS............",
    "..ssS............",
    ".sssSS...........",
    ".sssSS...........",
    ".sssSS...........",
    "ssssSSS..........",
    ".lllLL...........",
    ".lllLL...........",
    ".lkkkL...........",
    ".lkkkL.ssssssSSS.",
    ".lllLLsssssssSSSS",
    ".lllLLsssssssSSSS",
    ".lllLLsssssssSSSS",
    ".llwLLsssssssSSSS",
    ".llwLLllllllllLLL",
    ".lllLLllllllllLLL",
    ".lllLLllwllollLLL",
    ".lllLLllwllollLLL",
    ".lkkLLllwllollLLL",
    ".lkkLLllllllllLLL",
    ".lkkLLllllllllLLL")

# 1850: brick, and one tall chimney
terrace = art(
    "..bb....bb....bb....bb....BB..",
    "..bb....bb....bb....bb....BB..",
    "..bb....bb....bb....bb....BB..",
    "rrrrrrrrrrrrrrrrrrrrrrrrrrRRRR",
    "rrrrrrrrrrrrrrrrrrrrrrrrrrRRRR",
    "rrrrrrrrrrrrrrrrrrrrrrrrrrRRRR",
    "bbbbbbbbbbbbbbbbbbbbbbbbbbBBBB",
    "bobbobbobbobbGbbGbbGbbGbboBBBB",
    "bobbobbobbobbGbbGbbGbbGbboBBBB",
    "bbbbbbbbbbbbbbbbbbbbbbbbbbBBBB",
    "bkbbGbbkbbGbbkbbobbkbbobbkBBBB",
    "bkbbGbbkbbGbbkbbobbkbbobbkBBBB",
    "bkbbbbbkbbbbbkbbbbbkbbbbbkBBBB").mark(smoke=(8, 0))
gasometer = art(
    "iiiiiiiiiiiiiiiiiiIIIIIII",
    "i.....i.....i.....I.....I",
    "i.....i.....i.....I.....I",
    "i.....i.....i.....I.....I",
    "i.....i.....i.....I.....I",
    "i.....i.....i.....I.....I",
    "i.....i.....i.....I.....I",
    "iiiiiiiiiiiiiiiiiiIIIIIII",
    "i.....iaaaaaiaaaaaI.....I",
    "i..aaaiaaaaaiaaaaAIAAA..I",
    "iaaaaaiaaaaaiaaaaAIAAAAAI",
    "iaaaaaiaaaaaiaaaaAIAAAAAI",
    "iaaaaaiaaaaaiaaaaAIAAAAAI",
    "iaaaaaiaaaaaiaaaaAIAAAAAI",
    "iiiiiiiiiiiiiiiiiiIIIIIII",
    "iaaaaaiaaaaaiaaaaAIAAAAAI",
    "iaaaaaiaaaaaiaaaaAIAAAAAI",
    "iaaaaaiaaaaaiaaaaAIAAAAAI",
    "iaaaaaiaaaaaiaaaaAIAAAAAI",
    "iaaaaaiaaaaaiaaaaAIAAAAAI",
    "iaaaaaiaaaaaiaaaaAIAAAAAI")
mill = art(
    "............................",
    ".......................bBB..",
    "......................aaaAA.",
    ".......................bBB..",
    ".......................bBB..",
    "...r...................bBB..",
    "..rrR..................bBB..",
    ".rrrRR.................bBB..",
    "rrrrRRR................bBB..",
    ".bbbBB.................bBB..",
    ".bbbBB.................bBB..",
    ".bbGBB.................bBB..",
    ".bbGBB.................bBB..",
    ".bbbBB.................bBB..",
    "rrrrrrrrrrrrrrrrRRRR...bBB..",
    "bbbbbbbbbbbbbbbbBBBB...bBB..",
    "bbbbbbbbbbbbbbbbBBBB...bBB..",
    "bbobbobbGbbGbbGbBBBB...bBB..",
    "bbobbobbGbbGbbGbBBBB...bBB..",
    "bbbbbbbbbbbbbbbbBBBB...bBB..",
    "bbbbbbbbbbbbbbbbBBBB..bbbBB.",
    "bbobbobbGbbGbbGbBBBB..bbbBB.",
    "bbobbobbGbbGbbGbBBBBBBbbbBB.",
    "bbbbbbbbbbbbbbbbBBBBBBbbbBB.",
    "bbbbbbbkkbbbbbbbBBBBBBbbbBB.",
    "bbbbbbbkkbbbbbbbBBBBBBbbbBB.",
    "AAAAAAAkkAAAAAAABBBBBBbbbBB.").mark(steam=(24, 0))

# 1950: pastel and chrome
motel = art(
    "xxxxx...........................",
    "xKKKx...........................",
    "xKKKx...........................",
    "xKKKx...........................",
    "xxxxx...........................",
    "..H.............................",
    "..H...hhhhhhhhhhhhhhhhhhhhhHHHHH",
    "..H....eeeeeeeeeeeeeeeeeeeeEEEE.",
    "..H....eeeeeeeeeeeeeeeeeeeeEEEE.",
    "..H....ekewweekeooeekewweekEEEE.",
    "..H....ekewweekeooeekewweekEEEE.",
    "..H....ekeeeeekeeeeekeeeeekEEEE.",
    "..H....ekeeeeekeeeeekeeeeekEEEE.")
slab = art(
    "....HhhH....................",
    "....HHHH..........HHH.......",
    "....HHHH..........HHH.......",
    "eeeeeeeeeeeeeeeeeeeeeeeEEEEE",
    "mwmomwmwmomomomomwmomwmMMMMM",
    "mmmmmmmmmmmmmmmmmmmmmmmMMMMM",
    "eeeeeeeeeeeeeeeeeeeeeeeEEEEE",
    "mwmomomomwmomwmomomomomMMMMM",
    "mmmmmmmmmmmmmmmmmmmmmmmMMMMM",
    "eeeeeeeeeeeeeeeeeeeeeeeEEEEE",
    "mwmwmwmomwmomwmomwmomwmMMMMM",
    "mmmmmmmmmmmmmmmmmmmmmmmMMMMM",
    "eeeeeeeeeeeeeeeeeeeeeeeEEEEE",
    "momwmomomomomwmwmwmomomMMMMM",
    "mmmmmmmmmmmmmmmmmmmmmmmMMMMM",
    "eeeeeeeeeeeeeeeeeeeeeeeEEEEE",
    "momomwmwmwmomomomomomomMMMMM",
    "mmmmmmmmmmmmmmmmmmmmmmmMMMMM",
    "H...H...H...H...H...H...H..H",
    "H...H...H...H...H...H...H..H")
tower = art(
    "......H......",
    "......H......",
    "......H......",
    "....hhhhE....",
    "....eeeeE....",
    "....eeweE....",
    "....eeeeE....",
    "..hhhhhhhEE..",
    "..eeeeeeeEE..",
    "..eewewewEE..",
    "..eeeeeeeEE..",
    "..eeweweoEE..",
    "..eeeeeeeEE..",
    "..eewewewEE..",
    "..eeeeeeeEE..",
    "hhhhhhhhhhEEE",
    "eeeeeeeeeeEEE",
    "eeoeweweweEEE",
    "eeeeeeeeeeEEE",
    "eeweoeweweEEE",
    "eeeeeeeeeeEEE",
    "eeweweweweEEE",
    "eeeeeeeeeeEEE",
    "eeweweoeweEEE",
    "eeeeeeeeeeEEE",
    "eeweweweweEEE",
    "eeeeeeeeeeEEE",
    "eeweweweweEEE",
    "eeeeeeeeeeEEE").mark(blink=(6, 0))

# 2026: dark glass and white frames, or by day they are gone in a pale sky
grove = art(            # homes with trees on every floor
    ".........111..........",
    "........111222........",
    "........111222....2...",
    "....1.111111222...22..",
    "...vvvvvvvvvvvvVVVVV..",
    "....vv5555v15555VV....",
    "....vv1515v15255VV....",
    "..vvvvvvvvvvvvvVVVV...",
    "....vv5o55v55o55VV2...",
    "....vv1o15v55o55VV22..",
    "...vvvvvvvvvvvvVVVVV..",
    "....vv5515v55555VV....",
    "....vv1115v11225VV....",
    "..vvvvvvvvvvvvvVVVV...",
    "....vv5j15v55j55VV2...",
    "...11v5j15v55j25VV2...",
    "...vvvvvvvvvvvvVVVVV..",
    "....vv5515v15255VV....",
    "....1v5515v15255VV....",
    "..vvvvvvvvvvvvvVVVV...",
    "....vv5o55v15j55VV....",
    "...1vv5o15v15j55VV2...",
    "...vvvvvvvvvvvvVVVVV..",
    "...1vv5155v55555VV2...",
    "...1vv5115v51525VV2...",
    "..vvvvvvvvvvvvvVVVV...",
    "....vv5j55v55j55VV....",
    "....vv1j15v15j55VV....",
    "...vvvvvvvvvvvvVVVVV..",
    "....vv5555v55555VV....",
    "....vv5555v55555VV....")
downtown = art(
    "..............H...............",
    "..............H...............",
    ".........vvvvvvvvVVVV.........",
    ".........vvvvvvvvvvvv.........",
    "6vv......644444445555.........",
    "644vv....6444j444J55j.........",
    "64444vv..644444445555.........",
    "6444444vv6444444jj555.........",
    "vvvvvvvvv644444445555.........",
    "64444445564444444555j.........",
    "644444j55vvvvvvvvVVVV.........",
    "6444444556J444j445555.........",
    "644jj4455644444445555.111..22.",
    "6444444556444j444555j111112222",
    "6j4444jj5644444445555vvvvvvvvv",
    "6444444556j4j4J445555444444555",
    "644444455644444445555j44444555",
    "644444455vvvvvvvvVVVV444444555",
    "644J44455644444445555j4444455j",
    "644444455644444445555444444555",
    "6444444556444444455554444jjJ55",
    "64444445564444444J555444444555",
    "6444j4jJ5644444445555444j44J55",
    "644444455644j4j4jj555444444555",
    "644J44j55vvvvvvvvVVVV444444j55",
    "6444444556jJ4j4445555444444555",
    "6444j44j5644444445555444444555",
    "6444444556J4444445555444444555",
    "6j444445J644444445555444444jJj",
    "644444455644jj4j45j55444444555",
    "644444455644444445555444444555").mark(blink=(14, 0))
shard = art(
    "......6........",
    "......6.5......",
    "......6.5......",
    "......645......",
    "......645......",
    "......645......",
    ".....64455.....",
    ".....64455.....",
    ".....64j55.....",
    ".....64455.....",
    ".....64455.....",
    "....6644555....",
    "....6644555....",
    "....6644555....",
    "....66J4555....",
    "....6644555....",
    "...664j4jjJ5...",
    "...664444555...",
    "...66444455j...",
    "...664444555...",
    "...664J44jj5...",
    "..66444445555..",
    "..66jjjjj5555..",
    "..66444445555..",
    "..6644j445J55..",
    "..66444445555..",
    ".66j4444455j55.",
    ".6664444455555.",
    ".666j444455JJ5.",
    ".6664444455555.",
    ".6664444455555.",
    "666444444455555",
    "666444444455555",
    "666444444455555",
    "666444444455555")

# 2150: stems that open into gardens, white in the sun and deep in the shade, and light: a veil, rings, a beam, and the church kept as a thing of light
twins = art(
    "...1...1...2.................",
    "...1...111.222...............",
    "...1.11111.2222..............",
    "...111111112222..............",
    ".111111111222222.............",
    "zzzzzzzzzzzz77777............",
    ".CCCCCCCCCCCCCCC.............",
    "..3737373738383..............",
    "....777777888.....1...1......",
    "......zzz77.......1...1......",
    ".......zz7.......11.1.1..22..",
    ".......z37....11.11.1.1.222..",
    ".......778...111111111222222.",
    ".......378..77zzzzzzzzzz77777",
    ".......778...CCCCCCCCCCCCCCC.",
    ".......z37....3737373738383..",
    ".......zz7......777777888....",
    ".......3z7........zzz77......",
    ".......zz7.........zz7.......",
    ".......z37.........z37.......",
    ".......zz7.........zz7.......",
    ".......3z7.........3z7.......",
    ".......zz7.........zz7.......",
    ".......z37.........z37.......",
    ".......zz7.........zz7.......",
    ".......3z7.........3z7.......",
    ".......zz7.........zz7.......",
    ".......zz7.........z37.......",
    ".......zz7.........zz7.......",
    "......77777.......7z777......")
arch = art(
    ".............1........2..............",
    "..........1..11..1....2..2...........",
    ".........11.111111111222222..........",
    "......1.1111zzzzzzzz7777722222.......",
    "......11zzzzzzzzzzzz77777777722......",
    "....11zzzzzzzzzzzzzz7777777777722....",
    "....zzzzzzzzzzzzzzzz7777777777777....",
    "..zzzzzzzzzzzzzz7777877777777777777..",
    ".zzzzzzzzzzzzz7777778887777777777777.",
    ".zzzzzzzzzzz7777.....888877777777777.",
    "zzzzzzzzzzz777..0.C.C..88877777777777",
    "zzzzzzzzzzz7..0.C.C.0.C..877777777777",
    "zzzzzzzzzz7.0.C.C.0.C.C.0.87777777777",
    "zzzzzzzzz77.C.C.0.C.C.0.C.88777777777",
    "zzzzzzzzz7..C.0.C.C.0.C.C..8777777777",
    "zzzzzzzz7.C.0.C.C.0.C.C.0.C.877777777",
    "zzzzzzzz7.0.C.C.0.C.C.0.C.C.877777777",
    "zz3zzzzz..C.C.0.C.C.0.C.C.0..77777377",
    "zzzzzzz7C.C.0.C.C.0.C.C.0.C.C87777777",
    "zzzzzzz7C.0.C.C.0.C.C.0.C.C.087777777",
    "zz3zzzz.0.C.C.0.C.C.0.C.C.0.C.7777377",
    "zzzzzz7.C.C.0.C.C.0.C.C.0.C.C.8777777",
    "zzzzzz7.C.0.C.C.0.C.C.0.C.C.0.8777777",
    "zz3zzz..0.C.C.0.C.C.0.C.C.0.C..777377",
    "zzzzzz..C.C.0.C.C.0.C.C.0.C.C..777777",
    "zzzzzz..C.0.C.C.0.C.C.0.C.C.0..777777",
    "zz3zzz..0.C.C.0.C.C.0.C.C.0.C..777377",
    "zzzzzz..C.C.0.C.C.0.C.C.0.C.C..777777",
    "zzzzzz..C...C...0...C...C...0..777777",
    "zzzzzz..0...C...C...0...C...C..777777")
cup = art(            # the beam goes up to the clock
    "................W................",
    "................W................",
    "................W................",
    "................O................",
    "................W................",
    "................W................",
    "................W................",
    "................W................",
    "................W................",
    "................W................",
    "................O................",
    "................W................",
    "................W................",
    "................W................",
    "................W................",
    "................W................",
    "................W................",
    "................O................",
    "................W................",
    "................W................",
    "................W................",
    "................W................",
    "................W................",
    "................W................",
    "................O................",
    "................W................",
    "................W................",
    "................W................",
    "................W................",
    "................W................",
    "................W................",
    ".......1.....1..1.1....2.........",
    ".......1...1.1..1.1...22.2..2....",
    "...1.1.1...1.1..1.1...22222.2....",
    ".1.111.11111111.111...22222.22.2.",
    ".1111111111111111111122222222222.",
    "zzzzzzzzzzzzzzzzzzzzzzzz777777777",
    ".CCCCCCCCCCCCCCCCCCCCCCCCCCCCCCC.",
    "..37373737373737373737383838383..",
    "....7777777777777777778888888....",
    "......777777777777777888888......",
    "........77777777777788888........",
    "..........7777777778888..........",
    "............zzzzzz777............",
    ".............zzzz777.............",
    ".............zzz3777.............",
    ".............zzzz777.............",
    ".............zz3z777.............",
    "........99999zzzz77799999........",
    "......99.....zzz3777.....99......",
    "........99999999999999999........",
    ".............zz3z777.............",
    ".............zzzz777.............",
    ".............zzz3777.............",
    ".............zzzz777.............",
    "..........999zz3z777999..........",
    "........99...zzzz777...99........",
    "..........9999999999999..........",
    ".............zzzz777.............",
    ".............zz3z777.............",
    ".............zzzz777.............",
    ".............zzz3777.............",
    ".............zzzz777.............",
    "............777z77777............")
light_spire = art(            # the church again, half as large once more. It is written out of its base
    ".....999...................",
    ".....9W9...................",
    ".....99....................",
    ".....99....................",
    ".....99....................",
    "....9009...................",
    "....9..9...................",
    "....9009...................",
    "....9..9...................",
    "....9009...................",
    "..99....99.................",
    "..90000009.................",
    "..9......9.................",
    "..90000009.................",
    "..9......9.................",
    "990000000099...............",
    "..9......9.................",
    "..90000009.................",
    "..9......9.................",
    "..90000009.................",
    "..9......9.................",
    "..90000009..99999999999999.",
    "..9......9..9............9.",
    "..9000000099000000000000009",
    "..9.......................9",
    "..9000000000000000000000009",
    "..9.......................9",
    "..9000000000000000000000009",
    "..9..WW...................9",
    "..900WW00000000000000000009",
    "..9..WW...................9",
    "..9000000000000000000000009",
    "..9..........WW...........9",
    "..90000000000WW000000000009",
    "..9..........WW...........9",
    "..90000000000WW000000000009",
    "..9..........WW...........9",
    "..9000000000000000000000009",
    "..9.......................9",
    "..9999999999999999999999999",
    "...........................",
    "..........OOOOOOO..........",
    "........zzzzzzz7777........",
    "........zzzzzzz7777........").mark(light=(11, 41))

piece('SKY', 0, hut, stakes, well, hall, wood)
piece('SKY', 1, hut, cottages, farm, inn, church)
piece('SKY', 2, hut, terrace, gasometer, mill, church)
piece('SKY', 3, hut, motel, slab, tower, church)
piece('SKY', 4, hut, grove, downtown, shard, church)
piece('SKY', 5, hut, twins, arch, cup, light_spire)

piece('SKY_CREW', ALL, Drawing(3, 3).rect(0, 0, 2, 0, (250, 206, 70)).rect(0, 1, 2, 2, (222, 117, 82)), Drawing(3, 3).rect(0, 0, 2, 0, (250, 206, 70)).rect(0, 1, 2, 1, (222, 117, 82)).rect(0, 2, 0, 2, (222, 117, 82)).rect(2, 2, 2, 2, (222, 117, 82)))

# ---- What lifts the pieces, with the yellow stripe of the crew. The mast is left of the middle: it stands at the wall
piece('SKY_CRANE', 0, art("......P.", ".....pP.", "....p.pi", "...p..pi", "..p...pi", ".p...ccc", "......p.", ".....yy.", ".....p.p", "....p..p", "....p..p", "...p...p"))
piece('SKY_CRANE', 1, art("......pppp", "...pppi..i", "ppp.P....i", "...PP...aA", "..P.P...aA", ".P..P.....", "....P.....", "...yyy....", "..pPPPp...", ".pP.P.Pp..", ".pPPPPPp..", ".pP.P.Pp..", "..pPPPp...", "....P.....", "...PPP....", "..P.P.P..."))
derrick = art("...........I", ".........IIi", ".......II..i", ".....II....i", "...II.....ii", "..I......bbb", "..I......BBB", "..I.........", ".yyy........", ".iii........", ".iiI........", ".iiI........")
piece('SKY_CRANE', 2, Drawing(12, 18).put(derrick).rect(2, 12, 2, 17, IRONS[1]).rect(1, 14, 3, 14, IRONS[0]).rect(1, 17, 3, 17, IRONS[1]))
lattice = Drawing(16, 26).rect(3, 2, 3, 25, CHROME[1]).rect(5, 2, 5, 25, CHROME[1]).rect(0, 3, 15, 3, YELLOW).rect(4, 0, 4, 2, CHROME[1]).rect(0, 4, 1, 5, TAR).rect(13, 4, 13, 7, TAR).rect(12, 8, 14, 9, ROSE[0]).rect(12, 10, 14, 10, ROSE[1])
for y in range(5, 25, 3):
    lattice.rect(4, y, 4, y, CHROME[0])
piece('SKY_CRANE', 3, lattice)
piece('SKY_CRANE', 4, Drawing(20, 32).rect(4, 0, 4, 31, CHROME[1]).rect(0, 2, 19, 2, YELLOW).rect(0, 3, 1, 4, DARK).rect(5, 3, 5, 4, DARK).rect(15, 3, 15, 7, DARK).rect(13, 8, 17, 8, RENDER[0]).rect(13, 9, 17, 11, GLASSY[0]).rect(17, 9, 17, 11, GLASSY[1]))
piece('SKY_CRANE', 5, art("q.q..q.q", ".y....y.", ".C....C.", ".C....C.", "zzzzzzZZ", ".zzzzZZ."))

# ---- What flies. The geese are there in every age, but only by day (world_tree.c)
GOOSE = {"b": (44, 48, 64), "w": (66, 72, 92)}         # dark, or by night they are stars
geese = Drawing(15, 7).rows(0, 0, ("w.b..........", ".b...w.b.....", "......b...w.b", "...........b.", ".....w.b.....", "......b......"), GOOSE)


def the_balloon():
    """The one thing of 1750 one waits for: blue and gold, its fire always lit, and by night that shines up into the lower half of it"""
    cloth = {"blue": ((66, 118, 206), (44, 82, 160)), "gold": ((250, 202, 88), (206, 152, 62))}                    # in the light, on the far side
    lit = {"blue": (glow((74, 128, 214)), glow((52, 92, 172))), "gold": (glow((255, 210, 100)), glow((222, 168, 72)))}
    a = Drawing(15, 20)
    for y, half in enumerate((3, 5, 6, 7, 7, 7, 7, 7, 6, 5, 4, 3, 2)):
        for i in range(-half, half + 1):
            u = abs(i) / (half + .5)
            stripe = "gold" if u < .22 or .6 < u < .9 else "blue"
            a.rect(7 + i, y, 7 + i, y, (lit if y - abs(i) // 2 > 4 else cloth)[stripe][i > half * .4])
    a.rect(5, 13, 9, 13, GOLD).rect(5, 14, 5, 16, POLE[1]).rect(9, 14, 9, 16, POLE[1])
    a.rect(7, 14, 7, 14, FLAME_HOT).rect(6, 15, 8, 15, FLAME).rect(7, 15, 7, 15, FLAME_HOT)
    return a.rect(5, 17, 9, 17, CUT).rect(5, 18, 9, 19, POLE[0]).rect(8, 18, 9, 19, POLE[1])


balloon = the_balloon()
# The kite of 1850: somebody down in the town has the other end of the string
kite = Drawing(15, 21).rows(0, 0, (
    "..........w....",
    ".........wwr...",
    "........wwwrr..",
    ".......wwwwrrr.",
    "......wwwwwrrrr",
    ".......rrrrwww.",
    "........rrrww..",
    "........rrrww..",
    ".........rrw...",
    ".........rrw...",
    "..........w....",
    ".........l.....",
    ".......rll.....",
    "........lr.....",
    ".......l.......",
    ".....rll.......",
    "......lr.......",
    ".....l.........",
    "....l..........",
    "..ll...........",
    "ll............."), {"w": (248, 238, 212), "r": (214, 62, 58), "l": (196, 200, 206)})
plane = Drawing(14, 7).rows(0, 0, ("......hhhhhh..", "eE.....H..H...", "eeE....H.oH..H", "eeeeeeeeeeeeeH", ".EEmmmmmmmeeeH", "......hhhhhh..", "........K..K.."), KEY)
parcel = Drawing(9, 6).rows(0, 0, ("vvv...vvv", ".q.....q.", ".qqqjqqq.", "...ppp...", "...pyp...", "...ppp..."), KEY)
airship = Drawing(16, 10).rows(0, 0, ("....1.11..1.....", "...111111122....", "..zzzzzzzzzzZ...", ".zzzzzzzzzzzzZZ.", "zzzzzzzzzzzzzZZZ", ".CCCCCCCCCCCCCC.", "..zzzzzzzzzZZZ..", ".....3z3z3Z....."), KEY)
for age, other in ((1, balloon), (2, kite), (3, plane), (4, parcel), (5, airship)):       # every second time it is not the geese
    piece('SKY_FLYER', age, geese, other)
piece('SKY_FLYER', 0, geese)
