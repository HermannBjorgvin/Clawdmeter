// Clawd's part: what he does, where that takes him, and what comes next. Every
// act (ACTS, tools/voxel/acts.py) has a way in, a loop that may run for as long
// as anybody likes, and a way out; each is a run of drawings (KEYS).
#include "world_rhythm.h"
#include "world_weather.h"
#include <stdio.h>
#include <string.h>

Player player;
Stage stages[MAX_STAGES];
int stage_count;
struct Ride ride;
struct Follow follow;
int call_pending, cheer_pending;
static float call_hold;                // for how long he stays at the glass
static int dropped = -1;               // what he was doing in a room when he was needed, and goes on with. -1: nothing
float hurry, home_x;
struct Press presses[MAX_PRESSES];
struct Thud thuds[2];
struct Splash splashes[2];
struct Beat beat;
static int next_press, next_splash, next_thud;

float vg_pace = 1;
float vg_gap = 7500;                   // the device waits longer (voxel.cpp)
float vg_start = 64;

// ---- Where he is

static inline float so_far_on(float t) { return clampf((t - player.key_ms) / (KEYS[player.key].ms16 * .0625f), 0, 1); }
// Of the drawing that is up.
static inline float takes_him(void) { return player.act == ACT_ROAM ? walk_x : key_advance(&KEYS[player.key]) * voyage_stretch(); }
float player_x(float t) { return player.x + takes_him() * so_far_on(t); }
// Of the way so far, after u of the time: at an even speed, but for getting going
// and stopping.
static float way(float u) {
    const float r = .16f;
    return (u < r ? u * u / (2 * r) : u < 1 - r ? u - r / 2 : (1 - r) - (1 - u) * (1 - u) / (2 * r)) / (1 - r);
}
// How far behind his lane. When he is needed he comes from wherever he is, and that much of it is behind him.
float player_deep(float t) {
    if (player.act == ACT_ROAM) return player.deep + walk_deep * so_far_on(t);
    if (player.deep <= 0 || !calling()) return player.deep;
    for (int i = 0; i < N_DEPTH_MOVES; i++) {
        const DepthMove* m = &DEPTH_MOVES[i];
        if (m->act == player.act && m->seg == player.seg) return player.deep * (1 - way(clampf((t - player.seg_ms - m->t0) / (m->t1 - m->t0), 0, 1)));
    }
    return player.deep;
}
// To the glass and back, as the acts have it. Everything kept in player is in
// these terms; how far that is on this panel, glass_z says.
float player_distance(float t) {
    const float s = t - player.seg_ms;
    float z = player.z;
    for (int i = 0; i < N_DEPTH_MOVES; i++) {
        const DepthMove* m = &DEPTH_MOVES[i];
        if (m->act != player.act || m->seg != player.seg) continue;
        const float lands = m->z0 > player.z ? m->z0 : player.z;     // at the glass he leaps back from it, and walks home from there
        if (player.seg == SEG_OUT && s < m->t0) z = 1 / (1 / player.z + (1 / lands - 1 / player.z) * way(clampf((s / m->t0 - LEAPS) / (LANDS - LEAPS), 0, 1)));       // his size changes evenly
        if (s < m->t0) continue;
        const float u = clampf((s - m->t0) / (m->t1 - m->t0), 0, 1);
        const float from = player.seg == SEG_OUT ? lands : m->z0;      // he may leave from anywhere
        z = from + (m->z1 - from) * way(u);
    }
    return z;
}
// He has been answered: at the next drawing he leaves whatever he is doing
// there, for the jump and the way home that end every call.
#define NOTICES 80                     // ms
static inline int answered(void) { return calling() && player.answered_ms < NEVER / 2; }
float call_way_back(void) {
    for (int i = 0; i < N_DEPTH_MOVES; i++) if (DEPTH_MOVES[i].act == player.act && DEPTH_MOVES[i].seg == SEG_OUT) return DEPTH_MOVES[i].t0;
    return 0;
}
// He hasn't set out for the glass yet: he comes down from his jump first.
static int not_under_way(float t) { return player.seg == SEG_IN && player_distance(t) > LANE_Z - .5f; }
float lap_x(float x) { return stage_top()->place == PLACE_HOME ? x + stage_top()->base : home_x; }

// ---- The ground turns into another place, from where he stands

static struct Turn { float t, speed, dur, dx, dz; int place; } turns[4];      // still to come. dx, dz: from him to where it begins
static int turn_count;
static int visits[N_PLACES];

static void turn_to(int place, float t, float speed, float dur) {
    if (turn_count == 4) return;
    turns[turn_count].place = place;
    turns[turn_count].t = t;
    turns[turn_count].speed = speed;
    turns[turn_count].dur = dur;
    turns[turn_count].dx = turns[turn_count].dz = 0;
    turn_count++;
}
// The same from what he goes in through, a door or a shore, dx and dz from him.
// It sets out so much earlier that the ground under him is new at the same moment
// as from his own feet: in at ms from now t.
static void turn_from(int place, float t, float at, float speed, float dur, float dx, float dz) {
    const float far = sqrtf(dx * dx + dz * dz);
    if (far > at * .001f * speed) speed = fminf(far / fmaxf(at * .001f, .001f), speed * 1.5f);
    if (far > at * .0011f * speed || turn_count == 4) dx = dz = 0;        // too far for that
    else at -= far / speed * 1000;
    turn_to(place, t + at, speed, dur);
    turns[turn_count - 1].dx = dx;
    turns[turn_count - 1].dz = dz;
}
void player_turns(int place, float t, float speed, float dur) { turn_to(place, t, speed, dur); }
void player_turns_not(int place) {
    for (int i = 0; i < turn_count;) if (turns[i].place == place) turns[i] = turns[--turn_count]; else i++;
}
int player_turning(int place) {
    for (int i = 0; i < turn_count; i++) if (turns[i].place == place) return 1;
    return 0;
}
static int lap_block(float x) {        // where a block of his lap begins, near x
    const int at = floor_int(x / 4 + .5f) * 4;
    return at - HOME_LAP * floor_int(at / (float)HOME_LAP);
}
// The same picture, but his lane is so much further before him.
static void lane_goes(int by) {
    for (int i = 0; i < stage_count; i++) stages[i].z += by;
    player.deep += by;
    follow.cam_z += by;
    follow.to += by;
    blocks_moved(by);
}
static void arrive(const struct Turn* from, float t) {
    const int place = from->place;
    if (stage_count && stage_top()->place == place) return;
    const float x = player_x(t);
    if (stage_count && stage_top()->place == PLACE_HOME) home_x = x + stage_top()->base;
    if (stage_count == MAX_STAGES) {
        memmove(stages, stages + 1, (MAX_STAGES - 1) * sizeof(Stage));
        stage_count--;
    }
    Stage* s = &stages[stage_count++];
    // Out and about each visit is to another stretch; at home he is back where
    // he left.
    const int visit = PLACES[place].wide ? visits[place]++ % 40 : 0;
    int arrival = place == PLACE_SEA ? sea_arrival(visit) : visit * 5280;
    const int left = lap_block(home_x);
    // They lie on his lap with their corner.
    const Address* its = gate_of(place);
    const float beside = its ? lap_delta(left - its->x) : 0;
    if (its && !PLACES[place].wide) arrival = fabsf(beside) <= 12 ? left : its->x;
    s->by_gate = its && stage_count > 1 && s[-1].place == PLACE_HOME && fabsf(beside) <= 12 && gate_there(its);
    s->gate = arrival - (its && fabsf(beside) <= 12 ? (int)beside : 0);
    s->gate_out = NO_GATE;
    s->spreads = stage_count > 1 && PLACES[place].town && PLACES[s[-1].place].town;
    if (place == PLACE_HOME) {
        // Some of home can still be there, further out: then this is more of the
        // same, or there would be a seam where the two meet.
        const Stage* there = 0;
        for (int i = 0; i < stage_count - 1; i++) if (stages[i].place == PLACE_HOME) there = &stages[i];
        arrival = there ? floor_int(x / 4 + .5f) * 4 + there->base : left;
        // He is back at the corner he went in by.
        const Address* c = stage_count > 1 && s[-1].by_gate ? gate_of(s[-1].place) : 0;
        if (c && !there) {
            const float past = x + s[-1].base - (PLACES[c->place].wide ? s[-1].gate_out : s[-1].gate);
            if (fabsf(past) <= 16) arrival = lap_block(c->x + floor_int(past / 4 + .5f) * 4);
        }
    }
    s->place = place;
    s->t0 = t;
    s->x = x;
    s->from_x = x + from->dx;
    s->from_z = LANE_Z + player.deep + from->dz;
    s->speed = from->speed;
    s->dur = from->dur;
    s->arrival = arrival;
    s->base = arrival - floor_int(x / 4 + .5f) * 4;
    s->z = s->door = 0;
    if (place == PLACE_OFFICE) office_arrive();
    if (place == PLACE_ROOM) room_arrive();
    if (place == PLACE_CLUB) club_arrive();
}
// Behind a door there is a room, and it is there all the time: its door only shows
// it. deep: where he stands in it, behind his lane.
void player_room(int place, int deep, float t) {
    if (stage_top()->place == place || stage_count == MAX_STAGES) return;
    arrive(&(struct Turn){.speed = 1e5f, .dur = .1f, .place = place}, t);
    stages[stage_count - 1].z = deep;
    stages[stage_count - 1].door = 1;
}
// He stands in it, and from here on that is his lane.
void player_in_room(void) {
    stages[0] = stages[stage_count - 1];
    stage_count = 1;
    stages[0].door = 0;
    lane_goes(-stages[0].z);
}
// And back: his own lane is so far before him, where that x of the lap is.
void player_from_room(int deep, float lap) {
    const Stage room = stages[0];
    arrive(&(struct Turn){.speed = 1e5f, .dur = .1f, .place = PLACE_HOME}, pic.ms);
    stages[0] = stages[stage_count - 1];
    stages[0].arrival = home_x = lap;
    stages[0].base = (int)lap - (room.arrival - room.base);
    stages[1] = room;
    stages[1].door = 1;
    stage_count = 2;
    lane_goes(deep);
    stages[0].z = 0;
}
void player_shut(void) { stage_count = 1; }                    // the door of that room

// ---- Drawings and acts

static inline float facing(void) { return KEYS[player.key].flags & KEY_MIRRORED ? -1 : 1; }
// A new drawing: what happens the moment it appears.
static void key_start(float t) {
    player.key_ms = t;
    const Event* e = &EVENTS[KEYS[player.key].event];
    switch (e->type) {
    case EVENT_PRESS: {
        struct Press* p = &presses[next_press++ % MAX_PRESSES];
        p->t0 = t;
        p->x = player_x(t) + e->x * facing();
        break;
    }
    case EVENT_BEAT:
        beat.count++;
        beat.t0 = t;
        beat.t1 = t + e->amount;
        break;
    case EVENT_AFLOAT: ride.afloat = t; ride.ashore = NEVER; break;
    case EVENT_ASHORE: ride.ashore = t; break;
    case EVENT_UP:     ride.up = t; ride.down = NEVER; break;
    case EVENT_DOWN:   ride.down = t; break;
    case EVENT_THUD: {
        struct Thud* d = &thuds[next_thud++ & 1];
        d->t0 = t;
        d->x = player_x(t);
        d->z = glass_z(player_distance(t));
        scenes_landed(t);
        break;
    }
    case EVENT_SPLASH: {
        struct Splash* s = &splashes[next_splash++ & 1];
        s->t0 = t;
        s->x = player_x(t);
        break;
    }
    }
}
// Before there is a pitch he plays on the green, and before there is a music hall they dance round the fire.
static void comes_out(float t);
static void sets_out(float t);          // his walk ends: the land where he goes comes towards him,
static void turns_back(float t);       // and here home does
static void seg_start(int seg, float t) {
    const Act* a = &ACTS[player.act];
    const float z = player_distance(t);
    if (calling()) player.deep = player_deep(t);
    player.seg = seg;
    player.seg_ms = t;
    player.z = z;
    if (seg == SEG_LOOP) {
        player.loop_ms = t;
        comes_out(t);
    }
    if (seg == SEG_OUT && player.act == ACT_WALK) sets_out(t);
    if (seg == SEG_OUT && a->kind == KIND_TRIP && !track_walks() && !(change.on && voyage_sails())) turns_back(t);       // out on his voyage there is only the sea, and it is on its way out
    if (seg == SEG_OUT && player.act >= ACT_SLIP && player.act <= ACT_CREEP) ice_crossed();
    if (seg == SEG_OUT) track_stops();
    scenes_act(t);
    player.key = seg == SEG_IN ? a->in : seg == SEG_LOOP ? a->loop : a->out;
}
static void act_start(int act, float t) {
    const Act* a = &ACTS[act];
    const int place = act_place(act);
    player.z = player_distance(t);
    player.act = act;
    player.seg = SEG_LOOP;
    player.seg_ms = t;
    player.act_ms = t;
    player.leave = 0;
    player.answered_ms = NEVER;
    for (int i = 0; i < turn_count;) {  // he goes somewhere else after all
        if (turns[i].place == place) i++;
        else turns[i] = turns[--turn_count];
    }
    if (act != ACT_ROAM && act != ACT_ABOARD && act != ACT_SAIL && act != ACT_HAIL && act != ACT_ASHORE && voyage_sails()) voyage_left();
    if (act == ACT_ROAM) walk_starts(player.key);
    else if (!player_turning(place) && act != ACT_PAUSE && !(voyage_sails() && beside.on) && !(track_walks() && (act == ACT_RACE || act == ACT_WALK))) turn_to(place, t + a->at, a->speed, a->dur);      // he looks about wherever he is
    rhythm_act(act, t);
    seg_start(a->in == a->loop || (act == ACT_SAIL && voyage_sails()) || (act == ACT_CREEP && ice_under()) ? SEG_LOOP : SEG_IN, t);
    if (act == ACT_ROAM) player.key = walk_next();
    key_start(t);
}

// ---- What next? Home is where he lives. The other places are for when there
// is work going on.

// They belong to his town: each has an address on his lap (ADDRESSES in world_map.c), where he sets
// out when he comes by, and what the town hasn't got yet in this age he doesn't go to.
#define NOT_AGAIN_MS 240000.0f         // so long he doesn't go to the same place again, and mostly longer
static int trips;                      // so many so far
static float been_ms[N_ADDRESSES];     // when he was last there
static float trip_ms;                  // when he was last out
// How long he stays at least when he has been called.
#define STAYS_MS 4000
static float calm_ms;                  // nobody has needed him since, NEVER: somebody does
// Some of where it goes is still there from the last time, further out. A second
// one of it beside that would show a seam: he waits until it is gone.
static int still_there(int place) { return place != PLACE_HOME && stage_of(place); }
// Only where all of a scene can be seen, 55 cells of it.
static int has_trips(void) { return glass.right - glass.left >= 55 * layout.pixels[0]; }
// Flat out he is only home for a breath, longer or shorter.
// And while nobody works he only goes in at his own door, now and then.
static int at_his_door(void) { return stage_top()->place == PLACE_HOME && fabsf(lap_delta(lap_x(player.x) - DOOR_AT)) < 12; }
static int trip_due(float t) {
    const float home = day.busy == 2 ? vg_gap * (.06f + .18f * rand01(trips, 0, vg_seed + 201)) : vg_gap;
    return has_trips() && !scenes_busy() && ((day.busy && t - trip_ms > home) || (rhythm_goes_home() && at_his_door())) && (calling() || t - calm_ms >= STAYS_MS);
}
// While there is a case in the builders' house nobody dances there, and else there is nothing for him to look into.
static int its_turn(const Address* a) { return a->house != &HOUSES[THEIR_HOUSE] || (a->act == ACT_SLEUTH ? office_case() == A_CASE && house_opens(a->house) : office_case() == NO_CASE); }
static int long_ago(int i, float t) { return t - been_ms[i] > NOT_AGAIN_MS * (1 + .7f * rand01(trips, i, vg_seed + 200)); }
static int is_next(const Address* a) { return player.next == a->act && goes_there(a, floor_int(town.age)); }
int trip_awaits(int i, float t) {
    const Address* a = &ADDRESSES[i];
    return is_next(a) || (goes_there(a, floor_int(town.age)) && a->busy <= day.busy && has_trips() && long_ago(i, t));
}
void player_was_home(float t) {         // he comes from there: neither a visit to his room nor any other is due
    trip_ms = t;
    for (int i = 0; i < N_ADDRESSES; i++) if (ADDRESSES[i].house == &HOUSES[HIS_HOUSE]) been_ms[i] = t;
}
static int home_due(float t) {
    for (int i = 0; i < N_ADDRESSES; i++) if (ADDRESSES[i].act == ACT_IDEA) return long_ago(i, t);
    return 0;
}
// He has danced there since the last.
static int case_due(float t) {
    int is = 0;
    float dance = -NEVER;
    for (int i = 0; i < N_ADDRESSES; i++) {
        if (ADDRESSES[i].act == ACT_SLEUTH) is = i;
        else if (ADDRESSES[i].house == &HOUSES[THEIR_HOUSE]) dance = fmaxf(dance, been_ms[i]);
    }
    return dance >= been_ms[is] && long_ago(is, t);
}
// The one whose address comes next, ACT_WALK: there is none.
static int next_trip(void) {
    const int age = floor_int(town.age);
    int best = -1;
    float nearest = HOME_LAP;
    for (int i = 0; i < N_ADDRESSES; i++) {
        const Address* a = &ADDRESSES[i];
        const float ahead = lap_delta(a->x - lap_x(player.x)), far = ahead < 0 ? ahead + HOME_LAP : ahead;
        if (!goes_there(a, age) || !its_turn(a) || (address_place(a) == PLACE_HOME && !a->on_lap) || far >= nearest || been_ms[i] > pic.ms - NOT_AGAIN_MS) continue;
        nearest = far;
        best = i;
    }
    if (best >= 0) been_ms[best] = pic.ms;
    return best < 0 ? -1 : ADDRESSES[best].act;
}
static float next_step(void) { return key_advance(&KEYS[ACTS[ACT_WALK].out]); }
// So far from here he is there.
static int comes_to(const Address* a, float step) {
    const float d = lap_delta(a->x - lap_x(player.x + step));
    return d >= (arena_waits(a) ? -28 : -3) && d < 3;            // he was needed just there, and has come a little further
}
static int on_his_lap(int act) {
    for (int i = 0; i < N_ADDRESSES; i++) if (ADDRESSES[i].on_lap && ADDRESSES[i].act == act) return 1;
    return 0;
}
// He comes to a full stand: they have been waiting for him, whatever has kept him. But for his bed.
static int waited_for(float t) {
    if (night_soon(t)) return 0;
    for (int i = 0; i < N_ADDRESSES; i++) if (arena_waits(&ADDRESSES[i]) && comes_to(&ADDRESSES[i], next_step())) return has_trips() && !scenes_busy() && t >= calm_ms;
    return 0;
}
// He has been sent to a place on his lap: he walks there first.
static int walks_on_to(int act, float step) {
    for (int i = 0; act >= 0 && i < N_ADDRESSES; i++) if (ADDRESSES[i].on_lap && ADDRESSES[i].act == act && is_next(&ADDRESSES[i])) return !comes_to(&ADDRESSES[i], step);
    return 0;
}
// The one whose address he has just come to. -1: he walks on, to the next.
static int trip_here(float t) {
    if (stage_top()->place != PLACE_HOME) return -1;
    const int age = floor_int(town.age);
    for (int i = 0; i < N_ADDRESSES; i++) {
        const Address* a = &ADDRESSES[i];
        if (!comes_to(a, next_step()) || !goes_there(a, age) || !its_turn(a) || (!arena_waits(a) && a->busy > day.busy && !(a->act == ACT_IDEA && rhythm_goes_home())) || still_there(address_place(a)) || (has_corner(a) && town_at_work(a->x))) continue;
        if (long_ago(i, t) || a->act == ACT_SLEUTH || arena_waits(a)) return i;          // a case waits for him, or they do
    }
    return -1;
}

// Nothing starts on the bridge. So far from its middle he has grass under all
// his feet.
#define OFF_BRIDGE 56
static inline float from_bridge(void) { return lap_delta(lap_x(player.x) - BRIDGE_X); }
static int clear_of_water(void) { return fabsf(from_bridge()) > 62; }
// Nobody comes up to the glass from the bridge, nor from a quay: he gets off it first, by the nearest end. Which way that is. 0: he is off it.
static int off_water(void) {
    const float b = from_bridge();
    const int quay = port_off(lap_x(player.x));
    return quay ? quay : fabsf(b) >= OFF_BRIDGE ? 0 : b <= 0 ? -1 : 1;
}

// While the sea lies beside his home no other place comes up there.
static int walk_done(float t) {
    if (change.on) return 0;           // first he arrives: the camera waits for him, and lets go once he has walked on past it
    if (call_pending) return off_water() <= 0;
    if (voyage_waits()) return 1;
    if (circuit.on) return track_waits();
    return night_here(t) || spot_here() >= 0 || ice_under() || (clear_of_water() && (cheer_pending || (player_settled() && !port.on && (player.leave || (player.next >= 0 && !walks_on_to(player.next, next_step())) || ((trip_due(t) || waited_for(t)) && trip_here(t) >= 0)))));
}
float stays_for(const Act* a) {
    const float hold = calling() ? call_hold : scenes_full() ? scenes_hold() : rhythm_hold(player.act, scenes_hold()), pace = vg_pace * (day.busy == 2 && a->kind == KIND_TRIP ? 1 + .4f * rand01(trips, player.act, vg_seed + 202) : 1);
    return hold / pace;
}
// Where he gets about it is clear from the first round of his loop where he will
// stop: there the corner is waiting that he goes out by. Not if one could see it
// come there, and if he leaves earlier after all it stays where it is.
static void comes_out(float t) {
    Stage* s = &stages[stage_count - 1];
    const Act* a = &ACTS[player.act];
    if (!s->by_gate || !PLACES[s->place].wide || s->place != act_place(player.act)) return;
    float ms = 0, way = 0;
    for (int k = a->loop;; k = k + 1 < a->out ? k + 1 : a->loop) {
        ms += key_ms(&KEYS[k]);
        way += key_advance(&KEYS[k]);
        if ((KEYS[k].flags & KEY_MAY_STOP) && ms >= stays_for(a)) break;
        if (ms > 60000) return;
    }
    for (int k = a->out; k < a->end; k++) way += key_advance(&KEYS[k]);
    if (way > 130 * glass.wide) s->gate_out = floor_int((player_x(t) + way + s->base) / 4 + .5f) * 4;
}
static int loop_done(float t) {
    if (player.act == ACT_WALK) return walk_done(t);
    if (player.act == ACT_BACK) return off_water() >= 0;
    if (player.act == ACT_CREEP) return !ice_under();
    const int enough = player.leave || room_over() || t - player.loop_ms >= stays_for(&ACTS[player.act]);
    return player.act == ACT_SAIL ? voyage_ends(enough, t) : player.act == ACT_ASHORE ? voyage_done() : enough;
}
// The trip he sets out on here has a door to go in by.
static int door_here(float t) {
    if (voyage_back() || track_back()) return 1;
    if (circuit.on) return 0;
    if (call_pending || cheer_pending || !player_settled() || stage_top()->place != PLACE_HOME) return 0;
    const int there = player.next >= 0 ? -1 : spot_here() < 0 && trip_due(t) ? trip_here(t) : -1, act = player.next >= 0 ? player.next : there >= 0 ? ADDRESSES[there].act : -1;
    if (act < 0 || !(door_in(act) || voyage_in(act) || track_in(act))) return 0;
    if (there >= 0) {
        been_ms[there] = t;
        trips++;
    }
    return 1;
}
// Is there a court, a pitch or a track on his way for it, or isn't the town that far? He is told so, or it is a new week.
static int not_yet(int act) {
    for (int i = 0; i < N_ADDRESSES; i++) if (ADDRESSES[i].act == act && (ADDRESSES[i].on_lap || ADDRESSES[i].walks)) return floor_int(town.age) < ADDRESSES[i].from;
    return 0;
}
static int pick(float t) {
    if (player.next >= 0 && not_yet(player.next)) player.next = -1;
    const int next = player.act == ACT_ROAM && player.next >= 0 && room_over() && (act_place(player.next) == PLACE_ROOM || player.next == ACT_PAUSE) ? -1 : player.next, kind = player.act == ACT_AWAY ? KIND_TRIP : ACTS[player.act].kind;        // away from his abacus: that was what he had come for
    player.next = -1;
    if (kind == KIND_TRIP) trip_ms = t;
    if (voyage_sails_on()) return ACT_SAIL;
    if (voyage_back()) {
        player.next = next;
        return ACT_ROAM;
    }
    const int bed = night_next(t);
    if (bed >= 0) {
        player.next = next;
        return bed;
    }
    if (call_pending) {                // beside the brook or the sea he comes up the dry side
        const float b = from_bridge();
        const int off = off_water();
        if (off) return off < 0 ? ACT_BACK : ACT_WALK;
        call_pending = 0;
        if (indoors()) {
            if (next >= 0 && stage_top()->place != PLACE_ROOM && act_place(next) == stage_top()->place) dropped = next;        // he has just come in for that
            return ACT_CALL_HERE;
        }
        dropped = -1;
        if (on_his_lap(next)) player.next = next;                  // he is on his way there still
        return (b < 0 && b > -100) || port_ahead(lap_x(player.x)) ? ACT_CALL_LEFT : ACT_CALL;
    }
    if (cheer_pending && indoors()) {
        cheer_pending = 0;
        return ACT_CHEER;
    }
    if (circuit.on && next != ACT_CHEER) {                 // whatever is next, he drives first, and goes there from home
        if (next != ACT_RACE && next != ACT_WALK) player.next = next;
        if (track_back()) return ACT_ROAM;
        return track_walks() && track_waits() && !change.on ? ACT_RACE : ACT_WALK;
    }
    if (indoors() && dropped >= 0) {
        const int back = dropped;
        dropped = -1;
        if (next < 0) return back;
    }
    const int inside = kind == KIND_TRIP || (kind == KIND_GLASS && indoors());
    if (stage_top()->place == PLACE_ROOM) {                // one thing after the other in there
        const int in_here = next >= 0 && (act_place(next) == PLACE_ROOM || next == ACT_PAUSE) ? room_first(next) : (inside || player.act == ACT_PAUSE) && next < 0 ? (kind == KIND_GLASS ? room_goes_on() : room_next()) : -1;
        if (in_here >= 0) return in_here;
        if (room_middle(next) || door_out(next)) return ACT_ROAM;
    }
    if (inside && door_out(next)) return ACT_ROAM;
    if (player.deep > 0 && (stage_top()->place == PLACE_HOME || stage_top()->door)) {         // he was needed on his way there, and it is answered already: whatever is next, it is on his lane
        walk_to(player.x, 0);
        if (stage_top()->door) door_out_again();
        player.next = next;
        return ACT_ROAM;
    }
    if (next >= 0) {
        player.next = next;
        if (next == ACT_RACE || walks_on_to(next, 0)) return ACT_WALK;           // he walks there, always (door_here)
        player.next = -1;
    }
    if (next >= 0) {
        if (((player.act == ACT_ROAM && fabsf(from_bridge()) < OFF_BRIDGE) || port.on) && ACTS[next].kind == KIND_TRIP) {        // on dry land, and when the sea has left the picture
            player.next = next;
            return ACT_WALK;
        }
        if (!still_there(act_place(next)) || stage_top()->place == act_place(next)) return next;          // the land may have begun to turn into it (sets_out)
        player.next = next;            // later, from home
        return ACT_WALK;
    }
    const int clear = kind == KIND_TRIP || clear_of_water();
    if (cheer_pending && clear) {
        cheer_pending = 0;
        return ACT_CHEER;
    }
    if (player.act == ACT_WALK) {
        const int here = spot_here();
        if (here >= 0) return here;
    }
    const int stays = rhythm_next(t);
    if (stays >= 0) return stays;
    if (ice_under()) return ACT_CREEP; // from the middle of it
    const int there = clear && trip_due(t) ? trip_here(t) : -1;
    if (there >= 0) {
        been_ms[there] = t;
        trips++;
        if (ADDRESSES[there].walks) player.next = ADDRESSES[there].act;
        return ADDRESSES[there].walks ? ACT_WALK : ADDRESSES[there].act;
    }
    return ACT_WALK;
}
static float lasts(int from, int to) {
    float ms = 0;
    for (int i = from; i < to; i++) ms += key_ms(&KEYS[i]);
    return ms;
}
// How far what he goes in through is from him, who is at x on his lap or has left home there. 0: he isn't there, and it is his feet.
static int goes_in(int act, float x, float* dx, float* dz) {
    int i = 0;
    while (i < N_ADDRESSES && (ADDRESSES[i].act != act || ADDRESSES[i].put_by || town.age >= ADDRESSES[i].to + 1)) i++;
    *dx = *dz = 0;
    if (i == N_ADDRESSES || fabsf(lap_delta(ADDRESSES[i].x - x)) > 12) return 0;
    *dx = lap_delta(ADDRESSES[i].in_x - x);
    *dz = ADDRESSES[i].in_z;
    return 1;
}
static void sets_out(float t) {
    if (call_pending || cheer_pending || stage_top()->place != PLACE_HOME) return;
    if (player.next < 0 && clear_of_water() && player_settled() && !port.on && (trip_due(t) || waited_for(t))) {
        const int there = trip_here(t);
        if (there < 0) return;
        been_ms[there] = t;
        trips++;
        player.next = ADDRESSES[there].act;
    }
    if (player.next < 0 || player.next == ACT_RACE || still_there(act_place(player.next))) return;
    const Act *walk = &ACTS[ACT_WALK], *a = &ACTS[player.next];
    float dx, dz;
    if (act_place(player.next) == PLACE_HOME || !goes_in(player.next, lap_x(player.x), &dx, &dz)) return;
    turn_from(act_place(player.next), t, lasts(walk->out, walk->end) + a->at, a->speed, a->dur, dx, dz);
}
static void turns_back(float t) {
    const Act *walk = &ACTS[ACT_WALK], *a = &ACTS[player.act];
    float dx, dz;
    if (door_leads_out()) return;
    const int door = goes_in(player.act, home_x, &dx, &dz);
    const float over = lasts(a->out, a->end);
    if (a->leave_place >= 0) turn_from(a->leave_place, t, a->leave_at, a->leave_speed, a->leave_dur, dx, dz);
    else if (door && player.next < 0) turn_from(PLACE_HOME, t, over + walk->at, walk->speed, walk->dur, dx, dz);
}
// What he does is over. As far as he has come from behind his lane when he was needed, so far he has come.
static void act_next(float t) {
    if (calling()) player.deep = player_deep(t);
    if (player.deep < A_STEP) player.deep = 0;             // from there he couldn't walk back
    act_start(pick(t), t);
}
// This drawing is over: which one is next?
static void key_next(float t) {
    const Act* a = &ACTS[player.act];
    const Key* k = &KEYS[player.key];
    const int cut = t < player.key_ms + key_ms(k) - .01f;
    const float deep = cut ? player_deep(t) : player.deep + walk_deep;
    player.x = cut ? player_x(t) : player.x + takes_him();
    if (player.act == ACT_ROAM) {
        player.deep = fabsf(deep) < .01f ? 0 : deep;       // on his lane is on his lane
        const int next = call_pending && door_lets_go() ? -1 : walk_next();
        if (next < 0 && voyage_boards()) act_start(ACT_ABOARD, t);
        else if (next < 0) {
            if (player.next < 0) player.next = walk_after();
            door_walked();
            act_next(t);
        } else {
            player.key = next;
            key_start(t);
        }
        return;
    }
    if (answered() && player.seg != SEG_OUT) {
        if (!not_under_way(t)) {
            seg_start(SEG_OUT, t);
            key_start(t);
            return;
        }
        if (KEYS[player.key + 1].anim == ANIM_WALKING && player.act != ACT_HAIL) {
            act_next(t);
            return;
        }
    }
    const int up = ice_lets_go(), away = abacus_lets_go();
    if (up >= 0 || away >= 0) {
        act_start(up >= 0 ? ACT_UP : ACT_AWAY, t);
        player.key = up >= 0 ? up : away;
        return;
    }
    const int back = voyage_turns_back();
    if (back >= 0) {
        seg_start(SEG_OUT, t);
        player.key = back;
        key_start(t);
        return;
    }
    const int look = player.seg != SEG_LOOP ? -1 : rhythm_looks(player.act) ? rhythm_look(t) : player.act == ACT_DOZES && !((k->flags & KEY_MAY_STOP) && loop_done(t)) ? abacus_sleeps(t) : -1;
    if (look >= 0) {
        player.key = look;
        key_start(t);
        return;
    }
    if (player.seg == SEG_LOOP && ((k->flags & KEY_MAY_STOP) || player.act == ACT_ASHORE) && (rhythm_looks(player.act) || loop_done(t))) {
        const int then = voyage_goes_on();
        if (then >= 0) act_start(then, t);
        else if (player.act == ACT_WALK && door_here(t)) act_start(ACT_ROAM, t);
        else if (a->out < a->end) {
            seg_start(SEG_OUT, t);
            key_start(t);
        } else act_next(t);
        return;
    }
    player.key++;
    if (player.seg == SEG_IN && player.key == a->loop) seg_start(SEG_LOOP, t);
    else if (player.seg == SEG_LOOP && player.key == a->out) {     // round again
        player.key = a->loop;
        player.z = player_distance(t);
        player.seg_ms = t;
    } else if (player.seg == SEG_OUT && player.key == a->end) {
        const int sails_on = player.act == ACT_HAIL;
        act_next(t);
        if (sails_on && change.on && change.hurry > 0) {       // the meters are nearly there: with no round more
            seg_start(SEG_OUT, t);
            key_start(t);
        }
        return;
    }
    key_start(t);
}
// Everything up to t in its order: the next drawing or the next place,
// whichever is first.
int player_held;
void player_run(float t) {
    if (player_held) {                 // everything stays as it is
        if (player.key_ms < t - 1) player.key_ms = t - 1;
        return;
    }
    for (;;) {
        float over = player.key_ms + key_ms(&KEYS[player.key]);
        if (answered() && player.seg != SEG_OUT && !not_under_way(t)) over = fminf(over, fmaxf(player.answered_ms, player.key_ms));
        float first = over;
        int turn = -1;
        for (int i = 0; i < turn_count; i++) {
            if (turns[i].t <= first) {
                first = turns[i].t;
                turn = i;
            }
        }
        if (first > t) return;
        if (turn < 0) {
            key_next(over);
            continue;
        }
        const struct Turn now = turns[turn];
        for (int i = turn + 1; i < turn_count; i++) turns[i - 1] = turns[i];
        turn_count--;
        arrive(&now, first < player.key_ms ? player.key_ms : first);
    }
}

// ---- What follows him about

// So many cells to the right of the middle he stands there.
void follow_into(float to) {
    const float s = TICK * .001f, w = 7, speed = (to - follow.to) / s;
    follow.to = to;
    follow.cam_z_speed += (w * w * (to - follow.cam_z) + 2 * w * (speed - follow.cam_z_speed)) * s;
    follow.cam_z += follow.cam_z_speed * s;
}
int follow_rests(void) {
    if (fabsf(follow.cam_z) > .01f || fabsf(follow.cam_z_speed) > .1f) return 0;
    follow.cam_z = follow.cam_z_speed = 0;
    return 1;
}
void player_tick(float t) {
    const Key* k = &KEYS[player.key];
    office_street(player.next == ACT_SLEUTH || (day.busy && case_due(t)));
    rhythm_tick(t);
    room_street(player.next == ACT_IDEA || (day.busy && home_due(t)) || rhythm_goes_home());
    door_tick(TICK);
    beside_tick(t);
    voyage_tick(t, TICK);
    track_tick(t);
    arenas_tick(t);
    const float dt = TICK * .001f, speed = takes_him() * 16000 / k->ms16, w = 5.5f;
    float lead_speed, lead = scenes_lead(&lead_speed), out_speed;
    lead += voyage_leads(&out_speed);
    lead_speed += out_speed;
    lead += abacus_leads(&out_speed);
    lead_speed += out_speed;
    follow.cam_speed += (w * w * (player_x(t) - lead - follow.cam_x) + 2 * w * (speed - lead_speed - follow.cam_speed)) * dt;    // on a soft spring
    follow.cam_x += follow.cam_speed * dt;
    const int side = FRAME_SIDE[ANIM_FRAMES[k->anim] + k->frame];
    follow.turn = toward(follow.turn, (k->flags & KEY_MIRRORED ? -side : side) * .01f, TICK / 140);
    if (calling()) calm_ms = NEVER;
    else if (calm_ms > t) calm_ms = t;
    call_tick(t, TICK / hurry);
    hurry = toward(hurry, change.on && change.hurry > 0 ? change.hurry : call_pending && abacus_in_hand() ? 2.7f : call_pending || answered() || room_over() ? 1.9f : 1, TICK / 260);
    while (stage_count > 1 && !stages[1].door && t > stages[1].t0 + (stages[1].dur + .15f + 700 / stages[1].speed) * 1000) {    // nothing left of the oldest
        memmove(stages, stages + 1, (stage_count - 1) * sizeof(Stage));
        stage_count--;
    }
    if (stage_count == 1 && stages[0].z) lane_goes(-stages[0].z);       // he is out at sea
}
// He simply stands there: the drawing every animation begins and ends with.
int player_stands(void) {
    const Key* k = &KEYS[player.key];
    const int f = ANIM_FRAMES[k->anim] + k->frame, still = ANIM_FRAMES[ANIM_WALKING], runs = FRAME_RUNS[f][1] - FRAME_RUNS[f][0];
    return runs == (int)(FRAME_RUNS[still][1] - FRAME_RUNS[still][0]) && !memcmp(&CLAWD_RUNS[FRAME_RUNS[f][0]], &CLAWD_RUNS[FRAME_RUNS[still][0]], runs * sizeof(CLAWD_RUNS[0])) &&
           fabsf(player_distance(world_now()) - LANE_Z) < .5f;
}
// Nothing is under way that ties him to where he is.
int player_settled(void) { return stage_count == 1 && !turn_count; }

// ---- What the rest of the firmware asks of him

void vg_call(float ms) {
    if (calling() && !answered()) return;
    // One long thing in a room: if there is much left of it he goes back to it.
    const Act* a = &ACTS[player.act];
    const int place = stage_top()->place, half = player.act == ACT_ROAM ? player.next >= 0 && (act_place(player.next) == place || player.next == ACT_PAUSE) :
        a->kind != KIND_GLASS && (player.seg == SEG_IN || (player.seg == SEG_LOOP && pic.ms - player.loop_ms < .7f * stays_for(a)));
    if (a->kind != KIND_GLASS && !call_pending) {
        dropped = -1;
        if (half && place == PLACE_ROOM) room_again();
        else if (half && indoors()) dropped = player.act == ACT_ROAM ? player.next : player.act;
    }
    door_turns_back();
    call_pending = 1;
    call_hold = ms;
    player.leave = 1;
}
int vg_calm(void) {
    if (call_pending) {
        call_pending = 0;
        return 1;
    }
    if (!calling()) return 0;
    player.leave = 1;
    call_hold = 0;
    if (!answered()) player.answered_ms = pic.ms + NOTICES;
    return 1;
}
int player_dropped(void) { return dropped; }
int vg_calling(void) { return call_pending || calling(); }
void vg_leave(void) {
    if (vg_calling()) return;
    if (has_trips() && ACTS[player.act].kind != KIND_TRIP && player.next < 0) player.next = next_trip();
    player.leave = 1;
}
void vg_play(int act) {
    if (not_yet(act)) return;
    player.next = act == ACT_ABOARD || act == ACT_ASHORE || act == ACT_HAIL ? ACT_SAIL : act;         // they are part of it
    player.leave = 1;
}
void vg_cheer(void) { cheer_pending = 1; }
int vg_act(void) { return player.act; }
int vg_seg(void) { return player.seg; }
int vg_acts(void) { return N_ACTS; }
const char* vg_name(int act) { return ACT_NAMES[act]; }

void vg_where(char* out, int size) {
    int n = 0;
    out[0] = 0;
    for (int i = 0; i < stage_count && n < size; i++)
        n += snprintf(out + n, size - n, "%s%d%+d@%d", i ? " " : "", stages[i].place, (int)stages[i].base, (int)fminf(pic.ms - stages[i].t0, 99999));
}

// ---- From the beginning

void player_reset(void) {
    dropped = -1;
    memset(&player, 0, sizeof(player));
    stage_count = turn_count = 0;
    walk_reset();
    door_reset();
    voyage_reset();
    track_reset();
    arenas_reset();
    beside_reset();
    memset(visits, 0, sizeof(visits));
    for (int i = 0; i < MAX_PRESSES; i++) presses[i].t0 = -NEVER;
    for (int i = 0; i < 2; i++) splashes[i].t0 = thuds[i].t0 = -NEVER;
    scenes_reset();
    shade_reset();
    rhythm_reset();
    sea_reset();
    ride.afloat = ride.up = NEVER;
    ride.ashore = ride.down = NEVER;
    beat.count = 0;
    beat.t0 = -1e4f;
    beat.t1 = -9e3f;
    follow.cam_speed = follow.turn = follow.cam_z = follow.cam_z_speed = follow.to = 0;
    call_reset();
    player.z = LANE_Z;
    player.x = follow.cam_x = 8;
    call_pending = cheer_pending = trips = 0;
    for (int i = 0; i < N_ADDRESSES; i++) been_ms[i] = -NEVER;
    calm_ms = 0;
    trip_ms = -1e6f;
    hurry = 1;
    home_x = vg_start;
    player.next = -1;
    arrive(&(struct Turn){.speed = 1e5f, .dur = .1f, .place = PLACE_HOME}, -1e6f);
    act_start(ACT_WALK, 0);
}
// In the middle of his walk, as if he had come that way.
static void strolls(float x, float t) {
    walk_reset();
    turn_count = 0;
    call_pending = cheer_pending = 0;
    player.x = x;
    player.z = LANE_Z;
    player.act = ACT_WALK;
    player.leave = 0;
    player.next = -1;
    player.act_ms = t;
    player.answered_ms = NEVER;
    ride.afloat = ride.up = ride.ashore = ride.down = NEVER;
    seg_start(SEG_LOOP, t);
    key_start(t);
    follow.cam_x = x - 5;
    follow.cam_speed = 14.7f;
}
void player_strays(float x) {
    const float t = world_now(), deep = player_deep(t);
    strolls(x, t);
    player.deep = deep;
}
void player_comes_back(float x) {      // to that place on his lane
    walk_to(x, 0);
    act_start(ACT_ROAM, world_now());
}
void player_goes_on(float x) { door_goes_on(x); }
int player_goes_aboard(void) {
    if (!voyage_back()) return 0;
    act_start(ACT_ROAM, world_now());
    return 1;
}
void player_place(float x) {
    const float t = world_now();
    if (stage_top()->door) player_shut();
    if (stage_count > 1 && stage_top()->z && player.deep > 0) lane_goes(-stage_top()->z);        // the sea was just coming
    door_reset();
    voyage_over();
    track_stops();
    strolls(voyage_on_land(x), t);
    beside_tick(t);                    // from his boat he may be back over the line
    player.deep = follow.cam_z = follow.cam_z_speed = follow.to = 0;
    if (stage_top()->place != PLACE_HOME && !track_walks()) turn_to(PLACE_HOME, t, ACTS[ACT_WALK].speed, ACTS[ACT_WALK].dur);
}
void player_home(float lap) {
    Stage* s = &stages[0];
    memset(s, 0, sizeof(*s));
    s->place = PLACE_HOME;
    s->t0 = -NEVER;
    s->speed = 1e5f;
    s->dur = .1f;
    s->arrival = lap;
    s->x = s->from_x = lap;
    s->from_z = LANE_Z;
    stage_count = 1;
    beside_reset();
    voyage_reset();
    track_reset();
    home_x = lap;
    for (int i = 0; i < MAX_PRESSES; i++) presses[i].t0 = -NEVER;
    for (int i = 0; i < 2; i++) splashes[i].t0 = thuds[i].t0 = -NEVER;
    scenes_home();
    rhythm_opened();
    follow.turn = 0;
    call_reset();
    calm_ms = world_now();
    hurry = 1;
    player_place(lap);
}
const Key* keys_far(int from, int to, float cells) {
    float all = 0;
    for (int i = from; i < to; i++) all += key_advance(&KEYS[i]);
    if (all <= 0) return &KEYS[from];
    cells -= all * floor_int(cells / all);
    while (from < to - 1 && (cells -= key_advance(&KEYS[from])) >= 0) from++;
    return &KEYS[from];
}
const Key* loop_key_far(int act, float cells) { return keys_far(ACTS[act].loop, ACTS[act].out, cells); }
const Key* loop_key_after(int act, float ms) {
    const Act* a = &ACTS[act];
    float all = 0;
    for (int i = a->loop; i < a->out; i++) all += key_ms(&KEYS[i]);
    ms -= all * floor_int(ms / all);
    int i = a->loop;
    while (i < a->out - 1 && (ms -= key_ms(&KEYS[i])) >= 0) i++;
    return &KEYS[i];
}
void player_younger(float by) {
    float* const clocks[] = {&player.act_ms, &player.answered_ms, &player.seg_ms, &player.loop_ms, &player.key_ms, &beat.t0, &beat.t1,
                             &ride.afloat, &ride.ashore, &ride.up, &ride.down, &trip_ms, &calm_ms, &splashes[0].t0, &splashes[1].t0, &thuds[0].t0, &thuds[1].t0};
    for (int i = 0; i < (int)(sizeof(clocks) / sizeof(clocks[0])); i++) clock_back(clocks[i], by);
    for (int i = 0; i < MAX_STAGES; i++) clock_back(&stages[i].t0, by);
    for (int i = 0; i < 4; i++) clock_back(&turns[i].t, by);
    for (int i = 0; i < MAX_PRESSES; i++) clock_back(&presses[i].t0, by);
    for (int i = 0; i < N_ADDRESSES; i++) clock_back(&been_ms[i], by);
    voyage_younger(by);
    track_younger(by);
    rhythm_younger(by);
}
// Only while he is settled: there is one stage then.
void player_shift(float by) {
    walk_shift(by);
    player.x -= by;
    follow.cam_x -= by;
    stages[0].x -= by;
    stages[0].from_x -= by;
    stages[0].base += (int32_t)by;
    if (stages[0].place == PLACE_HOME) stages[0].base = wrap_int(stages[0].base, HOME_LAP);
    sea_shift(by);
    voyage_shift(by);
    beside_shift(by);
    for (int i = 0; i < 2; i++) {
        splashes[i].x -= by;
        thuds[i].x -= by;
    }
    for (int i = 0; i < MAX_PRESSES; i++) presses[i].x -= by;
}
