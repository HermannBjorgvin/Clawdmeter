// The places he goes to: one row for each (PLACES), and what more than one of
// them uses. The ground of a place, asked for every block of every picture, and
// what stands there are in the file of that place. Nothing of it is kept: it
// follows from where and when (world_blocks.c remembers the ground that stands
// still).
#include "world_places.h"
#include "world_room.h"
#include "world_weather.h"

// ---- What more than one of them uses

// Which key of an act's loop is on after ms, and how far its feet have
// carried it by then.
int loop_key(int act, float ms, float* way) {
    const Act* a = &ACTS[act];
    float round_ms = 0, round_way = 0;
    for (int k = a->loop; k < a->out; k++) {
        round_ms += key_ms(&KEYS[k]);
        round_way += key_advance(&KEYS[k]);
    }
    if (ms < 0) ms = 0;
    const int rounds = floor_int(ms / round_ms);
    float d = rounds * round_way;
    int k = a->loop;
    ms -= rounds * round_ms;
    while (k < a->out - 1 && ms >= key_ms(&KEYS[k])) {
        ms -= key_ms(&KEYS[k]);
        d += key_advance(&KEYS[k]);
        k++;
    }
    if (way) *way = d + key_advance(&KEYS[k]) * clampf(ms / key_ms(&KEYS[k]), 0, 1);
    return k;
}
void woods(Look* k, float x, float z, int ix, int iz) {
    const float n = noise_round(x / 44, z / 34, 3, 24);
    const int bx = floor_int(x / 8), bz = floor_int(z / 8);
    k->h = (int)(9 + (z - 92) * .10f + 20 * n * clampf((z - 92) / 70, 0, 1) + (rand01(bx, bz, 30) > .45f ? 4 + 9 * rand01(bx, bz, 31) : 0));
    const float leaf = .8f + .4f * rand01(ix, iz, 32);
    top(k, 74 * leaf, 122 * leaf, 62 * leaf, 1);
    front(k, 44, 78, 44);
    k->kind = K_PLAIN;
}
void meadow(Look* k, int ix, int iz) {
    top(k, 78, 128, 66, 1 + grain_at(ix, iz) * .14f);
    front(k, 50, 84, 46);
}
static int guest_count;
// One more, 0: there are enough. It is drawn as number guest_number of them.
Body* guest_next(void) { return guest_count < MAX_GUESTS ? &guests[guest_count++] : 0; }
// Somebody else, on key k, in this light.
void guest_put(int k, int mirrored, float x, float z, float h, float r, float g, float b) {
    Body* who = guest_next();
    if (!who) return;
    who->frame = ANIM_FRAMES[KEYS[k].anim] + KEYS[k].frame;
    who->thick = ANIM_THICK[KEYS[k].anim];
    who->mirrored = mirrored;
    who->light[0] = r;
    who->light[1] = g;
    who->light[2] = b;
    prop_put(GUEST + guest_number(who) - 1, x, z, h, 1);
}

// ---- What there is to know of each place (Place)

void none_ground(const Stage* s, float x, float z, int ix, int iz, Look* k) {
    (void)s, (void)x, (void)z, (void)ix, (void)iz;
    nothing(k);
    k->h = -30;
}

const Place PLACES[N_PLACES] = {
    [PLACE_NONE] = {none_ground, .moves = EVERYWHERE, .light = {1, 1, 1}},
    [PLACE_HOME] = {home_ground, home_props, .tree = 100, .snows = 1, .town = 1, .over = {OUTDOORS}},
    [PLACE_RACE] = {race_ground, race_props, .wide = 1, .tree = 100, .flood = 44, .snows = 1, .town = 1, .over = {OUTDOORS}, .light = {1, 1, 1}},
    [PLACE_SEA] = {sea_ground, sea_props, .moves = EVERYWHERE, .wide = 1, .tree = 100, .over = {OUTDOORS}},
    [PLACE_SKY] = {clouds_ground, clouds_props, .moves = EVERYWHERE, .open = 1, .wide = 1, .tree = 62, .over = {OUTDOORS}, .by_the_hour = 1, .light = {1, 1, 1.04f}},
    [PLACE_COURT] = {court_ground, .tree = 100, .snows = 1, .town = 1, .over = {OUTDOORS}},
    [PLACE_CLUB] = {club_ground, club_props, .moves = {-1000, 44}, .walls = {64, 80}, .light = {.84f, .74f, .84f}},
    [PLACE_CITY] = {city_ground, city_props, .wide = 1, .tree = 100, .flood = 56, .snows = 1, .town = 1, .over = {OUTDOORS}, .light = {1, 1, 1}},
    [PLACE_PITCH] = {pitch_ground, .tree = 100, .snows = 1, .town = 1, .over = {OUTDOORS}},
    [PLACE_SERVERS] = {servers_ground, servers_props, .moves = {16, 308}, .tree = 100, .flood = 255, .snows = 1, .town = 1, .over = {OUTDOORS}},
    [PLACE_OFFICE] = {room_ground, office_props, .walls = {56, 48}, .wide = 1, .inside = &OFFICE, .lit = room_light},
    [PLACE_ROOM] = {room_ground, room_props, .walls = {56, 48}, .wide = 1, .inside = &HIS_ROOM, .lit = room_light},
};
void flood_light(int place, float z, float* rgb) {
    static const float lamp[3] = {1, .98f, .94f};
    if (place == PLACE_SERVERS) {      // the same all over it. Nobody lights a field: what there is comes from the racks
        for (int i = 0; i < 3; i++) rgb[i] = day.tint[i] * (1 + day.night * (z < 16 ? .15f : .35f));
        return;
    }
    const float much = day.night * (z >= PLACES[place].flood ? .42f : place == PLACE_CITY ? .70f : .95f);        // street lamps are no floodlights
    for (int i = 0; i < 3; i++) rgb[i] = day.tint[i] + (lamp[i] - day.tint[i]) * much;
}
void place_light(int place, float* rgb) {
    const float* light = PLACES[place].light;
    for (int i = 0; i < 3; i++) rgb[i] = light[0] > 0 ? light[i] : fminf(day.tint[i], 1);
}

// ---- Their corners on his lap

float gate_comes(const Address* c) { return c->walks ? 0 : town_comes(c->built ? c->built : c->from, c->x, 0); }
int gate_there(const Address* c) { return gate_comes(c) >= 1 && !town_at_work(c->x) && town_since(AGE_OF_LIGHT, c->x) == (town_there() >= AGE_OF_LIGHT); }
// Its edge is not cut straight: a block of the outermost is missing here and there.
int gate_laid(const Address* c, float x, float z) {
    if (x < c->laid.left || x >= c->laid.right || z < c->laid.near || z >= c->laid.back) return 0;
    if (c->on_lap) return town_street(c->x) < AGE_20TH ? z >= 8 && z < STAND_AT : z >= -8 || z >= word_from();             // nothing pale under a letter, and its edges are straight
    const int edge = x < c->laid.left + 4 || x >= c->laid.right - 4 || z >= c->laid.back - 4;
    return !edge || rand01(floor_int(x / 4), floor_int(z / 4), 76) > .35f;
}
// The one whose ground this is of his lap: while it is being laid one block of it after the other.
static const Address* gate_under(float lx, float z) {
    for (int i = 0; i < N_ADDRESSES; i++) {
        const Address* c = &ADDRESSES[i];
        if (!has_corner(c)) continue;
        const float x = lx - c->x;
        if (!gate_laid(c, x, z)) continue;
        const float comes = gate_comes(c);
        return comes >= 1 || comes > .05f + .85f * rand01(floor_int(x / 4), floor_int(z / 4), 77) ? c : 0;
    }
    return 0;
}
int gate_at_home(float lx, float z, Look* k) {
    const Address* c = gate_under(lx, z);
    if (!c) return 0;
    const float x = lx - c->x;
    const Stage its = {.place = c->place, .t0 = -NEVER, .gate_out = NO_GATE};
    Look its_own = *k;
    PLACES[c->place].ground(&its, x, z, floor_int(x / 4), floor_int(z / 4), &its_own);
    if (its_own.kind == K_RACK) {      // they come up, and go down once before they are of light
        float left;
        const float light = town_comes(AGE_OF_LIGHT, c->x, &left), up = light > 0 && light < 1 ? fmaxf(1 - 1.8f * light, fminf((light - .62f) * 2.64f, 1)) : gate_comes(c);
        its_own.h *= up;
        if (its_own.h < 1) return 0;
    }
    *k = its_own;
    return 1;
}
int gate_snow(float lx, float z) {
    const Address* c = gate_under(lx, z);
    return c ? snow_there(c->place, z, floor_int((lx - c->x) / 4), floor_int(z / 4)) : -1;
}
float gate_clears(float lx, float z) {
    for (int i = 0; i < N_ADDRESSES; i++) {
        const Address* c = &ADDRESSES[i];
        const float x = lx - c->x;
        if (has_corner(c) && !c->walks && x > c->laid.left - 6 && x < c->laid.right + 6 && z > c->laid.near - 8 && z < c->laid.back + 6) return town_clears(c->built ? c->built : c->from, c->x);
    }
    return 0;
}
int gate_grows(float cx, float* from, float* to, int* near, int* back) {
    for (int i = 0; i < N_ADDRESSES; i++) {
        const Address* c = &ADDRESSES[i];
        const float x = on_this_lap(c->x, cx);
        if (!has_corner(c) || c->walks || !in_sight(x - cx, 190) || !town_at_work(c->x) || (gate_comes(c) >= 1 && c->place != PLACE_SERVERS)) continue;
        *from = x + c->laid.left;
        *to = x + c->laid.right;
        *near = c->laid.near;
        *back = c->laid.back;
        return 1;
    }
    return 0;
}
const Address* same_gate(const Stage* a, const Stage* b, float* x) {
    const Stage *home = a->place == PLACE_HOME ? a : b, *there = home == a ? b : a;
    const Address* c = gate_of(there->place);
    if (home->place != PLACE_HOME || !c || !there->by_gate || !gate_there(c)) return 0;
    const int at = (home == b && there->gate_out != NO_GATE ? there->gate_out : there->gate) - there->base;
    if (wrap_int(at + home->base - c->x, HOME_LAP)) return 0;
    *x = at;
    return c;
}
// Its things, on the stage whose turn it is: x in its own cells.
static void gate_put(const Address* c, float x) {
    const Stage* s = &stages[prop_stage];
    float at;
    if (prop_stage + 1 < stage_count && same_gate(s, s + 1, &at) == c && fabsf(at + s->base - x) < 1) return;            // the next one has them already
    if (prop_stage && same_gate(s - 1, s, &at) == c && fabsf(at + s->base - x) < 1) prop_stood = s - 1;
    // On his lap they are raised, whole, or their lamps would hang in the air for hours; and once more when they are to be of light.
    const int home = s->place == PLACE_HOME;
    float solid = !of_light(c->place), light = !solid;
    if (home) light = town_comes(AGE_OF_LIGHT, c->x, &solid);
    for (int i = 0; i < 2; i++) {
        if (!c->things[i].id) continue;
        const float at_x = x + c->things[i].x, up = home ? fminf(solid, gate_comes(c)) : solid;
        if (up > 0) prop_put_grown(c->things[i].id, at_x, c->things[i].z, up);
        prop_light = 1;
        if (light > 0) prop_put_grown(c->things[i].id, at_x, c->things[i].z, light);
        prop_light = 0;
    }
    if (c->place == PLACE_SERVERS && (!home || gate_there(c))) town_mill(x + MILL_X - c->x);
    prop_stood = 0;
}
static void gates_put(const Stage* s, float cx) {
    for (int i = 0; i < N_ADDRESSES; i++) {
        const Address* c = &ADDRESSES[i];
        if (!has_corner(c)) continue;
        if (s->place == PLACE_HOME) {
            const float x = on_this_lap(c->x, cx);
            if (in_sight(x - cx, 190) && gate_comes(c) > 0) gate_put(c, x);
            if (c->on_lap && in_sight(x - cx, 190)) arena_people(c, x, cx);
        } else if (s->place == c->place) {
            gate_put(c, s->gate);
            if (s->gate_out != NO_GATE) gate_put(c, s->gate_out);
        }
    }
}

void ground_at(const Stage* s, float x, float z, Look* k) {
    k->glow = 0;
    k->kind = K_PLAIN;
    k->full = 0;
    k->h = 0;
    if (behind_walls(s, x, z)) nothing(k);
    else PLACES[s->place].ground(s, x, z, floor_int(x / 4), floor_int(z / 4), k);
}
void places_props(void) {
    prop_count = guest_count = 0;
    for (prop_stage = 0; prop_stage < MAX_STAGES; prop_stage++) {
        if (!stage_there(prop_stage)) continue;
        const Stage* s = &stages[prop_stage];
        if (PLACES[s->place].props) PLACES[s->place].props(s, pic.cam_x + s->base, (pic.ms - s->t0) * .001f);
        gates_put(s, pic.cam_x + s->base);
    }
}
