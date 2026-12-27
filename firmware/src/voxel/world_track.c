// To the race track and home again, on foot. It lies beside his home from a line on that is
// out of the picture when it is put there (world_beside.c), and so does his home behind its
// end: nothing rises, nothing goes down. For so far from the line it is still his own land
// (TRACK_REACHES), and the track comes round a bend into it from our side: his path ends at
// the kerb, he walks up to the start and pulls out his car. He leaves the track where he came
// to it: on his lap no way has been made.
//
// He is needed on his way there or on the track, or the meters come and go: he stays where he
// is, comes up to the glass there, and afterwards goes on to the start and drives, or drives
// on from where he is. Only if he is nearly through he walks on. Where the track ends is
// settled anew then, as long as nobody sees it.
#include "world_places.h"

struct Track circuit;
static int visits;

#define LINE_AT (TRACK_X - 4)          // on his lap: in the wood, before the snail
#define TO_START 104                   // from the line to where he gets in,
#define FROM_STOP 96                   // and from where he gets out to the line
#define BEND 72                        // so far from the line the track is straight
#define BENDS (1 / 50.0f)
#define BOARDS_FROM 44
#define STANDS_FROM 60
#define GROWS 125                      // and so far behind his own land the wood isn't as high yet (race_ground)

void track_reset(void) { circuit.on = circuit.ends = circuit.raced = circuit.nearer = 0; }
void track_younger(float by) { clock_back(&circuit.go_ms, by); }
// The line runs away to the right behind his lane: so it comes into the picture later.
static float lean(float z) { return z > 0 ? .30f * z : 0; }

// He is on his way there, or was, and hasn't driven yet.
int track_waits(void) { return circuit.on && !circuit.raced; }
// He sets out for the start, if it is still before him.
int track_back(void) {
    if (!track_waits() || call_pending || change.on) return 0;
    const Stage* s = track_walks() ? &stages[0] : &stages[NEIGHBOUR];
    const float at = s->gate - s->base;
    if (s->place != PLACE_RACE || at < player.x + 2) return 0;
    walk_to(at, 0);
    walk_then(ACT_RACE);
    return 1;
}
// He stops driving, or something stops him: was that all of it?
void track_stops(void) {
    if (!track_walks() || player.act != ACT_RACE || circuit.raced) return;
    const int cut = call_pending || change.on;
    circuit.raced = !cut || (circuit.ends && beside_in_picture(beside.at - GROWS, lean, 1));
    circuit.nearer = cut || player.leave;
}

static void lies_there(void) {
    stages[NEIGHBOUR].arrival = stages[NEIGHBOUR].gate = circuit.from + TO_START;
    circuit.home_in = stages[0].base - stages[NEIGHBOUR].base;
}
// He sets out for it: the land ahead of him ends there from now on.
int track_in(int act) {
    const Stage* home = stage_top();
    if (act != ACT_RACE || circuit.on || port.on || change.on || home->place != PLACE_HOME) return 0;
    const int its = (visits % 40) * 5280 + 2640;
    float at = on_this_lap(LINE_AT, player.x + home->base + HOME_LAP / 2) - home->base;
    if (!beside_put(PLACE_RACE, at, its, lean) && !beside_put(PLACE_RACE, at += HOME_LAP, its, lean)) return 0;
    circuit = (struct Track){.on = 1, .from = its, .go_ms = NEVER};
    lies_there();
    visits++;
    walk_to(at + TO_START, 0);
    walk_then(ACT_RACE);
    return 1;
}
// Where he will come to a stop if he drives on for as long as he likes. As in comes_out().
static float stops_at(void) {
    const Act* a = &ACTS[ACT_RACE];
    float ms = player.key_ms - player.loop_ms, way = player.x;
    for (int k = player.key;; k = k + 1 < a->out ? k + 1 : a->loop) {
        ms += key_ms(&KEYS[k]);
        way += key_advance(&KEYS[k]);
        if ((KEYS[k].flags & KEY_MAY_STOP) && ms >= stays_for(a)) break;
        if (ms > 60000) break;
    }
    for (int k = a->out; k < a->end; k++) way += key_advance(&KEYS[k]);
    return way;
}
static int ends_at(float at) {
    Stage* s = &stages[0];
    if (beside_in_picture(at - GROWS, lean, 1) || !beside_put(PLACE_HOME, at, LINE_AT, lean)) return 0;
    circuit.ends = 1;
    circuit.to = (int)at + s->base;
    circuit.home_out = stages[NEIGHBOUR].base - s->base;
    return 1;
}
void track_tick(float t) {
    if (!circuit.on) return;
    if (player.act == ACT_RACE && circuit.go_ms > t) circuit.go_ms = t;
    if (circuit.nearer && track_walks() && stage_count == 1) {              // he stops elsewhere now: its end is to be another one, if nobody has seen it
        circuit.nearer = 0;
        if (circuit.ends && beside.on && beside.right && !beside_in_picture(beside.at - GROWS, lean, 1)) {
            beside.on = circuit.ends = 0;
            stages[0].gate_out = NO_GATE;
        }
    }
    if (beside.on || stage_count != 1) return;
    // The camera has gone back a little, up at the glass or from the meters, and the line is out of the picture again: there it is still.
    if (track_walks() && circuit.ends) {
        beside_put(PLACE_HOME, circuit.to - stages[0].base, LINE_AT, lean);
        return;
    }
    if (!track_walks() && track_waits()) {
        const float at = circuit.from + circuit.home_in - stages[0].base, laps = HOME_LAP * floor_int((at - player.x) / HOME_LAP);
        if (beside_put(PLACE_RACE, at - laps, circuit.from, lean)) lies_there();
        return;
    }
    if (stages[0].place != PLACE_RACE) {                   // home again, and nothing of it is in the picture
        track_reset();
        return;
    }
    if (circuit.ends) return;
    if (player.act == ACT_RACE && player.seg == SEG_LOOP) {
        const float stop = floor_int((stops_at() + stages[0].base) / 4 + .5f) * 4;
        if (ends_at(stop - stages[0].base + FROM_STOP)) stages[0].gate_out = (int)stop;
    } else if (player.act == ACT_WALK && circuit.raced && !change.on)      // he has stopped earlier: then it ends as soon as nobody sees it
        for (int x = 4 * floor_int(player.x / 4) + 200; x < player.x + 700 && !ends_at(x); x += 4) {}
}
int track_walks(void) { return circuit.on && stage_top()->place == PLACE_RACE; }

// ---- Its two ends. x: in its own cells

float track_line(float x, float z) {
    if (!circuit.on) return NEVER;
    const float in = x - circuit.from - lean(z), out = circuit.ends ? circuit.to + lean(z) - x : NEVER;
    return fmaxf(fminf(in, out), 0);
}
// Its own z and how far across it is, where it bends. Where the spinner's word stands on the land his street
// only widens into it, and there is no near side: under a letter there is nothing but tar.
#define WIDENS 20
int track_wide(void) { return word_from() > -1e8f; }
static float road(float n, float z) {
    if (track_wide()) return n < WIDENS ? NEVER : z <= 0 ? 0 : z + 8 * (1 - clampf((n - WIDENS) / 32, 0, 1));
    if (n >= BEND) return z;
    const float left = BEND - n, slope = 2 * left * BENDS;
    return (z + left * left * BENDS) / sqrtf(1 + slope * slope);
}
int track_stands(float x, float z, float half) { return track_line(x, z) >= STANDS_FROM + half; }
// Is it still his land? Then this is where on his lap.
int track_land(float x, float z, float* lx) {
    const float n = track_line(x, z);
    if (n >= TRACK_REACHES || fabsf(road(n, z)) < 24 || (z >= 24 && n >= (z < 40 ? BOARDS_FROM : STANDS_FROM) && z < 116)) return 0;
    const float at = x + (x - circuit.from - lean(z) < TRACK_REACHES ? circuit.home_in : circuit.home_out);
    *lx = at - HOME_LAP * floor_int(at / HOME_LAP);
    return 1;
}
float track_across(float x, float z) { return road(track_line(x, z), z); }
