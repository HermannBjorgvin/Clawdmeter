// Out to sea and ashore again. His path ends at a quay (world_port.c), and his boat lies
// at it. He hops in, gets his sail out and is off, and the quay goes out of the picture
// behind him; when he has seen enough of the sea the next coast comes into it ahead. He
// comes in at the quay there, hops out, and his path goes on: it is his home again, a
// little further along his lap, before the duck pond (tools/voxel/moves/aboard.py has the
// drawings).
//
// He walks and sails on one and the same lane, and nothing turns into anything: the sea
// lies beside his home from the edge of the quay on, and then his home beside the sea.
//
// He is needed: on a quay he goes back to where there is land all the way up to the glass,
// out of his boat onto the quay first, and afterwards he goes aboard again. Under sail he
// heaves to and waves from his boat (ACT_HAIL), and sails on.
#include "world_places.h"
#include "world_shapes.h"

#include <string.h>

#define LEAVES_AT 908                  // the edges of the two quays, on his lap: the orchard is before the one,
#define LANDS_AT 752                   // and behind the other, and then comes the pond
#define STANDS 9                       // so far from the edge he stands
#define RIGHT_OF 26                    // from there to the middle of his boat, when he leaves
#define LEFT_OF (-29)                  // and when he has come back
#define MOST_ROUNDS 8                  // of his drawings from when he makes for the land until he lies there
#define LOOKS_AHEAD 15                 // cells: the picture shows him and his boat

static struct {
    int on;                            // he is on his way to his boat, or in it
    int lands, rounds;                 // he makes for the land, and so many rounds until he lowers his sail
    float berth, stretch;              // there his boat lies, or will, the world's x, and by so much he stretches his way to it
    float lit;                         // his boat, 1: as bright as he is
    float ahead, led;                  // so far it looks to where he is going, 0 to 1, and in cells
    int drifts;                        // so many drawings of ACT_HAIL further he is in the picture, while the world stands still
} voyage;
static int voyages;                    // so many so far: each is over another stretch of the sea

void voyage_reset(void) {
    memset(&voyage, 0, sizeof(voyage));
    voyage.stretch = 1;
    port.on = 0;
}
// He does something else. His boat stays where it is, and what the camera was about it goes on with.
void voyage_left(void) {
    voyage.on = voyage.lands = voyage.rounds = 0;
    voyage.stretch = 1;
}
void voyage_over(void) {
    voyage_left();
    voyage.ahead = voyage.led = 0;
}
void voyage_younger(float by) { (void)by; }
void voyage_shift(float by) { voyage.berth -= by; }

// Somebody needs him, or the meters come and he has to be done (world_change_rings.c).
static int needed(void) { return vg_calling() || change.hurry > 0; }

// ---- What he does, one after the other

static int to_his_boat(void) {
    const float x = voyage.berth - RIGHT_OF;
    if (x < player.x) return 0;
    voyage.on = 1;
    walk_to(x, 0);
    walk_then(ACT_ABOARD);
    return 1;
}
// Does he go there by his boat? Then the land ahead of him ends at a quay from now on, and he sets out for it.
int voyage_in(int act) {
    const Stage* home = stage_top();
    if (act != ACT_SAIL || change.on || home->place != PLACE_HOME) return 0;
    const float at = on_this_lap(LEAVES_AT, player.x + home->base + HOME_LAP / 2) - home->base;
    if (!port_opens(1, LEAVES_AT, PLACE_SEA, at, sea_arrival(voyages % 40))) return 0;
    voyages++;
    voyage_left();
    voyage.lit = 0;
    voyage.berth = at - STANDS + RIGHT_OF;
    return to_his_boat();
}
// So far he gets in a round of his drawings, and from when he lowers his sail until he lies there.
static float round_goes(void) {
    float far = 0;
    for (int i = ACTS[ACT_SAIL].loop; i < ACTS[ACT_SAIL].out; i++) far += key_advance(&KEYS[i]);
    return far;
}
static float last_goes(void) {
    float far = 0;
    for (int i = ACTS[ACT_ASHORE].in; KEYS[i].anim == ANIM_SAILING_SCENE; i++) far += key_advance(&KEYS[i]);
    return far;
}
// From here he makes for the land, and comes to it as a round of his drawings ends. It has to be so far ahead that nobody sees it yet.
static void makes_for_land(void) {
    for (int n = 1; n <= MOST_ROUNDS; n++) {
        const float way = n * round_goes() + last_goes(), off = LEFT_OF + STANDS, at = floor_int((player.x + way - off) / 4 + .5f) * 4;
        if (!port_opens(-1, LANDS_AT, PLACE_HOME, at, LANDS_AT)) continue;
        voyage.berth = at + off;
        voyage.stretch = (voyage.berth - player.x) / way;
        voyage.rounds = n;
        voyage.lands = 1;
        home_x = LANDS_AT;
        return;
    }
}
// He hove to on his way there, and begins a round.
static void makes_for_it_again(void) {
    const float far = voyage.berth - player.x;
    const int n = floor_int((far - last_goes()) / round_goes() + .5f);
    voyage.rounds = n > 1 ? n : 1;
    voyage.stretch = far / (voyage.rounds * round_goes() + last_goes());
}
// Is he near enough to answer from the quay? Then he lands first.
static inline int nearly_there(void) { return voyage.lands && voyage.rounds <= 2; }
static inline int hails(void) { return call_pending && !change.on && !nearly_there(); }
// Is that the end of his sailing? enough: he has been out for as long as he likes.
int voyage_ends(int enough, float t) {
    (void)t;
    if (!voyage.on) return enough;
    if (hails()) return 1;
    if (change.hurry > 0) return 1;                        // the meters come: from the sea to dry land, as Anthropic has drawn it
    if (player.key != ACTS[ACT_SAIL].out - 1) return 0;
    if (voyage.lands) return !--voyage.rounds;
    if (enough) makes_for_land();
    return 0;
}
// He has come to the end of a round of what he does: does the voyage know what is next? -1: no.
int voyage_goes_on(void) {
    if (!voyage.on) return -1;
    if (player.act == ACT_SAIL && hails()) {
        call_pending = 0;
        voyage.stretch = 1;
        return ACT_HAIL;
    }
    return player.act == ACT_ABOARD ? ACT_SAIL : player.act == ACT_SAIL && voyage.lands && !(change.hurry > 0) ? ACT_ASHORE : -1;
}
int voyage_sails(void) { return voyage.on; }
float voyage_stretch(void) { return KEYS[player.key].anim == ANIM_SAILING_SCENE ? voyage.stretch : 1; }
// He has answered from his boat, and is under sail again.
int voyage_sails_on(void) {
    if (player.act != ACT_HAIL) return 0;
    if (voyage.lands) makes_for_it_again();
    return 1;
}
// Before him his path ends at the quay, and he isn't on his way to his boat: he was needed, or the meters came, and that is over.
int voyage_waits(void) { return !voyage.on && port.on && port.side > 0 && stage_top()->place == PLACE_HOME; }
// There is no other way on from here.
int voyage_back(void) {
    if (player.act == ACT_ASHORE) voyage_left();
    return !call_pending && voyage_waits() && to_his_boat();
}
// He is put down there: not into the sea.
float voyage_on_land(float x) {
    if (!port.on || !beside.on) return x;
    const float edge = beside.at - port.side * (STANDS + 2);
    return port.side > 0 ? fminf(x, edge) : fmaxf(x, edge);
}

// ---- He is needed in the middle of it

int voyage_boards(void) { return voyage.on && !call_pending && walk_after() == ACT_ABOARD; }
int voyage_turns_back(void) {
    if (!needed() || player.act != ACT_ABOARD || player.seg != SEG_IN) return -1;
    const int back = BOAT_LIES[player.key - ACTS[ACT_ABOARD].in].back;
    return back ? ACTS[ACT_ABOARD].out + back - 1 : -1;
}
int voyage_done(void) { return player.key == ACTS[ACT_ASHORE].out - 1 || (needed() && BOAT_LIES[player.key - ACTS[ACT_ABOARD].in].back); }

// ---- A change comes in the middle of it (world_change_corner.c, world_change_rings.c)

void voyage_resumes(float x) {
    player.x += x - player_x(world_now());
    if (player.act == ACT_HAIL) {
        player.key += voyage.drifts;
        player.seg = player.key >= ACTS[ACT_HAIL].out ? SEG_OUT : player.key >= ACTS[ACT_HAIL].loop ? SEG_LOOP : SEG_IN;
        voyage.drifts = player.leave = 0;
        player.next = -1;
        return;                        // he makes for the land from where he sails on
    }
    if (!voyage.lands) return;
    float way = 0;
    const int out = ACTS[ACT_SAIL].out, loop = ACTS[ACT_SAIL].loop, lands = ACTS[ACT_ASHORE].in;
    if (player.act == ACT_SAIL) {
        for (int i = player.key; i < out; i++) way += key_advance(&KEYS[i]);
        for (int i = loop; i < out; i++) way += (voyage.rounds - 1) * key_advance(&KEYS[i]);
    }
    for (int i = player.act == ACT_SAIL ? lands : player.key; KEYS[i].anim == ANIM_SAILING_SCENE; i++) way += key_advance(&KEYS[i]);
    if (way > 1) voyage.stretch = (voyage.berth - player.x) / way;
}
// His boat falls behind the picture, and in it he goes on with what he does.
const Key* voyage_drifts(float ms) {
    voyage.drifts = 0;
    while (player.key + voyage.drifts < ACTS[ACT_HAIL].end - 1 && (ms -= key_ms(&KEYS[player.key + voyage.drifts])) >= 0) voyage.drifts++;
    return &KEYS[player.key + voyage.drifts];
}
int voyage_stows(uint8_t* frames) {
    if ((player.act != ACT_ABOARD && player.act != ACT_ASHORE) || KEYS[player.key].anim != ANIM_ABOARD) return 0;
    const int back = BOAT_LIES[player.key - ACTS[ACT_ABOARD].in].back;
    int n = 0;
    if (back) for (int i = back > 1 ? back - 1 : 1; i < SAIL_AWAY; i++) frames[n++] = KEYS[ACTS[ACT_ABOARD].out + i].frame;
    return n;
}
float voyage_hops(float x) {
    const float far = voyage.berth - (port.side > 0 ? RIGHT_OF : LEFT_OF) - x;
    return fabsf(far) > 4 ? far : 0;
}

// ---- The camera, and his boat

void voyage_tick(float t, float dt) {
    (void)t;
    port_tick();
    const Key* k = &KEYS[player.key];
    const int boards = player.act == ACT_ABOARD || (player.act == ACT_ROAM && voyage.berth - player.x < RIGHT_OF + 12);
    const int lands = voyage.lands && voyage.berth - player.x < 150 && !(player.act == ACT_ASHORE && player.seg == SEG_LOOP);
    voyage.ahead = toward(voyage.ahead, voyage.on && ((boards && k->anim != ANIM_SAILING_SCENE) || lands), dt / 1500);
    voyage.lit = toward(voyage.lit, player.act == ACT_ABOARD || player.act == ACT_HAIL || (voyage.on && player.act == ACT_SAIL) || (player.act == ACT_ASHORE && player.seg == SEG_IN), dt / 1500);
}
float voyage_leads(float* speed) {
    const float now = -LOOKS_AHEAD * ease(voyage.ahead);
    *speed = (now - voyage.led) / (TICK * .001f);
    voyage.led = now;
    return now;
}
// How the boat lies in this drawing of his, 0: it is in it.
static const Lies* boat_lies(void) {
    static const Lies still;
    if (player.act == ACT_SAIL) return 0;
    if (player.act != ACT_ABOARD && player.act != ACT_ASHORE && player.act != ACT_HAIL) return &still;
    const Lies* l = &BOAT_LIES[player.act == ACT_HAIL ? HAIL_LIES + player.key + voyage.drifts - ACTS[ACT_HAIL].in : player.key - ACTS[ACT_ABOARD].in];
    return l->drawing == NO_BOAT ? 0 : l;
}
// His drawings with the boat have its keel on their lowest row, seven cells under what he hops from.
#define KEEL (QUAY_H - 7.0f)
#define FLOOR 5                        // over its keel: there he stands in it
float voyage_lift(void) {
    const int anim = change.him > 0 ? change.him_anim : KEYS[player.key].anim;
    const int sails = player.act == ACT_ABOARD || player.act == ACT_ASHORE || (voyage.on && player.act == ACT_SAIL && player.seg == SEG_LOOP);
    return anim == ANIM_ABOARD || (sails && anim == ANIM_SAILING_SCENE) ? KEEL - day.path_h : 0;
}
// If the meters of a round glass come while he waves, it goes down with him before the last of the water does.
float voyage_floats(void) { return !change.on || !change.wave.tiled ? 1 : player.act == ACT_HAIL && pic.anim != ANIM_SAILING_SCENE ? change_lasts(pic.x, pic.z) : clampf(change_comes(pic.x, pic.z), 0, 1); }
// In drawings that know of no boat he stands on its floor.
float voyage_stands(void) { return player.act == ACT_HAIL && pic.anim != ANIM_ABOARD && pic.anim != ANIM_SAILING_SCENE ? FLOOR * voyage_floats() : 0; }
// At its quay, or out at sea under him.
void voyage_boat(int sea_base) {
    const Lies* l = boat_lies();
    const int hails = player.act == ACT_HAIL;
    if (!l || !(port.on || hails)) return;
    const float lift = voyage_lift(), u = ease(voyage.lit);
    float light[3];
    clawd_light(light);                // with him in it it is as bright as he is: in the next drawing it is one with him
    for (int i = 0; i < 3; i++) light[i] = fminf(day.tint[i], 1) * (1 - u) + light[i] * u;
    const float bobs = .4f * sine(turns_of(3900)) * (1 - u), keel = hails ? pic.lift + day.path_h : lift ? lift + day.path_h : KEEL + bobs;
    prop_floats = hails ? FLOATS_LAST : FLOATS;
    guest_put(ACTS[ACT_G_BOAT].loop + l->drawing, 0, (hails ? pic.x : voyage.berth) + sea_base, -.006f, keel - l->lower, light[0], light[1], light[2]);
    prop_floats = 0;
}
