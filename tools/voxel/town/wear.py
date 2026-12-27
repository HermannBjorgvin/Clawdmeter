"""What happens when nobody works for some days: nature takes the made things back. It has no age, so this is one set for all
six, in the world's own greens. A garden gone wild, not a ruin: nothing broken, no grey, no brown, and flowers in it.

WEEDS  four sizes: a tuft for the joints of the lane, poppies, foxgloves, and a sapling for the garden path
IVY    0 climbs, from the foot of a wall: prop_built says how high, so it fits every house. 1 to 3 hang down from an eaves,
       shorter and longer. All are narrow, those that hang 5 wide, to go between a window and a door
NEST   on the letter box. 0 she sits, 1 she looks at you, both by day; 2 she sleeps"""
from town_kit import *  # noqa: F403

SHADE = OAK_LEAVES[1]
KEY = {
    'd': SHADE, 'm': GRASS[0], 'l': GRASS[1], 'h': GRASS[2],                                # leaves, from the shade into the sun
    'r': RED, 'R': RED_DARK, 'k': BLACK,                                                    # the poppies
    'p': (206, 118, 180), 'q': PURPLE, 'v': PINK,                                           # the foxgloves
    'w': IVORY, 'W': IVORY_DARK, 'y': (244, 228, 140),                                      # a birch's stem, a daisy's eye
    'b': (96, 152, 214), 'B': (58, 100, 164), 's': STRAW, 'S': STRAW_DARK,                  # the blue tit and her nest
}


def letters(*rows):
    return Drawing(len(rows[0]), len(rows)).rows(0, 0, rows, KEY)


tuft = letters('..h....',
               'h.h.l..',
               'l.hml.m',
               'lmhmllm')
poppies = letters('..rr.....',
                  '.rrrr....',
                  '.rkRr.rr.',
                  '..RR.rrrr',
                  '..m..rkRr',
                  'h.m.l.RR.',
                  'h.mml.m.h',
                  'lhmmlhmml',
                  'lhmmlhmml')
foxgloves = letters('...v......',
                    '...p......',
                    '..ppq.....',
                    '...pq..v..',
                    '..vpp..p..',
                    '..ppqp.pq.',
                    '...pvp.pp.',
                    '.vppq.vpq.',
                    '.ppqpv.ppv',
                    '..ppqp.pqp',
                    '...m..vpp.',
                    'h..m.l..m.',
                    'hl.mll..mh',
                    'llmmllmmhl',
                    'mllmlmlmlm')
sapling = letters('.....hh......',
                  '...hhhhl.....',
                  '..hhlhllm....',
                  '..hllllhhl...',
                  '.hhlmllhlll..',
                  '.hlllmllllm..',
                  'hhllhhlmllhh.',
                  'hlllhllllhhlm',
                  '.lmllllmlllmm',
                  '..mmlWmmllmm.',
                  '....mwm.mm...',
                  '.....w.......',
                  '.....w..h....',
                  '.....Wll.....',
                  '.....w.......',
                  '.w...w....w..',
                  'wyw..w.h.wyw.',
                  '.wh.lW.hl.w.l',
                  '.lhmlwmhlmlml')
piece('WEEDS', ALL, tuft.sway(.4), poppies.sway(.8), foxgloves.sway(1), sapling.sway(1.2))


def bloom(a, *where):
    for x, y in where:
        a.rect(x - 1, y, x + 1, y, KEY['v']).rect(x, y - 1, x, y + 1, KEY['v']).rect(x, y, x, y, KEY['y'])
    return a


climbs = letters('...h...',
                 '..hl...',
                 '..lmd..',
                 '...dhl.',
                 '...dlm.',
                 '..hd...',
                 '.hll...',
                 '.lmd...',
                 '..mdhl.',
                 '...hllm',
                 '..hdlm.',
                 '.hlldm.',
                 'hllmd..',
                 '.lmhl..',
                 '..dhllm',
                 '.hdllm.',
                 'hllmmd.',
                 'llmdhl.',
                 '.mmhllm',
                 '.hldlmm',
                 'hllmdm.',
                 'llmmhld',
                 '.mhdllm',
                 'hlllmdm',
                 'lllmhlm',
                 'mlmmllm')
short = letters('hlmhl',
                'lmhlm',
                '.mdl.',
                '..h..',
                '..m..')
middle = letters('hlmhl',
                 'lmdlm',
                 'mhldm',
                 'hllm.',
                 '.lmdh',
                 '..dll',
                 '.hdm.',
                 '.lm..',
                 '..m..')
long = letters('hlmhl',
               'lmdlm',
               'mhldm',
               '.llmh',
               'hdmdl',
               'll.dm',
               'lmhd.',
               '.dhl.',
               '.dlm.',
               'hld..',
               'lmd..',
               '..hl.',
               '..lm.',
               '..m..')
piece('IVY', ALL, bloom(climbs, (2, 6), (5, 14), (1, 20)), short, bloom(middle, (1, 3)), bloom(long, (3, 4), (2, 10)))

# As small as the robin on the monument: one finds her
NEST = ('sSssSsSs',
        '.SsSSsS.')
sits = letters('...bbb..',
               '...wkwS.',
               'Bbbyyy..',
               '.Bbyyy..')
looks = letters('..bbb...',
                '.wkSkw..',
                '.byyyb..',
                '.byyyb..')
sleeps = letters('........',
                 '..bbbb..',
                 'BbbwBwS.',
                 '.Bbyyy..')
piece('NEST', ALL, *(Drawing(8, 6).put(b).rows(0, 4, NEST, KEY) for b in (sits, looks, sleeps)))
