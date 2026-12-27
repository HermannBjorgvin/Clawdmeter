"""Packs what the voxel world is drawn from: Clawd's official frames as runs of
colour, everything he can do (acts.py), the props (props.py), the spinner words
and the clock's figures into world_data, and the town (town/, town_kit.py) into
world_town_data. firmware/pack_voxel.py runs it before every build that follows
a change; nothing of what it writes is checked in.

  python3 tools/voxel/gen.py              what there is, in numbers
  python3 tools/voxel/gen.py --out DIR    write the files

Needs nothing but Python.
"""
import json
import os
import sys
from pathlib import Path

import acts
import lz4
import props
import town_kit
from clawd import ANIMATIONS

HERE = Path(__file__).resolve().parent

# ---- Clawd, as runs of colour

BODY = (222, 117, 82)                  # his orange in the frames
EYE = (0, 0, 0)
SHADE = (189, 105, 74)                 # the artist's shading on it: his side, and the creases (world_body.c)
INK = (16, 20, 16)                     # what the converter fills gaps with
BLACK_PAGE = {"slip", "counting", "basketball", "soccer", "racing car", "laptop", "magnifier", "trumpet"}     # here the black below him is his own
SEE_THROUGH = json.loads((HERE / "gaps.json").read_text())


def is_dark(c):
    return max(c) < 48


def cleaned(name, f):
    """a frame as rows of colour indexes, with holes where one can see through"""
    a = ANIMATIONS[name]
    frame = a.frame(f)
    before = [frame[y * a.w:(y + 1) * a.w] for y in range(a.h)]
    out = [row[:] for row in before]
    body = [[bool(c) and a.palette[c] == BODY for c in row] for row in before]
    ys = [y for y in range(a.h) if any(body[y])]
    legs = ys[0] + .52 * (ys[-1] - ys[0]) if ys else 1e9       # from this row down
    gaps = {tuple(p) for p in SEE_THROUGH.get(name, {}).get(str(f), ())}
    hat = next((i for i, c in enumerate(a.palette) if i and abs(c[0] - c[2]) < 8 and 120 < c[0] < 160), 0)

    def under_body(x, y):
        above = next((a.palette[before[yy][x]] for yy in range(y - 1, -1, -1) if before[yy][x] and not is_dark(a.palette[before[yy][x]])), None)
        return above is not None and max(abs(p - q) for p, q in zip(above, BODY)) < 60 and above[0] > 150 and above[1] < 140

    for y in range(a.h):
        for x in range(a.w):
            if not before[y][x]:
                continue
            c = a.palette[before[y][x]]
            if c == INK and (x + a.ox, y + a.oy) in gaps:      # see-through in the official drawing (gaps.py)
                out[y][x] = 0
            elif name == "magnifier" and c == INK:             # the brim of his hat, seen through the glass
                out[y][x] = hat
            elif name not in BLACK_PAGE and is_dark(c) and y > legs and (name == "cloud" or under_body(x, y)):
                out[y][x] = 0                                  # the black between his legs is the drawing's black page: here you see the floor
            elif name == "sailing scene" and c[2] > c[0] + 30:
                out[y][x] = 0                                  # his painted water: here the sea is real
    return out


def runs_of(name, f):
    """(row, from, to, colour), on the 55 x 37 stage"""
    a = ANIMATIONS[name]
    out = []
    for y, row in enumerate(cleaned(name, f)):
        x = 0
        while x < a.w:
            end = x
            while end < a.w and row[end] == row[x]:
                end += 1
            if row[x]:
                c = a.palette[row[x]]
                if c == SHADE and name == "racing car":
                    c = BODY
                out.append((a.oy + y, a.ox + x, a.ox + end, c))
            x = end
    return out


def turned(runs):
    """which way he is turned: the shaded side is the far one. -100 his left side
    shows, 100 his right side"""
    body, back = [r for r in runs if r[3] == BODY], [r for r in runs if r[3] == SHADE]
    if not body:
        return 0
    middle = (min(r[1] for r in body) + max(r[2] for r in body)) / 2
    left = sum(min(r[2], middle) - r[1] for r in back if r[1] < middle)
    right = sum(r[2] - max(r[1], middle) for r in back if r[2] > middle)
    return 0 if left + right < 6 else -100 if left >= right else 100


animations = sorted({k["name"] for k in acts.keys})
clawd_colors, clawd_runs, frame_runs, animation_frames, frame_side, kept = [BODY, EYE, SHADE], [], [], [], [], {}       # his own come first (world_body.c)
for name in animations:
    animation_frames.append(len(frame_runs))
    for f in range(ANIMATIONS[name].count):
        runs = runs_of(name, f)
        frame_side.append(turned(runs))
        its = tuple(map(tuple, runs))
        if its not in kept:            # many a frame is there again
            kept[its] = (len(clawd_runs), len(clawd_runs) + len(its))
            for y, x0, x1, c in runs:
                if c not in clawd_colors:
                    clawd_colors.append(c)
                clawd_runs.append((y, x0, x1, clawd_colors.index(c)))
        frame_runs.append(kept[its])


def steps(runs):
    """each run as the way to it from the one before (world_runs.c): what is alike in two frames is so byte for byte"""
    out, row, to = bytearray(), 0, 0
    for r in runs:
        out += bytes(((r[0] - row) & 255, (r[1] - (to if r[0] == row else 0)) & 255, r[2] - r[1], r[3]))
        row, to = r[0], r[2]
    return out


# ---- The clock (figures.py)

glyphs, glyph_bits = [], bytearray()


def add_figures(text):
    """4 bits a pixel, row after row without gaps, as LVGL keeps its fonts"""
    for figure in text.split("\nfigure ")[1:]:
        about, *rows = figure.split("\n")
        rows = [r for r in rows if r]
        _, _, top, _, advance = about.split()
        v = [int(c, 16) if c != "." else 0 for r in rows for c in r]
        assert len(v) == len(rows) * len(rows[0]), about
        v += [0] * (len(v) & 1)
        glyphs.append((len(rows[0]), len(rows), int(top), len(glyph_bits), int(advance)))
        glyph_bits.extend(v[i] << 4 | v[i + 1] for i in range(0, len(v), 2))


add_figures((HERE / "clock.txt").read_text(encoding="utf-8"))

# ---- The spinner words: Claude Code's own, read out of version 2.1.354. Never
# add one of ours. The long ones are left out, as on every narrow panel.

every_word = json.loads((HERE / "spinner_words.json").read_text(encoding="utf-8"))
spinner_words = [w for w in every_word if len(w) <= 13 and w.isascii()]   # the fonts have no é
for a in acts.acts:
    assert not a["word"] or a["word"] in spinner_words, a["word"]
assert all(w in spinner_words for w in acts.SAYS), acts.SAYS

# ---- What the two files look like


def table(kind, name, values, per_line=24):
    lines = [",".join(str(v) for v in values[i:i + per_line]) for i in range(0, len(values), per_line)]
    return "const %s %s[%d] = {\n%s};\n" % (kind, name, len(values), ",\n".join(lines))


def struct(values):
    return "{%s}" % ",".join(struct(v) if isinstance(v, (tuple, list)) else v if isinstance(v, str) else str(v) for v in values)


def structs(kind, name, values, per_line=8):
    return table(kind, name, [struct(v) for v in values], per_line)


def number(v, digits=1):
    return "%.*ff" % (digits, v)


def swapped565(c):
    v = (c[0] & 0xf8) << 8 | (c[1] & 0xfc) << 3 | c[2] >> 3
    return (v & 255) << 8 | v >> 8


def constant(name):
    return name.upper().replace(" ", "_")


def enum(prefix, names, last=None):
    words = ["%s_%s" % (prefix, constant(n)) for n in names] + ([last] if last else [])
    lines, line = [], "   "
    for i, w in enumerate(words):
        w += "," if i + 1 < len(words) else ""
        if len(line) + len(w) > 118:
            lines.append(line)
            line = "   "
        line += " " + w
    return "enum {\n%s\n};\n" % "\n".join(lines + [line])


prop_colors, prop_rows, prop_table = props.table()
assert len(prop_colors) <= 256 and len(prop_table) < 255 and len(glyphs) < 256
sizes = dict(colors=len(clawd_colors), frames=len(frame_side), runs=len(clawd_runs), animations=len(animations), lenses=ANIMATIONS["magnifier"].count,
             keys=len(acts.keys), events=len(acts.events), moves=len(acts.depth_moves), words=len(spinner_words), no_boat=acts.NO_BOAT[0], boat_lies=len(acts.BOAT_LIES), hail_lies=acts.HAIL_LIES, sail_away=acts.SAIL_AWAY, holds=len(acts.HOLDS), sleep_parts=len(acts.SLEEP_PARTS), up_from=len(acts.UP_FROM), up_seated=acts.UP_SEATED, slip_runs=acts.SLIP_RUNS, glyphs=len(glyphs), bits=len(glyph_bits),
             prop_colors=len(prop_colors), prop_bytes=len(prop_rows.bytes), prop_rows=len(prop_rows.rows), prop_inks=len(prop_rows.inks), prop_kinds=len(prop_table))

HEADER = """#pragma once
#include <stdint.h>

// Made by tools/voxel/gen.py; don't edit. The tables are in world_data.inc.

// A piece of one row of a drawing: the cells from "from" up to, not including,
// "to", in one colour.
typedef struct { uint8_t row, from, to, color; } Run;

// ---- Clawd's official frames (research/clawd-official), on a stage of 55 x 37

%(animation_enum)s
#define N_CLAWD_COLORS %(colors)d
#define SHADE_COLOR %(shade)d                  // the artist's shading on him. 0 is his orange, 1 the black of his eyes (world_body.c)
extern const uint8_t CLAWD_RGB[%(colors)d][3];
extern const uint16_t CLAWD_565[%(colors)d];       // the same, ready to use
#define N_CLAWD_RUNS %(runs)d
extern const uint8_t CLAWD_RUNS_LZ4[];
extern const Run* CLAWD_RUNS;                    // unpacked, as long as the world is open (world_runs.c)
extern const uint16_t FRAME_RUNS[%(frames)d][2];     // of each frame: its first run, and the one after its last
extern const int8_t FRAME_SIDE[%(frames)d];        // -100 his left side shows, 100 his right side, 0 neither
extern const uint16_t ANIM_FRAMES[N_ANIMS];      // the first frame of each animation
extern const char* const ANIM_NAMES[N_ANIMS];      // as the meters call it (vg_anim)
extern const float ANIM_THICK[N_ANIMS];          // 0: he, or somebody like him. Else it is a thing, and so many of his arms deep
#define LENS_NONE 127
extern const int8_t LENS_X[%(lenses)d];             // how far off his middle the magnifier is, by frame

// ---- What he can do (tools/voxel/acts.py)

%(place_enum)s
%(event_enum)s
%(act_enum)s
%(kind_enum)s
enum { KEY_MIRRORED = 1, KEY_TALL = 2, KEY_MAY_STOP = 4 };       // TALL: on a round panel's meters no line has room over him now; MAY_STOP: the loop may end after this one
typedef struct {
    uint8_t anim, frame, flags, event;
    uint16_t ms16;                     // how long, in 1/16 ms
    int16_t advance;                   // how far he gets, in 1/256 cell
} Key;
extern const Key KEYS[%(keys)d];
typedef struct {
    uint8_t type;
    float x, amount;                   // x: from his middle
} Event;
extern const Event EVENTS[%(events)d];
typedef struct {
    uint16_t in, loop, out, end;       // the first key of each part
    uint8_t place;
    float at, speed, dur;              // when the ground turns into it (ms), how fast that spreads (cells a second), how long a block takes (s)
    int8_t leave_place;                // the same for the way out, -1: it stays
    float leave_at, leave_speed, leave_dur;
    float hold;                        // at least so many ms in the loop
    uint8_t kind;
} Act;
extern const Act ACTS[N_ACTS];
extern const char* const ACT_NAMES[N_ACTS];
// ACT_ROAM is no run of drawings but a box of them (world_walk.c). The first is him standing, then three for a door. For each of
// the eight directions, round from towards us over the right: the one he turns through, his steps, and those through a door, 0: none.
enum { ROAM_STANDS, ROAM_PUSHES, ROAM_PUSH = 3 };
typedef struct { uint8_t low, steps, count, narrow; } Way;
extern const Way WAY[8];
// Going aboard and ashore (world_voyage.c): how his boat lies in each drawing of ACT_ABOARD and ACT_ASHORE, which are one after
// the other, and from HAIL_LIES on in each of ACT_HAIL. Which of its own drawings (ACT_G_BOAT), and so many cells lower. NO_BOAT: it is in his. back: when he is needed he
// goes on with that key of the way out of ACT_ABOARD, 1 the first, or stands and may go; 0: not from here. The first SAIL_AWAY of
// that way put his sail away.
#define NO_BOAT %(no_boat)d
#define SAIL_AWAY %(sail_away)d
#define HAIL_LIES %(hail_lies)d
typedef struct { uint8_t drawing, lower, back; } Lies;
extern const Lies BOAT_LIES[%(boat_lies)d];
// On the ice (world_ice.c): for each key of ACT_SLIP, ACT_SPLITS and ACT_CREEP, which are one after the other, the one of ACT_UP that
// gets him to his feet from there, 1 the first. 0: his feet are off the ground. In the first UP_SEATED of them he sits. With key
// SLIP_RUNS of ACT_SLIP he sets out.
extern const uint8_t UP_FROM[%(up_from)d];
#define UP_SEATED %(up_seated)d
#define SLIP_RUNS %(slip_runs)d
// The loop of ACT_PAUSE is a box of drawings, what he does while he stands there, and so is that of ACT_SIT, on the bench (world_rhythm.c).
%(glance_enum)s
%(seated_enum)s
// At his abacus (world_his_room.c): for each key of ACT_FINDS, ACT_DOZES and ACT_AWAY, which are one after the other, what is with
// him and no part of his drawing: a drawing of ACT_G_ABACUS, so many cells to the right and higher than where it stands, and the bead
// that came off it, behind him or before him. thing, bead: 1 the first, 0: none. away: when he is needed he goes on with that key of ACT_AWAY,
// 1 the first. 0: something is in the air.
typedef struct { uint8_t thing, bead, before, away; int8_t x, up, bead_x, bead_up; } Holds;
extern const Holds HOLDS[%(holds)d];
// The loop of ACT_DOZES in parts: a breath, two drawings of it, half of its keys each, and then his STIRS. Where each begins, and the end.
extern const uint8_t SLEEP_PARTS[%(sleep_parts)d];
#define N_STIRS (%(sleep_parts)d - 2)
typedef struct { uint8_t act, seg; float t0, t1, z0, z1; } DepthMove;     // ms into the segment, cells from the camera
#define N_DEPTH_MOVES %(moves)d
extern const DepthMove DEPTH_MOVES[N_DEPTH_MOVES];
// The start of the race: the first of five lights, one after the other, go.
#define RACE_LIGHTS_MS %(lights)s
#define RACE_LIGHT_STEP_MS %(light_step)s
#define RACE_GO_MS %(go)s

// ---- Words

#define N_SPINNER_WORDS %(words)d
extern const char* const SPINNER_WORDS[N_SPINNER_WORDS];
#define ANY_WORD 255
%(says_enum)s
extern const uint8_t ACT_WORD[N_ACTS];     // the word that belongs to an act
typedef struct {
    uint16_t w, h;
    int16_t dy;                        // of its top, from the line it stands on
    uint32_t first;                    // in GLYPH_BITS, 4 bits a pixel
    uint16_t advance;                  // in 1/16 px
} Glyph;
extern const Glyph GLYPHS[%(glyphs)d];
extern const uint8_t GLYPH_BITS[%(bits)d];

// ---- Props (tools/voxel/props.py)

%(prop_enum)s
enum { GLOW_ALWAYS = 1, GLOW_AT_NIGHT = 2 };
extern const uint8_t PROP_RGB[%(prop_colors)d][3];
extern const uint8_t PROP_GLOW[%(prop_colors)d];       // by colour: it needs no light
extern const uint8_t PROP_BYTES[%(prop_bytes)d], PROP_INKS[%(prop_inks)d];          // rows.py says how, next_run reads them
extern const uint16_t PROP_ROWS[%(prop_rows)d];
extern const uint8_t PROP_SWAY[%(prop_kinds)d];       // in the wind, in 1/10 cell at the top
typedef struct { uint8_t w, h; uint16_t row0, inks, runs; } PropArt;      // where its rows and its inks begin; how many runs it has
extern const PropArt PROPS[%(prop_kinds)d];
"""


def header():
    return HEADER % dict(
        sizes, shade=clawd_colors.index(SHADE),
        animation_enum=enum("ANIM", animations, "N_ANIMS"), place_enum=enum("PLACE", acts.PLACES, "N_PLACES"), event_enum=enum("EVENT", acts.EVENTS),
        says_enum="enum { %s };      // those a scene at home has (world_scenes.c)" % ", ".join("SAYS_%s = %d" % (w.upper(), spinner_words.index(w)) for w in acts.SAYS),
        act_enum=enum("ACT", [a["name"] for a in acts.acts], "N_ACTS"), kind_enum=enum("KIND", acts.KINDS), glance_enum=enum("GLANCE", acts.GLANCES, "N_GLANCES"), seated_enum=enum("SEATED", acts.SEATED, "N_SEATED"), prop_enum=enum("PROP", [p[0] for p in prop_table]),
        lights=number(acts.RACE_LIGHTS_MS), go=number(acts.RACE_GO_MS), light_step=number((acts.RACE_GO_MS - acts.RACE_LIGHTS_MS) / 6))


def source():
    keys = [(animations.index(k["name"]), k["frame"], k["left"] + 2 * bool(k["tall"]) + 4 * k["may_stop"], k["event"], round(k["ms"] * 16), round(k["ground"] * 256))
            for k in acts.keys]
    act_rows = [(*a["keys"], a["place"], number(a["at"]), number(a["speed"]), number(a["dur"], 2), a["leave"][0], number(a["leave"][1]), number(a["leave"][2]),
                 number(a["leave"][3], 2), number(a["hold"]), a["kind"]) for a in acts.acts]
    lenses = [acts.lens_x(f) for f in range(ANIMATIONS["magnifier"].count)]
    return "".join([
        '#include "world_data.h"\n\n// Made by tools/voxel/gen.py; don\'t edit.\n\n',
        structs("uint8_t", "CLAWD_RGB[%d]" % len(clawd_colors), clawd_colors).replace("][%d]" % len(clawd_colors), "][3]", 1),
        table("uint16_t", "CLAWD_565", [swapped565(c) for c in clawd_colors]),
        table("uint8_t", "CLAWD_RUNS_LZ4", list(lz4.pack(steps(clawd_runs))), 60),
        structs("uint16_t", "FRAME_RUNS[%d]" % len(frame_runs), frame_runs, 12).replace("][%d]" % len(frame_runs), "][2]", 1),
        table("int8_t", "FRAME_SIDE", frame_side, 60),
        table("uint16_t", "ANIM_FRAMES", animation_frames),
        table("char* const", "ANIM_NAMES", ['"%s"' % n for n in animations], 8),
        table("float", "ANIM_THICK", [number(ANIMATIONS[n].thick, 2) for n in animations]),
        table("int8_t", "LENS_X", ["LENS_NONE" if x is None else x for x in lenses]),
        structs("Key", "KEYS", keys),
        structs("Event", "EVENTS", [(e[0], number(e[1], 2), number(e[2], 2)) for e in acts.events]),
        structs("Act", "ACTS", act_rows, 1),
        table("char* const", "ACT_NAMES", ['"%s"' % a["name"] for a in acts.acts], 12),
        structs("Way", "WAY", acts.WAY),
        structs("Lies", "BOAT_LIES", acts.BOAT_LIES),
        table("uint8_t", "UP_FROM", acts.UP_FROM, 60),
        structs("Holds", "HOLDS", acts.HOLDS, 12),
        table("uint8_t", "SLEEP_PARTS", acts.SLEEP_PARTS),
        structs("DepthMove", "DEPTH_MOVES", [(m[0], m[1], number(m[2]), number(m[3]), number(m[4], 3), number(m[5], 3)) for m in acts.depth_moves], 4),
        table("char* const", "SPINNER_WORDS", ['"%s"' % w for w in spinner_words], 8),
        table("uint8_t", "ACT_WORD", [spinner_words.index(a["word"]) if a["word"] else "ANY_WORD" for a in acts.acts]),
        structs("Glyph", "GLYPHS", glyphs),
        table("uint8_t", "GLYPH_BITS", list(glyph_bits), 80),
        structs("uint8_t", "PROP_RGB[%d]" % len(prop_colors), prop_colors, 12).replace("][%d]" % len(prop_colors), "][3]", 1),
        table("uint8_t", "PROP_GLOW", [props.GLOW.get(c, 0) for c in prop_colors], 60),
        table("uint8_t", "PROP_BYTES", list(prop_rows.bytes), 80),
        table("uint8_t", "PROP_INKS", prop_rows.inks, 60),
        table("uint16_t", "PROP_ROWS", prop_rows.rows),
        table("uint8_t", "PROP_SWAY", [round(props.SWAY.get(p[0], 0) * 10) for p in prop_table], 60),
        structs("PropArt", "PROPS", [p[1:] for p in prop_table]),
    ])


def summary():
    print("%d acts, %d keys, %d frames, %d runs, %d colours, %d props, %d spinner words" % (
        len(acts.acts), sizes["keys"], sizes["frames"], sizes["runs"], sizes["colors"], sizes["prop_kinds"], sizes["words"]))
    for a in acts.acts:
        k0, k1, k2, k3 = a["keys"]
        loop = acts.keys[k1:k2]
        print("  %-9s in %5.2f s  loop %5.2f s (%d places to stop, %5.1f cells)  out %5.2f s" % (
            a["name"], acts.total(acts.keys[k0:k1]) / 1000, acts.total(loop) / 1000, sum(k["may_stop"] for k in loop), sum(k["ground"] for k in loop),
            acts.total(acts.keys[k2:k3]) / 1000))


def write(folder):
    """whatever says something new: who includes it is compiled again"""
    town_kit.load()
    folder.mkdir(parents=True, exist_ok=True)
    for name, text in (("world_data.h", header()), ("world_data.inc", source()), ("world_town_data.h", town_kit.header()), ("world_town_data.inc", town_kit.source())):
        path, data = folder / name, text.encode()
        if not path.exists() or path.read_bytes() != data:
            fresh = path.with_name("%s.%d" % (name, os.getpid()))
            fresh.write_bytes(data)
            os.replace(fresh, path)    # whoever reads it now has all of the old one


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--out":
        write(Path(sys.argv[2]))
    elif len(sys.argv) == 1:
        summary()
    else:
        sys.exit(__doc__)
