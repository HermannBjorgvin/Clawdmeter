"""CREW: the small ones who build. painter(0) and painter(1) are the official Micro Painter, the only two drawings there
are of him; what he wears and holds is ours. His hand is where it held the brush: straight out when a blow lands, up
when he lifts. Who builds wears a yellow hard hat in every age, the foreman's is white; nobody else has one, and nobody
while he eats. All of them look to the right; the renderer turns them round.

CREW        0 the tool is down, 1 he has lifted it, 2 the blow lands. Each age has its tool and something to use it on
CREW_CARRY  walks with a load, which gives a little at every step
CREW_WAIT   stands where they build, or walks there and back, with his lunch
CREW_LUNCH  sits down where he is and eats it, his hat off
CREW_REST   takes the hat off and fans himself with it
CREW_STAYED the one who stayed when all have gone: fresh flowers
CREW_FREE   has nothing to build: 0 he stands there, 1 an arm up
FOREMAN     the white hat, and the plan of what they build"""
from town_kit import *  # noqa: F403

KEY = {
    'o': (222, 117, 82),                                                                    # his hand
    'w': WOOD, 'W': WOOD_DARK, 'b': BARK_LIGHT, 'B': BARK, 'l': CHALK, 'c': SAND,           # wood, a chip of it
    's': (188, 188, 196), 'S': (226, 230, 236), 'i': STEEL_DARK, 'I': STEEL, 'g': IRON,     # metal
    'k': (176, 180, 188), 'a': (214, 170, 80), 'v': WHITE, 'm': (150, 152, 158),            # chrome, brass, steam, mortar
    't': (168, 220, 200), 'T': (118, 176, 160), 'e': (244, 236, 208), 'E': (212, 200, 168), # mint, cream
    'n': (52, 56, 64), 'u': (240, 240, 236), 'U': (196, 198, 200), 'x': (150, 118, 92),     # anthracite, render, cedar
    'L': glow((220, 236, 255)), 'G': glow((110, 240, 150)),                                 # LED, green dots
    'f': glow((150, 255, 200)), 'F': (96, 176, 160), 'y': glow((120, 236, 250)),            # living light, its trail
    'p': (244, 240, 248), 'P': (206, 204, 222),                                             # pearl
    'q': PLASTER, 'Q': PLASTER_DARK, 'j': (58, 96, 160), 'J': (44, 74, 128),                # paper, blueprint
    'z': MILL_STONE, 'Z': (180, 176, 166), '1': GRASS[1], '2': GRASS[2], '3': PINK, '4': PURPLE_LIGHT, '5': SPRAY,
    'r': RED, 'R': RED_DARK, '9': (255, 226, 110),
}
YELLOW = HAT_KEY
WHITE_HAT = {'y': (238, 238, 234), 'Y': (255, 255, 255), 'h': (186, 188, 196)}


def him(f=0, hat=YELLOW, over=0, jump=0, under=0):
    """over: rows of room above him, under: he sits so high, jump: so far the hat is off his head"""
    a = Drawing(16, 15 + over + under).put(painter(f), 0, over)
    return a.rows(0, over + 2 - jump, HARD_HAT, hat) if hat else a


def hand(a, y, *rows, x=9):
    """from there to the right of him, in the letters of KEY; y as in the drawing without room above"""
    return a.rows(x, y, rows, KEY)


# ---- At work
# 0 is quiet: there he also stands when he takes a breath. 1 up, 2 it lands: chips fly and the hat jumps
axe = [hand(him(0), 9, '....ss.', 'owwwss.', '...SSSS', '.lb..bl', '.bB..Bb', '.bB..Bb'),
       hand(him(1), 3, '....sS.', '...wssS', '...wssS', '..w.sS.', '..w....', '.w.....', 'o......', '.......', '.......', '.llllll', '.bBbbBb', '.bBbbBb'),
       hand(him(0, jump=1), 6, '..c....', '......c', '.c.....', '....ss.', 'owwwss.', '...SSSS', '..lb.bl', '..bB.Bb', '..bB.Bb')]
hammer = [hand(him(0), 8, '...iiI.', '...iiI.', 'owwiiI.', '....S..', '.eeeeee', '.xx..xx', '.xx..xx'),
          hand(him(1), 3, '...iiiI', '...iiiI', '....w..', '...w...', '..w....', '.w.....', 'o......', '....S..', '....S..', '.eeeeee', '.xx..xx', '.xx..xx'),
          hand(him(0, jump=1), 7, '..9...9', '...iiI.', '...iiI.', 'owwiiI.', '..9.S.9', '.eeeeee', '.xx..xx', '.xx..xx')]
spanner = [hand(him(0), 9, '...II..', 'oIIIaaa', '...IIa.', '...gggg', '....gg.', '...gggg'),
           hand(him(1), 2, '....I.I', '....I.I', '....III', '....II.', '...II..', '..II...', '.II....', 'o......', '....aaa', '.....a.', '...gggg', '....gg.', '...gggg'),
           hand(him(0), 3, '....vv.', '...vvvv', '...vvvv', '....vv.', '.....v.', '.......', '...II..', 'oIIIaaa', '...IIa.', '...gggg', '....gg.', '...gggg')]
trowel = [hand(him(0), 9, '..w....', 'owwkkkk', '.mmmmmm', '.ttttTT', '.tTtTtT', '.ttttTT'),
          hand(him(1), 4, '...mm..', '..mmmm.', '..kkkkk', '..w....', '.w.....', 'o......', '.......', '.......', '.ttttTT', '.tTtTtT', '.ttttTT'),
          hand(him(0), 7, '......m', '.m.....', '..w....', 'owwkkkk', 'mmmmmmm', '.ttttTT', '.tTtTtT', '.ttttTT')]
tablet = [hand(him(0), 7, '..nnnnn', '..nGnnn', '..nGnGn', 'oonGGGn', '..nnnnn', '.uuuuUU', '.uuuuUU', '.uuuuUU'),
          hand(him(1), 4, '..nnnnn', '..nnnnn', '..nnnGn', '..nGnGn', '..nnnnn', 'oo.....', '.......', '.......', '.......', '.uuuuUU', '.uuuuUU'),
          hand(him(0), 7, '..nnnnn', '..nGGGn', '..nGGGn', 'oonGGGn', '..nnnnn', '.LLLLLL', '.uuuuUU', '.uuuuUU')]
stick = [hand(him(0), 10, 'onffff.').rows(0, 9, 'onfff', KEY),
         hand(him(1), 3, '.....f.', '....f..', '....f..', '...f...', '..f....', '.n.....', 'o......').rows(0, 3, 'ffffnno', KEY),
         hand(him(0), 4, '....F..', '.....F.', '.....F.', '......F', '......F', '.......', 'onffff.').rows(0, 9, 'onfff', KEY)]
for age, frames in enumerate((axe, hammer, spanner, trowel, tablet, stick)):
    piece('CREW', age, *frames, every=(420, 400, 520, 480, 560, 440)[age])


# ---- With a load
def load(f, over, *rows, x=0, hat=YELLOW):
    """on his hat; at every other step it gives"""
    return him(f, over=over, hat=hat).rows(x, over + 2 - len(rows), rows, KEY)


LOG = ('.bbbbbbbbbbbll.', 'bbBBbbbBBbbblwl', 'BBBbbbBBBbbblll', '.BBBBBBBBBBBll.')
piece('CREW_CARRY', 0, load(0, 3, *LOG), load(1, 3, *LOG, ''), every=330)
# On his shoulder: on the hat it was a chef's
SACK = ('.qqqqq..', 'qqqqqqQc', 'qqqqqqQ.', 'QqqqqQQc', '.QQQQQ..', 'oo......')
piece('CREW_CARRY', 2, *[hand(him(f, over=1), 5 - f, *SACK, x=8) for f in (0, 1)], every=330)
hod = [hand(him(f, over=3), 0, *stones, 'WZzZzzW', '.WzzZW.', '..WWW..', '...w...', '...w...', '..w....', '..w....', '..w....', '.w.....', '.w.....', 'ow.....', '.w.....', '.w.....')
       for f, stones in enumerate((('..zZ...', '.zzZzz.'), ('...zZ..', '.Zzzzz.')))]
piece('CREW_CARRY', 1, *hod, every=330)
bucket = [hand(him(1), 9, 'okkkkk.', drop, '.mmmmm.', '.SkkkI.', '.SkkkI.', '..SkI..') for drop in ('.k...k.', '.k.m.k.')]
piece('CREW_CARRY', 3, *bucket, every=330)
PARCELS = ('xxLxx', 'xxLxx'), ('uuuuuLUU', 'uuuuuLUU', 'UUUUULUU')
piece('CREW_CARRY', 4, load(0, 3, *PARCELS[1], x=1).rows(2, 0, PARCELS[0], KEY), load(1, 3, *PARCELS[1], x=1).rows(4, 0, PARCELS[0], KEY), every=330)
drone = [hand(him(1, over=3), 9, '..f....', '.n.....', 'o......').rows(9, 0, (rotor, '.ppyypp', '...nn..', '.PPPPPP', '.PuuuuP', '.PPPPPP'), KEY) for rotor in ('uuu.uuu', '.u...u.')]
piece('CREW_CARRY', 5, *drone, every=160)

# ---- With his lunch, and eating it
PAILS = (('.......', 'owwb...', '..rrr..', '.rRrrR.', '.rrRrr.'),          # a bundle, a basket, a brass can, a tin with a lid, a paper bag, a ball that keeps warm
         ('.bbb...', 'o..b...', 'bqqqb..', 'bBbBb..', '.BbBb..'),
         ('.aaa...', 'o..a...', '.ggg...', '.aaa...', '.aaa...'),
         ('.kkk...', 'ok.k...', 'rrrrrr.', 'rrkkrr.', 'RRRRRR.'),
         ('.x.x...', 'oxxx...', '.xxxx..', '.x2xx..', '.xxxx..'),
         ('..p....', 'o.p....', '.pppp..', '.yyyy..', '.PPPP..'))
for age, rows in enumerate(PAILS):
    piece('CREW_WAIT', age, hand(him(0), 9, *rows))

SEATS = (('.llllllll.', '.bBbbBbbB.', '.bBbbBbbB.', '.bBbbBbbB.', '.bBbbBbbB.'),       # a stump, a keg, bricks, breeze blocks, a crate, a stone that floats
         ('.WwwwwwwW.', '.IIIIIIII.', '.WwwwwwwW.', '.IIIIIIII.', '.WwwwwwwW.'),
         ('.rrRrrrRr.', '.RrrrRrrr.', '.rrRrrrRr.', '.RrrrRrrr.', '.rrRrrrRr.'),
         ('.tttttttt.', '.tTTttTTt.', '.tTTttTTt.', '.tTTttTTt.', '.tttttttt.'),
         ('.uuuuuuuu.', '.nUUUUUUn.', '.nUUUUUUn.', '.nUUUUUUn.', '.nnnnnnnn.'),
         ('.pppppppp.', '.PPPPPPPP.', '..PPPPPP..', '..........', '...ffff...'))
FOOD = ((('...1..', '.rr1r.', 'orrrr.', '.rrrR.', '..RR..'), ('...1..', '..r1r.', 'o..rr.', '..rrR.', '..RR..')),       # an apple, cheese, something hot, a sandwich, noodles, a bowl of light
        (('.....9', '...999', 'o99E99', '.9E999', '......'), ('......', '...9.9', 'o..E99', '..E999', '......')),
        (('...v..', '..v...', 'oaaaa.', '.aaa.a', '.aaaa.'), ('..v...', '...v..', 'oaaaa.', '.aaa.a', '.aaaa.')),
        (('.bbbbb', '.11111', 'orrrrr', '.eeeee', '.bbbbb'), ('...bbb', '...111', 'o.rrrr', '..eeee', '..bbbb')),
        (('...w.w', '...w.w', 'ouuuuu', '.urruu', '..uuu.'), ('..w.w.', '..w.w.', 'ouuuuu', '.urruu', '..uuu.')),
        (('...f..', '......', 'oyffy.', '.pppp.', '..pp..'), ('......', '..f.f.', 'offyf.', '.pppp.', '..pp..')))
BRICKS = dict(KEY, r=(150, 70, 56), R=(112, 50, 44))
for age in ALL:
    frames = []
    for f in (0, 1):
        a = Drawing(16, 15).rows(0, 10, SEATS[age], BRICKS if age == 2 else KEY).put(him(f, hat=None), 0, -2)
        frames.append(hand(a, 6, *FOOD[age][f]))
    piece('CREW_LUNCH', age, *frames, every=700)

# ---- And in between
fan = [him(0, hat=None), him(1, hat=None)]
SIDE = ('..h.', 'yyh.', 'yyyh', 'Yyyh', 'Yyyh', 'yyyh', 'yyh.', '..h.')
hand(fan[0], 10, 'o').rows(10, 6, [r[::-1] for r in SIDE], YELLOW)
hand(fan[1], 9, 'o').rows(11, 3, [r[::-1] for r in SIDE], YELLOW)
fan[0].rows(1, 3, ('.5...5.', '.......'), KEY)
fan[1].rows(1, 2, ('5.....5', '.......'), KEY)
piece('CREW_REST', ALL, *fan, every=260)

BUNCH = ('.3.4...', '3932.4.', '.3.4944', '..1141.', '...11..')
piece('CREW_STAYED', ALL, *[hand(him(f, hat=None), 5 - f, *BUNCH, 'oo11...', '...1...') for f in (0, 1)], every=450)
piece('CREW_FREE', ALL, hand(him(0, hat=None), 10, 'o'), hand(him(1, hat=None), 9, 'o'))

# ---- The foreman. What is on his plan is the house of that age
PLANS = (('WWWWWW', 'qqqqqq', 'qqWWqq', 'qWWWWq', 'qWWWWq', 'qqqqqQ', 'WWWWWW'),
         ('wwwwww', 'qqggqq', 'qggggq', 'qgqqgq', 'qggggq', 'qqqqqQ', 'wwwwww'),
         ('jvjjvj', 'jvvvvj', 'jvjvvj', 'jvvvvj', 'jvvjvj', 'jvvvvj', 'JJJJJJ'),
         ('jjjjjj', 'jvvvjj', 'jjvjjj', 'vvvvvv', 'vjjvjv', 'vvvvjv', 'JJJJJJ'),
         ('nnnnnn', 'nLLLnn', 'nLnLnn', 'nnLLLn', 'nnLnLn', 'nnLLLn', 'nnnnnn'),
         ('y....y', '..ff..', '.ffff.', 'fyyyyf', '.ffff.', '......', 'yy..yy'))
for age, rows in enumerate(PLANS):
    look = hand(him(0, hat=WHITE_HAT), 10, 'o')
    show = hand(him(1, hat=WHITE_HAT), 9, 'o').rows(0, 8, 'o', KEY)
    piece('FOREMAN', age, look.rows(10, 7, rows, KEY), show.rows(10, 4, rows, KEY), every=900)
