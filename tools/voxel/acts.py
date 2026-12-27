"""Everything he can do. An act has a way in, a loop that may run for as long as
anybody likes, and a way out; each is a list of keys (drawings). What he does
when is decided in world_player.c.

A new act goes at the end of this file: the number of an act is also a die in
world_player.c, so one in the middle changes what he does all day."""
import math

from clawd import ANIMATIONS, GROUND, IDLE, RATES, SKATE, WALK, abacus, aboard, airborne, bench, cells, eight_ways, slip

FOCAL = 440                            # of a round panel (world_glass.c)
AT_HOME, AT_GLASS, ON_THE_WAY = FOCAL / 5, FOCAL / 12, FOCAL / 7       # cells from the camera, where he is 5, 12 and 7 pixels a cell

PLACES = ["NONE", "HOME", "RACE", "SEA", "SKY", "COURT", "CLUB", "CITY", "PITCH", "SERVERS", "OFFICE", "ROOM"]
NONE, HOME, RACE, SEA, SKY, COURT, CLUB, CITY, PITCH, SERVERS, OFFICE, ROOM = range(12)
KINDS = ["TRIP", "GLASS", "HOME", "OTHER"]      # out and about; up to the glass and cheers; something at home; not for him to pick
TRIP, GLASS, AT_HIS_PLACE, OTHER = range(4)
EVENTS = ["NONE", "PRESS", "BEAT", "AFLOAT", "ASHORE", "UP", "DOWN", "SPLASH", "THUD"]
NOTHING, PRESS, BEAT, AFLOAT, ASHORE, UP, DOWN, SPLASH, THUD = range(9)

# He, or the place, is as high as the lines under the numbers of a round panel's
# meters: on the way back there they wait (still_tall in world_change_rings.c).
TALL = {"sailing scene", "cloud", "skateboard", "jumping", "jumping happy", "trumpet", "magnifier", "pointing"}
FOREVER = 1e9

events = [(NOTHING, 0, 0)]
keys = []
acts = []
depth_moves = []                       # (act, segment, ms, ms, cells, cells): to the glass and back


def frames(a, b):
    return list(range(a, b + 1))


def event(kind, x=0, amount=0):
    e = (kind, round(x, 2), round(amount, 2))
    if e not in events:
        events.append(e)
    return events.index(e)


def _event_of(name, f):
    """what happens the moment this frame appears"""
    a = ANIMATIONS[name]
    if name == "basketball":
        ball = cells(name, f, lambda c: c in ((189, 85, 49), (139, 60, 32)))
        if ball:
            xs, ys = [c[0] for c in ball], [c[1] for c in ball]
            if max(ys) >= 36 and max(ys) - min(ys) <= 5:       # flat on the floor
                return event(PRESS, (min(xs) + max(xs)) / 2 - 27)
    if name == "dancing" and f in range(2, 19, 2):
        return event(BEAT, 0, sum(a.holds[g] / RATES[name][g] for g in (f, f + 1)))
    if name == "skateboard" and f == 34:
        return event(THUD)
    if name == "sailing scene" and f in (10, 27):
        return event(AFLOAT if f == 10 else ASHORE)
    if name == "cloud" and f in (4, 33):
        return event(UP if f == 4 else DOWN)
    return 0


def _is_tall(name, f):
    if name == "racing car":
        return 0 < f < 8 or 30 < f < 38
    return name in TALL and f > 0 and not (name == "sailing scene" and f > 32)


def play(name, fs, speed=1.0, ms={}, ground={}, left=False, rates=None, tall=None, land=THUD):
    """keys for these frames of an animation. ms, ground: other than usual, by
    frame; rates: by position; land: what happens when he comes down"""
    a = ANIMATIONS[name]
    out = []
    height = 0
    for i, f in enumerate(fs):
        rate = (rates[i] if rates else RATES[name][f]) * speed
        e = _event_of(name, f)
        if name in ("jumping", "jumping happy"):
            h = airborne(name, f)
            if height > 3 and h <= 1:
                e = event(land)
                height = 0
            if h > 1:
                height = max(height, h)
        out.append(dict(name=name, frame=f, ms=ms.get(f, a.holds[f] / rate), ground=ground.get(f, GROUND[name][f]) * (-1 if left else 1),
                        event=e, left=left, tall=_is_tall(name, f) if tall is None else tall, may_stop=False))
    return out


def stand(ms, tall=None):
    return play(IDLE[0], [IDLE[1]], ms={IDLE[1]: ms}, tall=tall)


def total(ks):
    return sum(k["ms"] for k in ks)


def ms_before(name, f):
    """how long the frames before this one take"""
    return sum(ANIMATIONS[name].holds[g] / RATES[name][g] for g in range(f))


def walk(z0, z1, speed, left=False):
    """on foot, nearer or further: the way is spread evenly over his steps"""
    holds = ANIMATIONS["walking"].holds
    needs = abs(z1 - z0) / (WALK * speed * 1.05)
    fs, f, t = [1], 2, holds[1] / speed
    while t < needs or f != 2:
        fs.append(f)
        t += holds[f] / speed
        f = f + 1 if f < 6 else 2
    ks = play("walking", fs, speed, left=left) + play("walking", [7], ms={7: 160 / speed}, left=left)
    return ks, (0, total(ks) - 60, z0, z1)


def act(name, into, loop, out, place=HOME, hold=0, word="", at=0, speed=200, dur=.7, leave=(-1, 0, 1, 1), depth=(), kind=TRIP, ends=stand(150)):
    """place: where it happens; at: ms into the act when the ground starts to
    turn into it, speed: how fast that spreads, in cells a second, dur: how long
    a block takes, in s. leave: the same for the next place (place, ms into the
    way out, speed, dur). hold: at least so many ms in the loop. ends: he
    stands there at the end, before whatever is next"""

    def looks_like(n, f, g):
        a = ANIMATIONS[n]
        return a.frame(f) == a.frame(g)

    # He may stop at the end of the loop, and at any frame in it that looks just
    # like the one the way out follows on.
    if out:
        name0, f0 = out[0]["name"], out[0]["frame"]
        for i, k in enumerate(loop):
            after = loop[(i + 1) % len(loop)]
            if k["name"] == name0 and ((f0 > 0 and looks_like(name0, k["frame"], f0 - 1)) or
                                       (after["name"] == name0 and looks_like(name0, after["frame"], f0))):
                k["may_stop"] = True
    loop[-1]["may_stop"] = True
    first = len(keys)
    keys.extend(into)
    loop_at = len(keys)
    keys.extend(loop)
    out_at = len(keys)
    keys.extend(out + ends)
    for seg, (t0, t1, z0, z1) in depth:
        depth_moves.append((len(acts), seg, t0, t1, z0, z1))
    acts.append(dict(name=name, word=word, keys=(first, loop_at, out_at, len(keys)), place=place, at=at, speed=speed, dur=dur, leave=leave, hold=hold, kind=kind))


act("WALK", play("walking", [1]), play("walking", frames(2, 6)), play("walking", [7], ms={7: 160}), hold=FOREVER, speed=150, kind=AT_HIS_PLACE)

# ---- Trips. Each has its own spinner word

act("TYPE", play("laptop", frames(0, 11)), play("laptop", frames(12, 14)), play("laptop", frames(15, 22)),
    SERVERS, 7500, "Bootstrapping", speed=150)

act("SKATE", play("skateboard", frames(0, 11)),
    play("skateboard", frames(12, 19) + [20, 21] * 5 + frames(26, 38) + [21, 20] * 3, ground={12: SKATE * ANIMATIONS["skateboard"].holds[12]}),
    play("skateboard", frames(39, 49)), CITY, 7000, "Skedaddling", at=ms_before("skateboard", 1), speed=210, dur=1.1)

_CAR = 2.4                             # so much faster than the drawing: frames and ground by the same factor, so the wheels never skid
_start = play("racing car", frames(0, 7), ms={7: ANIMATIONS["racing car"].holds[7] + 1250})
RACE_LIGHTS_MS = ms_before("racing car", 7) - 150      # the first of the start lights,
RACE_GO_MS = total(_start)                             # and all of them out
act("RACE", _start + play("racing car", frames(8, 14), rates=[.5, .85, 1.2, 1.5, 1.8, 2.05, 2.25], tall=True),
    play("racing car", frames(15, 30), rates=[_CAR] * 16),
    play("racing car", frames(15, 30), rates=[_CAR] * 8 + [_CAR * v for v in (.92, .8, .68, .56, .45, .34, .24, .16)]) +
    play("racing car", frames(31, 39)), RACE, 8000, "Zigzagging", at=150, speed=240, dur=.6)

act("BALL", play("basketball", frames(0, 2)), play("basketball", frames(3, 33)), play("basketball", frames(34, 37)),
    COURT, 4000, "Swooping", dur=.6)

act("SAIL", play("sailing scene", frames(0, 13)), play("sailing scene", frames(14, 24)), play("sailing scene", frames(25, 35)),
    SEA, 14000, "Undulating", at=ms_before("sailing scene", 7), speed=125, dur=.8,
    leave=(HOME, sum(ANIMATIONS["sailing scene"].holds[25:27]), 170, .6))

_down = play("cloud", frames(29, 43))
act("FLY", play("cloud", frames(0, 18)), play("cloud", frames(19, 28)), _down,
    SKY, 8000, "Levitating", at=ms_before("cloud", 4), speed=150, dur=.9, leave=(HOME, total(_down) - 950, 280, .8))

act("KICK", play("soccer", frames(0, 4)), play("soccer", frames(5, 31)), play("soccer", frames(32, 49)),
    PITCH, 4000, "Scampering", dur=.6)

act("DANCE", play("dancing", frames(0, 1)), play("dancing", frames(2, 19)), play("waving", frames(0, 6)),
    CLUB, 9000, "Beboppin'", speed=140, dur=.8)
# What the band does (world_club.c); never his own.
act("G_BRASS", [], play("trumpet", frames(5, 30)), [], CLUB, kind=OTHER)
act("G_KEYS", [], play("laptop", frames(12, 14)), [], CLUB, kind=OTHER)
act("G_DRUM", [], play("waving", [4, 5]), [], CLUB, kind=OTHER)

act("SLEUTH", play("magnifier", frames(0, 15)), play("magnifier", frames(16, 31)), play("magnifier", frames(32, 42)),
    OFFICE, 7000, "Deciphering", speed=190, dur=1.0)


# ---- Up to the glass, because somebody is needed


def straight(z0, z1, speed, left=False):
    """on foot, straight up to us or away from us, in the steps he takes through a door (WAYS). A little way back he goes backwards"""
    numbers, back = eight_ways.numbers, z1 > z0
    turns = back and z1 >= AT_HOME
    fs = numbers("away") if turns else numbers("towards")[::-1 if back else 1]
    fs = (fs * 9)[:round(abs(z1 - z0) / 6) * 3]            # whole steps, of 6 cells
    low, tick = numbers("low"), 1000 / 12 / speed

    def drawn(numbered):
        return play("eight ways", numbered, ms={f: tick for f in numbered}, ground={f: 0 for f in numbered})

    round_, about = (drawn([low[2], low[3]]), drawn([low[2], low[1]])) if turns else ([], [])
    ks = drawn(fs)
    return round_ + ks + about + stand(160 / speed), (total(round_), total(round_) + total(ks), z0, z1)


def call(name, left, on_foot=walk):
    """left: he comes up to the left instead of to the right (beside the brook). on_foot: how"""
    jump = play("jumping", frames(0, 12), 1.7)
    near, z_near = on_foot(AT_HOME, AT_GLASS, 1.9, left)
    hello = play("waving", frames(0, 3) + [4, 5] * 2 + [6], 1.25)
    step_back, z_back = on_foot(AT_GLASS, ON_THE_WAY, 1.5, not left)
    pause, pause2 = stand(260), stand(420)
    loop = (stand(120) + play("waving", frames(0, 3) + [4, 5] * 3 + [6]) + pause +
            play("pointing", frames(0, ANIMATIONS["pointing"].count - 1)) + pause2)
    thanks = play("jumping happy", frames(0, 13), 1.1)
    home, z_home = on_foot(ON_THE_WAY, AT_HOME, 1.4, not left)
    for k in near + hello + step_back + loop + thanks + home[:-3]:        k["tall"] = True

    def after(ms, z):
        return ms + z[0], ms + z[1], z[2], z[3]

    act(name, jump + near + hello + step_back, loop, thanks + home, hold=5000, speed=230, dur=.8, kind=GLASS,
        depth=((0, after(total(jump), z_near)), (0, after(total(jump) + total(near) + total(hello), z_back)), (2, after(total(thanks), z_home))))
    pause[0]["may_stop"] = pause2[0]["may_stop"] = True


call("CALL", False)
call("CALL_LEFT", True)
act("BACK", play("walking", [1], left=True), play("walking", frames(2, 6), left=True), play("walking", [7], ms={7: 120}, left=True), hold=FOREVER, kind=OTHER)
act("CHEER", [], play("jumping happy", frames(0, 13)), [], kind=GLASS)

# ---- At home: one thing he likes to do in every part of it (SPOTS in
# world_player.c says where)


def hop(cells_):
    """so many cells forward in one jump"""
    return {f: cells_ * part for f, part in zip(range(2, 10), (.08, .14, .15, .15, .15, .13, .12, .08))}


act("GREET", play("waving", frames(0, 3)), play("waving", [4, 5] * 3), play("waving", [6]), hold=1500, kind=AT_HIS_PLACE)
act("CHASE", stand(350, tall=True) + play("jumping", frames(0, 12), tall=True), stand(300, tall=True) + play("jumping", frames(0, 12), tall=True),
    play("jumping happy", frames(0, 13), tall=True), kind=AT_HIS_PLACE)
act("PUDDLE", play("jumping happy", frames(0, 12), ground=hop(17), land=SPLASH), play("jumping happy", frames(1, 12), land=SPLASH),
    play("jumping happy", frames(1, 13), ground=hop(24)), kind=AT_HIS_PLACE)

def on_ice(moves):
    """keys of moves/slip.py, and for each of them the key of UP that gets him to his feet from there, 1 the first, 0: not in this one. Long ones in parts: he is there soon when he is needed"""
    ks, ways, first, n, on_snow = [], [], {}, 1, False
    for way, its in slip.UPS.items():
        first[way] = n
        n += len(its)
    for ticks, pose, cells_, what in moves:
        way, parts = slip.way_up(pose, on_snow), (ticks + 1) // 3 or 1
        for i in range(parts):
            f = slip.POSES.index(pose)
            ks += play("slip", [f], ms={f: ticks / parts * 1000 / 12}, ground={f: cells_ / parts}, tall=min(y for _, y in pose) < 18)
            ways.append(first[way[0]] + way[1] if way else 0)
        if what:
            ks[-parts]["event"] = event({"SPLASH": SPLASH, "THUD": THUD}[what])
            on_snow |= what == slip.THUD
    return ks, ways


# He gets to his feet, because he is needed (world_ice.c): one of several ways, each of which ends where he may stop.
_ups = []
for _way in slip.UPS.values():
    _ups += on_ice(_way)[0]
    _ups[-1]["may_stop"] = True
act("UP", [], _ups, [], kind=AT_HIS_PLACE)
act("TUNE", play("trumpet", frames(0, 4)), play("trumpet", frames(5, 30)), play("trumpet", frames(31, 33)), kind=AT_HIS_PLACE)
act("CAMP", play("dancing", frames(0, 1)), play("dancing", frames(2, 19)), [], hold=5000, kind=AT_HIS_PLACE)
act("CRAB", play("crab walking", [0], ms={0: 200}), play("crab walking", frames(1, 8)), play("crab walking", [0], ms={0: 120}), hold=4200, kind=AT_HIS_PLACE)
act("PEER", play("magnifier", frames(0, 15)), play("magnifier", frames(16, 31)), play("magnifier", frames(32, 42)), kind=AT_HIS_PLACE)

# ---- The scenes at home (world_scenes.c)

# A bug on his path: they look at each other for half a second, one jump, he
# looks after it until the spark, and then at you.
act("POUNCE", stand(170, tall=True) + play("jumping", frames(0, 12), ms={12: 200}, tall=True), play("walking", [1], ms={1: 255}, tall=True), stand(450),
    hold=2300, kind=AT_HIS_PLACE)
# Beside the monument in the orchard he hops onto the bench with his laptop and works for a while. How
# high that is: scenes_seat in world_scenes.c
act("REST", play("jumping", frames(0, 12), 1.2, land=NOTHING) + play("laptop", frames(1, 11)), play("laptop", frames(12, 14)),
    play("laptop", frames(15, 22)) + play("jumping", frames(1, 12), 1.2), hold=5500, word="Channeling", kind=AT_HIS_PLACE)
SAYS = ["Pouncing", "Catapulting", "Harmonizing", "Waddling", "Roosting"]          # their words


def lens_x(f):
    """how far left or right of him the magnifier is, None if it isn't there"""
    glass = cells("magnifier", f, lambda c: c[2] > c[0] + 40 and c[2] > 90)
    xs = [c[0] for c in glass]
    return round((min(xs) + max(xs)) / 2 - 26.5) if xs else None

# ---- He walks to any place there is (world_walk.c), in eight directions (moves/eight_ways.py)

_ALL = eight_ways.numbers
_ASTRIDE = GROUND["walking"][2:7]      # cells for each drawing of the official walk
_LAST = len(eight_ways.FRAMES) + 4     # of the same without eyes


def _way(fs, cells_, name="eight ways", left=False):
    """keys that take him so far each, whichever way that is; a twelfth of a second each"""
    ks = play(name, fs, left=left, tall=False, ms={f: 1000 / 12 for f in fs})
    for k, c in zip(ks, cells_):
        k["ground"] = c
    return ks


# For each direction, round from towards us over the right: the drawing he turns through, his steps, and his steps through a
# door ([]: he can't go through one that way). At an angle he gets as far to the side as in the official walk, and as far again
# into the land.
_low = _ALL("low")
_aside, _angle = _ASTRIDE, [c * math.sqrt(2) for c in _ASTRIDE]
_behind = [_LAST - i for i in range(5)]                    # backwards
WAYS = [
    (_low[0], _way(_ALL("towards"), [2] * 6), _way(_ALL("towards_narrow"), [2] * 6), 0),
    (_low[1], _way(frames(2, 6), _angle, "walking"), [], 0),
    (_low[2], _way(frames(2, 6), _aside, "walking"), [], 0),
    (_low[3], _way(_behind, _angle[::-1], left=True), [], 0),
    (_low[4], _way(_ALL("away"), [2] * 6), _way(_ALL("away_narrow"), [2] * 6), 0),
    (_low[3], _way(_behind, _angle[::-1]), [], 1),
    (_low[2], _way(frames(2, 6), _aside, "walking", left=True), [], 1),
    (_low[1], _way(frames(2, 6), _angle, "walking", left=True), [], 1)]
WAY = []                               # for world_walk.c: where in the act his low drawing is, his steps, how many, and those through a door
_keys = stand(170) + _way(_ALL("push") + _ALL("push")[1:], [0, 1, 1])
for _drawing, _steps, _narrow, _mirrored in WAYS:
    WAY.append((len(_keys), len(_keys) + 1, len(_steps), len(_keys) + 1 + len(_steps) if _narrow else 0))
    _keys += _way([_drawing], [0], left=bool(_mirrored)) + _steps + _narrow
act("ROAM", [], _keys, [], kind=OTHER)

# ---- He puts to sea from one quay and comes ashore at another (moves/aboard.py, world_voyage.c, world_port.c). In between
# is SAIL, round after round of the official drawings; the last one of ABOARD and the first of ASHORE are the same drawings,
# getting going and coming to rest.


def _with_boat(moves, lands=NOTHING):
    """keys of his own drawings, and for each how the boat lies in it and the way back: (its drawing, cells lower, that key of the way out of ABOARD, 1 the first)"""
    ks, lies = [], []
    for ticks, pose, cells_, (bow, lower), back in moves:
        ks += play("aboard", [pose], ms={pose: ticks * 1000 / 12}, ground={pose: cells_}, tall=True)
        lies.append((aboard.BOATS.index(bow), lower, back))
    return ks, lies


def _sails(shares):
    fs = frames(14, 24)
    return play("sailing scene", fs, ground={f: GROUND["sailing scene"][f] * v for f, v in zip(fs, shares)})


_in, _lies_in = _with_boat(aboard.IN)
_back, _lies_back = _with_boat(aboard.BACK)
_out, _lies_out = _with_boat(aboard.OUT_OF_IT)
_on, _lies_on = _with_boat(aboard.ON_IT)
_puts_to_sea = _sails([.12, .28, .44, .6, .74, .86, .95, 1, 1, 1, 1])
_puts_to_sea[0]["event"] = event(AFLOAT)
_lands = _sails([1, 1, 1, 1, .96, .86, .7, .52, .34, .18, .06])
_lands[9]["event"] = event(ASHORE)
_out[-3]["event"] = event(THUD)        # onto the quay
_back[-3]["event"] = event(THUD)
act("ABOARD", _in, _puts_to_sea, _back, SEA, at=total(_in) - 900, speed=60, dur=.8, kind=OTHER)
act("ASHORE", _lands + _out, _on, [], HOME, kind=OTHER)
act("G_BOAT", [], play("boat", frames(0, len(aboard.BOATS) - 1)), [], kind=OTHER)       # his boat when he isn't in the drawing
NO_BOAT = (255, 0, 0)                  # it is in the drawing
SAIL_AWAY = len(aboard.PUTS_IT_AWAY)   # so many of the way back put his sail away
BOAT_LIES = _lies_in + [NO_BOAT] * len(_puts_to_sea) + _lies_back + [(0, 0, 0)] + [NO_BOAT] * len(_lands) + _lies_out + _lies_on + [(0, 0, 0)]      # for each key of ABOARD and ASHORE

# ---- In his own house (world_his_room.c, which says in what order). IDEA is what he sets out for: he comes in, and it boils over.
_points = ANIMATIONS["pointing"].count
act("IDEA", play("pointing", frames(0, 13)), play("pointing", frames(14, _points - 3)), play("pointing", frames(_points - 2, _points - 1)), ROOM, 1500, "Concocting")
act("TINKER", play("laptop", frames(0, 11)), play("laptop", frames(12, 14)), play("laptop", frames(15, 22)), ROOM, 5000, "Tinkering")
act("PRACTISE", play("trumpet", frames(0, 4)), play("trumpet", frames(5, 30)), play("trumpet", frames(31, 33)), ROOM, word="Improvising")
act("JIG", play("dancing", frames(0, 1)), play("dancing", frames(2, 19)), [], ROOM, 4000, "Jitterbugging")
act("SQUEEZE", play("crab walking", [0], ms={0: 200}), play("crab walking", frames(1, 8)), play("crab walking", [0], ms={0: 120}), ROOM, 1500, "Shimmying")
act("WORKED", [], play("jumping happy", frames(0, 13)), [], ROOM, word="Razzmatazzing")

# ---- The puddle on his path is frozen (moves/slip.py). Which of these it is follows from what he knows of the ice (world_ice.c)

_slip, _from_slip = on_ice(slip.SLIP)
_splits, _from_splits = on_ice(slip.SPLITS)
_creep = [on_ice(v) for v in (slip.CREEP_ON, slip.CREEP_ALONG, slip.CREEP_OFF)]
act("SLIP", _slip[:-1], _slip[-1:], [], kind=AT_HIS_PLACE)
act("SPLITS", _splits[:-1], _splits[-1:], [], kind=AT_HIS_PLACE)
act("CREEP", *(ks for ks, _ in _creep), kind=AT_HIS_PLACE)
UP_FROM = _from_slip + [0] + _from_splits + [0] + sum((w for _, w in _creep), []) + [0]      # for each key of these three. act() ends each with one more
UP_SEATED = sum(len(on_ice(slip.UPS[w])[0]) for w in ("behind", "left"))                        # so many keys of UP begin on his seat
SLIP_RUNS = next(i for i, k in enumerate(_slip) if k["ground"])                                # with this key he sets out

# ---- Of an evening he counts (moves/abacus.py), and AWAY is how he gets away from it when he is needed: world_his_room.c says when

AWAY_WITH = {}                        # the key of AWAY each way begins with, 1 the first
_n = 1
for _name, _way in abacus.AWAYS.items():
    AWAY_WITH[_name] = _n
    _n += len(_way)


def at_abacus(moves):
    """keys of moves/abacus.py, and for each what he has with him (HOLDS). Long ones in parts: he is there soon when he is needed"""
    ks, holds = [], []
    for key in moves:
        f, parts = abacus.POSES.index(key.him), 1 if moves in abacus.AWAYS.values() else (key.ticks + 1) // 3 or 1
        ks += play("counting", [f] * parts, ms={f: key.ticks / parts * 1000 / 12}, tall=min(y for _, y in abacus.scene(key, 0)) < 18)
        if key.what:
            ks[-parts]["event"] = event({"THUD": THUD}[key.what])
        thing, x, up = (abacus.THINGS.index(key.thing[0]) + 1, *key.thing[1:]) if key.thing else (0, 0, 0)
        bead, before, bead_x, bead_up = (abacus.THINGS.index(key.bead[3]) + 1, int(key.bead[2] == abacus.BEFORE), key.bead[0] - abacus.LOST[0], abacus.LOST[1] - key.bead[1]) if key.bead else (0, 0, 0, 0)
        holds += [(thing, bead, before, AWAY_WITH.get(key.out, 0), x, up, bead_x, bead_up)] * parts
    return ks, holds


_finds, _with_finds = at_abacus(abacus.FINDS)
_nods_off, _wakes, *_sleep = [at_abacus(part) for part in (abacus.NODS_OFF, abacus.WAKES, abacus.BREATH, *abacus.STIRS)]
_sleep[0][0][-1]["may_stop"] = True    # at the end of a breath, though it isn't the end of the loop
SLEEP_PARTS = [sum(len(ks) for ks, _ in _sleep[:i]) for i in range(len(_sleep) + 1)]          # where in his sleep each of them begins
_aways, _with_aways = [], []
for _way in abacus.AWAYS.values():
    _ks, _holds = at_abacus(_way)
    _ks[-1]["may_stop"] = True
    _aways += _ks
    _with_aways += _holds
act("FINDS", _finds[:-1], _finds[-1:], [], ROOM, word="Calculating")
act("DOZES", _nods_off[0], [k for ks, _ in _sleep for k in ks], _wakes[0], ROOM, 2400, word="Calculating")          # two breaths, or as long as there is nothing to do
act("AWAY", [], _aways, [], ROOM, word="Calculating", kind=OTHER)
_nothing = [(0,) * 8]
HOLDS = _with_finds + _nothing + _nods_off[1] + [h for _, with_him in _sleep for h in with_him] + _wakes[1] + _nothing + _with_aways + _nothing       # for each key of these three. act() ends each with one more
act("G_ABACUS", [], play("abacus", frames(0, len(abacus.THINGS) - 1)), [], ROOM, kind=OTHER)       # never his own

# ---- He stands, and looks (world_rhythm.c, which picks the next of these every tenth of a second): at us, to the side, up, and he blinks

GLANCES = ["STANDS", "SHUT", "TURNS", "ASIDE", "UP", "TURNS_LEFT", "ASIDE_LEFT", "UP_LEFT"]


def _glances():
    ks = stand(100, tall=False)
    for name, f, left in (("dancing", 1, False), ("eight ways", 26, False), ("eight ways", 27, False), ("walking", 1, False),
                          ("eight ways", 26, True), ("eight ways", 27, True), ("walking", 1, True)):
        ks += play(name, [f], ms={f: 100}, ground={f: 0}, left=left, tall=False)
    for k in ks:
        k["may_stop"], k["event"] = True, 0
    return ks


act("PAUSE", [], _glances(), [], kind=AT_HIS_PLACE)


# Up on the bench he sits on the edge (moves/bench.py), and there is a box of drawings of its own for that.
def _on_the_bench(keys, name="bench"):
    fs = [(bench.POSES.index(p), ticks) for ticks, p in keys]
    return play(name, [f for f, _ in fs], ms={f: ticks * 1000 / 12 for f, ticks in fs}, tall=True)


SEATED = [*bench.SEATED, *(n + "_LEFT" for n in bench.MIRRORED)]
_seated = [dict(_on_the_bench([(1.2, bench.SEATED[n.removesuffix("_LEFT")])])[0], left=n.endswith("_LEFT"), may_stop=True) for n in SEATED]
_lands = play("jumping", [9, 10, 11])
_lands[0]["event"] = event(THUD)
act("SIT", play("jumping", frames(0, 8), 1.2) + _on_the_bench(bench.IN), _seated, _on_the_bench(bench.OUT) + _lands, kind=AT_HIS_PLACE)
# He is needed, and there is a room round him: he stays in it and comes straight up to us, for at an angle he would go through its wall.
call("CALL_HERE", False, straight)

# ---- He is needed out at sea (world_voyage.c): there is no way up to the glass from there. He puts his sail away, the boat
# runs on and comes to rest, and he waves from it and points. When he has been answered he hops for joy, and it goes down
# under him; then he gets his sail out again.


def _in_his_boat(ks, rocks):
    """official drawings of his, in his boat, and for each how that lies. rocks: by position (bow, cells lower)"""
    return ks, [(aboard.BOATS.index(rocks[i % len(rocks)][0]), rocks[i % len(rocks)][1], 0) for i in range(len(ks))]


_heaves, _lies_heaves = _with_boat(aboard.HEAVES)
_run = sum(GROUND["sailing scene"][f] for f in frames(14, 24)) / sum(ANIMATIONS["sailing scene"].holds[14:25])         # what it makes under sail, cells a ms
for _k, _v in zip(_heaves, (.94, .8, .64, .5, .38, .27, .17, .08)):
    _k["ground"] = _run * _k["ms"] * _v
_still = [(0, 0)] * 2
_hails, _lies_hails = _in_his_boat(stand(120) + play("waving", frames(0, 3) + [4, 5] * 3 + [6]) + stand(260) +
                                   play("pointing", frames(0, _points - 1)) + stand(420), _still + [(1, 0)] * 3 + _still + [(-1, 0)] * 3)
_joy, _lies_joy = _in_his_boat(play("jumping happy", frames(0, 13), 1.1, land=NOTHING), [(0, 0), (0, 1)] + [(0, 0)] * 8 + [(0, 1), (1, 0), (-1, 0), (0, 0)])
_sets, _lies_sets = _with_boat(aboard.SETS)
_gets_going = _sails([.12, .28, .44, .6, .74, .86, .95, 1, 1, 1, 1])
act("HAIL", _heaves, _hails, _joy + _sets + _gets_going, SEA, hold=5000, kind=OTHER, ends=[])
HAIL_LIES = len(BOAT_LIES)             # its first key in there
BOAT_LIES += _lies_heaves + _lies_hails + _lies_joy + _lies_sets + [NO_BOAT] * len(_gets_going)
