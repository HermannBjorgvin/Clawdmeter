// What happens at home now and then: he plays for whoever ran from him, the
// ducks walk him to the pond, and a bug that sat in his vegetables gets thrown
// very far, and comes back. One of them at a time, and all of it gives way when
// somebody is needed. Everybody in it walks in from the edge or was there
// already, and leaves the same way.
//
// x is that of the lap, z the distance from his lane, as in world_places.c;
// where they are is worked out in ticks, like him (scenes_tick), and drawn
// from there (scenes_props).
#include "world_weather.h"
#include <string.h>

int vg_laps;

static float now;                      // the last tick
static float his_x;                    // on the lap that is nearest to the scenes
static float half_view;                // so many cells of his lane there are to either side of the middle

static inline int by_day(void) { return day.night < .5f; }
static inline int at_home(void) { return stage_count && stage_top()->place == PLACE_HOME; }      // none yet on the way from the meters
static inline float since(float t0) { return (pic.ms - t0) * .001f; }
// Out of sight, on this side of the picture (-1 left), at that distance.
static float camera_x(void) { return his_x + follow.cam_x - player_x(now); }
static float edge_x(float z, int side, float own_half) { return side * fmaxf(side * his_x, side * camera_x()) + side * ((glass.right - glass.left) * .5f * (z + LANE_Z) / glass.focal + own_half + 1); }
static inline int out_of_sight(float x, float z, float own_half) {
    return fabsf(x - camera_x()) > (glass.right - glass.left) * .5f * (z + LANE_Z) / glass.focal + own_half;
}

// ---- The concert in the orchard, for whoever is there

#define BUSH_X (TUNE_X + 33)           // the rabbit sits behind it until he plays
#define BUSH_Z 25
#define BEAT 375.0f                    // ms, six to a phrase
#define PHRASES_AT 1000.0f             // the first one begins, ms into the act
#define FULL_HOLD 5000                 // so he plays three of them

static struct {
    int count, next;                   // how often he has played, and when all of them come again
    int on, full;
    float t0, x;                       // the act began then, and there
    float over;                        // he has lowered the trumpet, NEVER: not yet
    int friends;                       // the rabbit in the wood knows him now
} tune;
enum { AWAY, HIDES, COMES, SITS, LEAVES };
static struct { int state; float t0; } rabbit;
static struct Robin { int state; float t0, x, z, h; } robins[3];

// The seats, from him: on his right whoever goes home when he is done, on his
// left whoever follows him, so that he doesn't walk off through his audience.
// The bell of the trumpet and its notes reach 21 cells to either side, over the
// heads of the little ones. Where the glass is narrower than the row they move up.
static const struct Seat { float x, z; } DUCK_SEATS[4] = {{-37, 34}, {-18, 22}, {-26.5f, 22}, {-35, 22}}, ROBIN_SEATS[3] = {{-7, 23.6f}, {.5f, 24}, {8, 23.6f}}, RABBIT_SEAT = {27, 7};
static const float ROBIN_H[3] = {6, 8, 6};      // in a row on top of the bush
static float duck_seat[4], rabbit_seat;         // x of the lap, this time
// So far from the middle one can see of something that wide. In cells, on the ground.
static float in_view(float z, float own_half) {
    const float zoom = glass.focal / (z + LANE_Z);
    return half_width((int)(glass.horizon_home + (CAMERA_H - 3) * zoom)) / zoom - own_half;
}
static void take_seats(void) {
    const float row = clampf((in_view(DUCK_SEATS[3].z, 4) - 12) / (-DUCK_SEATS[3].x - 12), 0, 1);
    duck_seat[0] = tune.x + fmaxf(DUCK_SEATS[0].x, -in_view(DUCK_SEATS[0].z, 7));
    for (int i = 1; i < 4; i++) duck_seat[i] = tune.x - 12 + (DUCK_SEATS[i].x + 12) * row;
    rabbit_seat = tune.x + fminf(RABBIT_SEAT.x, in_view(RABBIT_SEAT.z, 5));
}
// Everybody bobs on the beat.
static float bob(float late) {
    if (!tune.on || player.act != ACT_TUNE || player.seg == SEG_OUT) return 0;
    const float beats = (pic.ms - tune.t0 - PHRASES_AT) / BEAT - late, u = beats - floor_int(beats);
    return beats > 0 && u < .5f ? sine(u) : 0;
}

// From one stone to the next in jumps, AIR of a second each, with a short rest.
#define HOPS 3
#define HOP_S .40f
#define AIR .33f
#define HOPPED (HOPS * HOP_S)
static int hopping(const struct Seat* way, float s, int back, struct Seat* at, float* h) {
    int i = (int)(s / HOP_S);
    if (i >= HOPS) i = HOPS - 1;
    const float u = clampf((s - i * HOP_S) / AIR, 0, 1);
    const struct Seat a = way[back ? HOPS - i : i], b = way[back ? HOPS - 1 - i : i + 1];
    at->x = a.x + (b.x - a.x) * u;
    at->z = a.z + (b.z - a.z) * u;
    *h = 14 * u * (1 - u);
    return u > .12f && u < .88f;
}
static void rabbit_draw(float lap) {
    if (rabbit.state == AWAY) return;
    // Out from behind the bush to its side, and then up to him.
    const struct Seat way[HOPS + 1] = {{BUSH_X, BUSH_Z + 2.5f}, {BUSH_X - 12, BUSH_Z + 1.5f}, {(BUSH_X - 12 + rabbit_seat) * .5f, 16}, {rabbit_seat, RABBIT_SEAT.z}};
    const float s = fmaxf(since(rabbit.t0), 0);
    struct Seat at = way[0];
    float h = 0;
    int up = 0;
    if (rabbit.state == COMES || rabbit.state == LEAVES) up = hopping(way, s, rabbit.state == LEAVES, &at, &h);
    else if (rabbit.state == SITS) {
        at = way[HOPS];
        h = bob(0);
    }
    const int left = rabbit.state != LEAVES;
    prop_put((left ? PROP_BUNNY0L : PROP_BUNNY0) + (up ? PROP_BUNNY1 - PROP_BUNNY0 : 0), lap + at.x, at.z, h, 1);
}

#define FLIGHT .85f                    // seconds from the edge to a seat
static float robin_x(int i) { return BUSH_X + ROBIN_SEATS[i].x; }
static float robin_away(int i, float s) { return s * (30 + i * 7 + 6 * s); }
static void robin_draw(int i, float lap) {
    const struct Robin* r = &robins[i];
    if (r->state == AWAY) return;
    float s = since(r->t0), x = r->x, z = r->z, h = r->h;
    const int wings = PROP_RFLY0 + (((int)(pic.ms * .013f + i)) & 1);
    if (r->state == COMES) {
        if (s < 0) return;
        const float u = clampf(s / FLIGHT, 0, 1);
        const float to = robin_x(i);
        prop_put(u < 1 ? wings : PROP_ROBIN, lap + x + (to - x) * u, z, ROBIN_H[i] + (h - ROBIN_H[i]) * (1 - u) * (1 - u * u), 1);
    } else if (r->state == SITS || s < 0) prop_put(PROP_ROBIN, lap + x, z, h + bob(0), 1);
    else {                           // off to the right until nobody sees them, but never behind the clock
        const float up = fminf(s, 2.8f);
        prop_put(wings, lap + x + robin_away(i, s), z + up * 46, h + up * (8 - 1.4f * up), 1);
    }
}

// ---- The duck and her three: on the pond, at the concert, behind him

#define SHORE_X (ZONE_POND * ZONE_W)   // there they leave his path, so early that all of them go in before the bridge is between us and them
#define WATER_X (SHORE_X + 61)         // and there she is in the water: nothing stands before it
#define WATER_Z 30
#define POND_ROUND 17.0f               // seconds
#define JOINING 4.0f                   // from the shore to their place in the round
enum { SWIMS, WALKS_IN, LISTENS, FOLLOWS, TO_THE_WATER, JOINS };
static struct Duck {
    int state, left;
    float x, z, v, way, t0;            // way: how far it has walked, for its feet
} ducks[4];
static float pond_turn;                // how far round the pond they are, more than the clock says
static struct { float t0, x, z; } drops[4];
static const float BEHIND[4] = {19, 29, 36, 43};       // his middle, on the way to the pond

static float pond_at(int i, float t, float* x, float* z) {
    const float a = t / POND_ROUND + pond_turn - (i ? .075f + .052f * i : 0);
    *x = BRIDGE_X + 6 + 40 * sine(a + .25f);
    *z = 52 + 10 * sine(a);            // out in the pond
    return a;
}
static int ducks_out(void) {           // of the water: how many
    int n = 0;
    for (int i = 0; i < 4; i++) n += ducks[i].state != SWIMS && ducks[i].state != JOINS;
    return n;
}
static void ducks_home(void) {
    for (int i = 0; i < 4; i++) ducks[i].state = SWIMS;
}
// They come up the path after him, and all of them sit when the third phrase
// begins. A glass that shows more of the orchard sees them longer.
#define WALKS_IN_S 2.6f                // she
#define RUNS_IN 15.0f                  // cells a second, they past her into the front row
static float walks_in;                 // cells a second, she
static void ducks_invite(float t) {
    const float from = edge_x(DUCK_SEATS[0].z, -1, 8), first = from - 10;
    walks_in = fmaxf((duck_seat[0] - from) / WALKS_IN_S, 9);
    const float takes = (duck_seat[0] - from) / walks_in, runs = (duck_seat[1] - first - (duck_seat[0] - from)) / RUNS_IN + .4f;
    for (int i = 0; i < 4; i++) {
        struct Duck* d = &ducks[i];
        memset(d, 0, sizeof(*d));
        d->state = WALKS_IN;
        d->x = i ? first - 7 * (i - 1) : from;
        d->z = DUCK_SEATS[0].z;
        d->t0 = t + fmaxf(PHRASES_AT + 12 * BEAT - (takes + runs) * 1000, 0);
    }
}
static void duck_tick(int i, float t, float dt) {
    struct Duck* d = &ducks[i];
    const struct Seat* seat = &DUCK_SEATS[i];
    float v = 0;
    switch (d->state) {
    case WALKS_IN: {
        if (t < d->t0) return;
        const float to = duck_seat[i];
        v = i && ducks[0].state != WALKS_IN ? RUNS_IN : walks_in;
        if (d->x >= to) {
            v = 0;
            d->state = LISTENS;
        }
        d->z = seat->z + (DUCK_SEATS[0].z - seat->z) * clampf((to - d->x - 3) / 14, 0, 1);
        break;
    }
    case LISTENS:
        d->left = his_x < d->x;
        if (!tune.on && player.act != ACT_TUNE && his_x - BEHIND[i] > d->x) d->state = FOLLOWS;
        break;
    case FOLLOWS: {
        const float gap = his_x - BEHIND[i] - d->x;
        d->left = 0;
        if (his_x > SHORE_X + 10) v = 14.5f;                   // they know the way
        else if (gap > .15f) v = clampf(follow.cam_speed + 3 * (gap - .4f), 0, 22);
        d->z += clampf(1 + .3f * i - d->z, -.55f * d->v * dt, .55f * d->v * dt);
        if (d->x >= SHORE_X) {
            if (!i) pond_turn = .68f - (t * .001f + 4 + JOINING) / POND_ROUND;       // so that she comes to the round where it passes
            d->state = TO_THE_WATER;
        }
        break;
    }
    case TO_THE_WATER:                 // she leads, they can't wait, and each has its own way in
        v = i ? 17.5f : 14.5f;
        // In winter there is only one: at the near end of the water that is still open.
        if (d->z < WATER_Z - 2 + i || !pond_frozen(d->x, d->z)) d->z += d->v * dt * ((float)WATER_Z / (WATER_X - SHORE_X) + .09f * i);
        if ((pond(d->x, d->z) < .94f && !pond_frozen(d->x, d->z)) || d->x > WATER_X + 14) {
            d->state = JOINS;
            d->t0 = drops[i].t0 = t;
            drops[i].x = d->x;
            drops[i].z = d->z;
        }
        break;
    case JOINS:
        v = 0;
        if (t - d->t0 >= JOINING * 1000) d->state = SWIMS;
        break;
    }
    d->v += clampf(v - d->v, -70 * dt, 70 * dt);
    if (d->state == LISTENS || d->state == JOINS || d->state == SWIMS) d->v = 0;
    d->x += d->v * dt;
    d->way += fabsf(d->v) * dt;
}
static void ducks_draw(float lap) {
    const float t = pic.ms * .001f, late = (pic.ms - now) * .001f;
    for (int i = 0; i < 4; i++) {
        const struct Duck* d = &ducks[i];
        const int sits = i ? PROP_KIDR : PROP_DUCKR, sits_left = i ? PROP_KIDL : PROP_DUCKL;
        float x, z;
        if (d->state == SWIMS || d->state == JOINS) {
            const float a = pond_at(i, t, &x, &z);
            float h = -2.6f + .35f * sine(t / 1.9f + i * .3f);
            int left = sine(a + .5f) * -1 > 0;
            if (d->state == JOINS) {       // in it goes, and swims to its place
                const float s = since(d->t0), u = ease(s / JOINING), in = clampf(s / .24f, 0, 1), drift = (i ? 7 : 12) * s * (1 - s / (2 * JOINING));      // she makes room for them
                x = (d->x + drift) * (1 - u) + x * u;
                z = (d->z + .6f * drift) * (1 - u) + z * u;
                h = h * in * in + 7 * in * (1 - in);
                left = 0;
            }
            prop_put(left ? sits_left : sits, lap + x, z, h, 1);
            continue;
        }
        if (d->state == WALKS_IN && pic.ms < d->t0) continue;
        x = lap + d->x + d->v * late;
        const float shore = d->state == TO_THE_WATER && pond_frozen(d->x, d->z) ? clampf((.99f - pond(d->x, d->z)) * 14, 0, 1) : 0;
        if (shore > 0) prop_put(sits, x, d->z, -1.1f * shore, 1);         // on the ice they need no feet
        else if (fabsf(d->v) > 1.5f) {
            const int step = (int)(d->way / (i ? 1.7f : 2.6f) + i * .37f) & 1;
            prop_put((i ? (d->left ? PROP_KIDWL0 : PROP_KIDWR0) : (d->left ? PROP_DUCKWL0 : PROP_DUCKWR0)) + step, x, d->z, 0, 1);
        } else prop_put(d->left ? sits_left : sits, x, d->z, d->state == LISTENS ? bob(i == 3 ? .5f : 0) : 0, 1);
    }
    for (int i = 0; i < 4; i++) {
        const float s = since(drops[i].t0);
        if (s < 0 || s > .7f) continue;
        for (int k = 0; k < 5; k++) {
            const float h = -2 + (28 + 5 * (k & 1)) * s - 50 * s * s;
            if (h > -2) prop_put_scaled(PROP_DROP, lap + drops[i].x + (k - 2) * (2.5f + 9 * s) + 2, drops[i].z - 1.5f, h, 1.1f, k & 1 ? 2 : 1.4f);
        }
    }
}

// ---- He lets the camera fall back while they are behind him, or only the
// mother fits on a round glass. Before the bug it goes ahead: there is a sign
// to be read.

static int sees_the_monument(void);
static int on_the_bench(void) { return player.act == ACT_REST || player.act == ACT_SIT; }
static float lead_u, lead_cells;       // 1: he is ahead of it as far as he gets, -1 behind it
static int reads_the_sign(void);
// By itself the camera drifts to either side of him as he walks: he shall not give his light to the same place all day.
// No further than on his fastest ride, and only while nothing else moves it.
#define DRIFTS 12
static float had, drifted, drifts, drift_now;        // in turns, a minute and a half each; how much of it there is
static float drift(int may) {
    if (change.on) return drifted;          // the camera is the change's: nothing pulls at it as well
    drifts += TICK / 97000;
    drifts -= floor_int(drifts);
    may = may && at_home() && (player.act == ACT_WALK || player.act == ACT_PAUSE) && vg_wanders && !night.stage && !vg_calling() && player.next < 0;
    drift_now = toward(drift_now, may, TICK / (vg_calling() ? 1200 : 4000));
    drifted = clampf(half_view - 14, 0, DRIFTS) * (half_view < 20 ? 0 : ease(drift_now)) * sine(drifts);
    return drifted;
}
float scenes_lead(float* speed) {
    const int ducks_come = player.act == ACT_WALK && !vg_calling() && ducks_out() && ducks[0].state != WALKS_IN;
    const int beside = fabsf(lap_delta(his_x - REST_X)) < 200;    // there is no other reason to go ahead so near it
    const float want = !at_home() ? 0 : ducks_come ? 1 : reads_the_sign() || sees_the_monument() ? -1 : !ice_ahead() ? 0 : half_view < 24 ? -.4f : -1;
    const float before = had, most = clampf(lead_u < 0 ? half_view - (beside ? 10 : 18) : fminf(48 - half_view, half_view - 16), 0, lead_u < 0 ? (beside ? 20 : 12) : 15);
    lead_u = toward(lead_u, want, TICK / (vg_calling() || change.on ? 1200 : 2000));
    lead_cells = most * (lead_u < 0 ? -ease(-lead_u) : ease(lead_u));
    had = lead_cells + drift(!want && !lead_u);
    *speed = (had - before) / (TICK * .001f);
    return had;
}

// ---- Beside the monument

// The camera goes ahead until all of its name is in the picture, and he catches
// up with it before that.
static int sees_the_monument(void) {
    const float to = lap_delta(his_x - REST_X);
    return !vg_calling() && (on_the_bench() || (player.act == ACT_WALK && to > -44 && to < 20));
}
// How far up on the bench he is, in cells. He gets there and down again in the
// middle of a jump, and if he is called back to the meters he is down before he runs.
// When he only sits there (ACT_SIT) his drawings are as high as the seat.
#define SEAT_H 6                       // tools/voxel/props.py
static float seat;
float scenes_seat(void) { return header_clear() ? SEAT_H * ease(seat) : 0; }
static void seat_tick(void) {
    const Key* k = &KEYS[player.key];
    const int up = player.act == ACT_REST && !change.on && (k->anim != ANIM_JUMPING ? 1 : player.seg == SEG_OUT ? k->frame < 4 : k->frame >= 4);
    seat = toward(seat, up, TICK / 240);
}

// ---- The bug at 127.0.0.1

#define PATH_X (STOPS_X + 18)
#define BED_X (DOOR_X - 44)            // his vegetables
#define BED_Z 34
#define THROWN_S .16f                  // after his landing: the ground has come to it
#define FALLS_S 1.95f                  // so long it flies
#define THROWN_X 13                    // cells a second, to the right; past his house
#define SPARK_S .25f
#define SEED_Z 9                       // his lawn, on this side of the fence
#define LANDS_X (GREETS_X - 26)          // on the left of where he waves
#define LANDS_S 2.1f                   // after he has stopped there
enum { NOWHERE, IN_THE_BED, RUNS, WAITS, FLIES, THROWN, HANGS, STROLLS, FLEES };
static struct {
    int state, passes, next;           // passes: how often he has come home
    float t0, x, z;
    float h, from;                     // HANGS: how high, and where it came into the picture
    float before;                      // where he was a tick ago, from the place where he stops
    float hurry;                       // 0 to 1: somebody is needed, down with it
} pest;
static struct { float t0, x; } seed;   // it has let go of the bug

static void pest_go(int state, float t) {
    pest.state = state;
    pest.t0 = t;
}
// It is there, and he will see it.
static int pest_is_due(void) { return pest.passes >= pest.next && weather_dry() && !vg_calling(); }
static int reads_the_sign(void) {
    if (pest.state == IN_THE_BED) return pest.before > -52 && pest.before < -10 && player.act == ACT_WALK && pest_is_due();
    return !vg_calling() && ((pest.state >= RUNS && pest.state <= FLIES) || (pest.state == THROWN && player.act == ACT_POUNCE));
}
static void pest_tick(float t, float dt) {
    const float before = lap_delta(his_x - STOPS_X);                // below 0: he comes
    if (before > -140 && before < -60 && !(pest.before > -140 && pest.before < -60)) {       // far enough that nobody sees it
        pest.passes++;
        if (pest.state == NOWHERE && by_day() && !tune.friends && pest_is_due()) pest_go(IN_THE_BED, t);
    }
    pest.before = before;
    pest.hurry = toward(pest.hurry, vg_calling() && (pest.state == FLIES || pest.state == HANGS), TICK / 300);
    float to_x = PATH_X, to_z = 0, speed = 0;
    switch (pest.state) {
    case IN_THE_BED:
        pest.x = BED_X;
        pest.z = BED_Z;
        if (fabsf(before) > 200) pest.state = NOWHERE;
        else if (before > -25 && before < -10 && player.act == ACT_WALK && t - pest.t0 > 1500 && pest_is_due()) pest_go(RUNS, t);      // it stays in when it has begun to snow
        break;
    case RUNS:
        speed = t - pest.t0 < 160 ? 0 : 30;                    // first it climbs out
        break;
    case WAITS:
        // Something else came up, or he has gone past: he begins nothing while the meters come.
        if (player.act != ACT_POUNCE && (player.act != ACT_WALK || before > 6)) pest_go(FLEES, t);
        break;
    case FLIES:                        // somebody is needed: everything hurries, it even more, and there is no star
        if (vg_calling()) pest.t0 -= .3f * TICK;
        if (t - pest.t0 > 1000 * (THROWN_S + FALLS_S + (vg_calling() ? 0 : SPARK_S))) pest_go(THROWN, t);
        break;
    case THROWN:                       // round the world: it comes back from the other side while he waves
        if (vg_calling() || before > 110 || (player.act != ACT_WALK && player.act != ACT_POUNCE && player.act != ACT_GREET)) pest.state = NOWHERE;
        else if (player.act == ACT_GREET) {
            pest.from = edge_x(SEED_Z, -1, 9);
            pest.x = pest.from;
            pest.z = SEED_Z;
            pest.h = clampf(glass_ceiling(SEED_Z, 0) - 17, 2, 12);
            pest_go(HANGS, t);
        }
        break;
    case HANGS: {
        const float u = clampf((t - pest.t0) / (LANDS_S * 1000), 0, 1), high = clampf(glass_ceiling(SEED_Z, 0) - 17, 2, 12);
        pest.x = pest.from + (LANDS_X - pest.from) * u;
        pest.h = high * (1 - u) * (1 - ease(pest.hurry));
        if (u < 1 && pest.hurry < 1) break;
        if (out_of_sight(pest.x, pest.z, 9)) pest.state = NOWHERE;
        else {
            seed.t0 = t;
            seed.x = pest.x;
            pest_go(STROLLS, t);
        }
        break;
    }
    case STROLLS:
    case FLEES:
        speed = pest.state == FLEES ? 34 : t - pest.t0 < 250 ? 0 : 16;     // it has to get its bearings
        to_x = BED_X;
        to_z = pest.x > DOOR_X ? pest.z : BED_Z;               // behind his back, and past the letter box
        break;
    }
    if (speed > 0) {
        const float dx = to_x - pest.x, dz = to_z - pest.z, d = sqrtf(dx * dx + dz * dz), way = speed * dt;
        if (d <= way) {
            pest.x = to_x;
            pest.z = to_z;
            pest_go(pest.state == RUNS ? WAITS : IN_THE_BED, t);
        } else {
            pest.x += dx / d * way;
            pest.z += dz / d * way;
        }
    }
}
// The blocks from his feet to it kick up, one after the other, the one under
// it the most.
#define KICKS 4
int scenes_kicks(float x[KICKS], float up[KICKS]) {
    static const float high[KICKS] = {1, 1, 2.5f, 6};
    if (pest.state != FLIES || !at_home()) return 0;
    const float t = since(pest.t0);
    if (t < 0 || t > .40f) return 0;
    for (int i = 0; i < KICKS; i++) {
        const float u = clampf((t - .04f * i) / .25f, 0, 1);
        x[i] = PATH_X - 11 + 4 * i;
        up[i] = high[i] * sine(u * .5f);
    }
    return KICKS;
}
// It hangs on the bug's back, comes down behind it when that has gone, and
// sinks into his lawn.
static void seed_draw(float lap) {
    const float s = since(seed.t0);
    if (pest.state == HANGS) {
        const float calm = clampf(pest.h / 3, 0, 1), sway = 1.3f * sine(pic.ms / 2600) * calm;
        prop_put(PROP_SEED, lap + pest.x + sway, SEED_Z, pest.h + 7, 1);
        prop_put(PROP_BUGL0, lap + pest.x + .6f * sway, SEED_Z + .2f, pest.h, 1);
    } else if (s >= 0 && s < 1.1f) prop_put(PROP_SEED, lap + seed.x, SEED_Z, 7 * (1 - ease((s - .7f) / .4f)), 1);
    else if (s >= 0 && s < 2.1f) prop_put_grown(PROP_SEED, lap + seed.x, SEED_Z, 1 - ease((s - 1.3f) / .8f));
}
// So high it flies, for a glass with room for it. Where there is less, it goes
// as high as it can without getting behind the header, and lower still, under
// his words, when somebody is needed.
static float thrown_h(float f) {
    float most = 30;
    for (float s = .3f; s < 1.8f; s += .1f) most = fminf(most, (glass_ceiling(95 * s, 1) - 12) / (s * (2 - s)));
    const float h = 2.9f + most * f * (2 - f);
    return h + (fminf(h, glass_ceiling(95 * f, 1) - 9) - h) * ease(pest.hurry);
}
// Where the sky begins over that spot of the lap, behind everything that stands
// before it: up to so high it is hidden.
static float skyline(float x, float z) {
    const float zoom = glass.focal / (z + LANE_Z), column = screen_x(x - stage_top()->base, zoom);
    float y = screen_y(0, zoom);
    for (int i = 0; i < prop_count; i++) {
        const Prop* p = &props[i];
        if (p->id >= GUEST || p->z >= z + LANE_Z || p->z < LANE_Z + 20 || p->h != 0) continue;
        const Art art = art_of(p->id);
        if (art.h < 9) continue;
        const float near_by = glass.focal / p->z, at = (column - screen_x(p->x, near_by)) / (near_by * p->scale) + art.w * .5f;
        for (Reading q = reading(&art); next_top(&q);) {
            const Run* r = &q.run;
            if (at < r->from || at >= r->to) continue;
            y = fminf(y, screen_y((art.h - r->row) * p->scale, near_by));
            break;
        }
    }
    return pic.cam_h - (y - pic.horizon) / zoom;
}
static void pest_draw(float lap) {
    const float s = since(pest.t0), late = (pic.ms - now) * .001f;
    const int legs = ((int)(pic.ms / 60)) & 1;
    switch (pest.state) {
    case IN_THE_BED: {                 // only its back, and now and then its eye
        const float peeps = clampf(3 * sine(pic.ms / 2300) - 1.6f, 0, 1);
        prop_put_grown(PROP_BUG0, lap + pest.x, pest.z, .42f + .30f * peeps);
        break;
    }
    case RUNS:
        if (s < .16f) prop_put_grown(PROP_BUG0 + legs, lap + pest.x, pest.z, .42f + .58f * s / .16f);
        else prop_put(PROP_BUG0 + legs, lap + pest.x + 12 * late, pest.z, 0, 1);
        break;
    case WAITS: prop_put(PROP_BUGL0, lap + pest.x, pest.z, 0, 1); break;
    case FLIES: {
        const float f = s - THROWN_S;
        if (f < 0) prop_put(PROP_BUGL0, lap + PATH_X, 0, 6 * sine(clampf((s - .12f) / .25f, 0, 1) * .5f), 1);
        else if (f < FALLS_S) prop_put(((int)(f / .09f)) & 1 ? PROP_BUG0 : PROP_BUGUP, lap + PATH_X + THROWN_X * f, 95 * f, thrown_h(f), 1);
        else if (f < FALLS_S + SPARK_S) {      // a star rises half over the woods where it went down, and is gone
            const float size = .25f + .85f * sine((f - FALLS_S) / SPARK_S * .5f), x = lap + PATH_X + THROWN_X * FALLS_S, z = 95 * FALLS_S;
            prop_put_scaled(PROP_STAR, x, z, fminf(skyline(x, z) + 1 - 4.5f * size, glass_ceiling(z, 1) - 9 * size), 1 / distance_light(LANE_Z + z), size);
        }
        break;
    }
    case STROLLS:
    case FLEES: prop_put(PROP_BUGL0 + legs, lap + pest.x, pest.z, 0, 1); break;
    }
}

// ---- What the rest of the world asks

// He begins something else, or its way out.
void scenes_act(float t) {
    if (tune.on && player.act == ACT_TUNE && player.seg == SEG_OUT) tune.over = t + 700;       // the trumpet is down
    if (t > player.act_ms) return;     // still the same act
    if (tune.on) {                     // it is over, however it ended
        tune.on = 0;
        if (tune.over > t + 700) tune.over = t - 500;          // somebody is needed: they go at once
        for (int i = 0, seen = 0; i < 4; i++) {
            seen |= ducks[i].state == LISTENS || (ducks[i].state == WALKS_IN && !out_of_sight(ducks[i].x, ducks[i].z, 8));
            if (i == 3 && !seen) ducks_home();                 // they hadn't come yet
        }
    }
    if (player.act == ACT_TUNE && at_home() && fabsf(lap_delta(his_x - TUNE_X)) < 8) {
        memset(robins, 0, sizeof(robins));
        tune.count++;
        tune.on = 1;
        tune.full = tune.count >= tune.next && by_day() && !ducks_out();
        tune.friends = tune.full;
        tune.t0 = t;
        tune.x = his_x;
        tune.over = NEVER;
        take_seats();
        if (!tune.full) return;
        tune.next = tune.count + (vg_seed ? 2 : 4);       // by chance he doesn't play on every lap
        ducks_invite(t);
        for (int i = 0; i < 3; i++) {
            const struct Robin r = {COMES, t + PHRASES_AT + (8 + i) * BEAT - FLIGHT * 1000, edge_x(ROBIN_SEATS[i].z, 1, 5), ROBIN_SEATS[i].z, 14};
            robins[i] = r;
        }
    }
}
void scenes_landed(float t) {          // he has come down from a jump
    if (player.act == ACT_POUNCE && pest.state == WAITS && !vg_calling()) {
        pest.next = pest.passes + 5;
        pest_go(FLIES, t);
    }
}
int scenes_bug_waits(void) { return pest.state == WAITS || pest.state == RUNS; }
float scenes_hold(void) { return scenes_full() ? FULL_HOLD * vg_pace : ACTS[player.act].hold; }
int scenes_busy(void) { return at_home() && (ducks_out() || (pest.state >= RUNS && pest.state != STROLLS)); }
int scenes_full(void) { return player.act == ACT_TUNE && tune.on && tune.full; }
int scenes_rests(void) { return (vg_seed || pest.passes % 3 == 0) && header_clear(); }        // without chance every third time he comes by the bench, the first one too; on a low glass the clock is where he would jump
int scenes_friends(void) { return tune.friends; }
int scenes_word(void) {
    if (night.stage == NIGHT_INSIDE) return SAYS_ROOSTING;
    if (player.act == ACT_POUNCE && at_home() && pest.state == WAITS) return SAYS_POUNCING;
    if (player.act == ACT_POUNCE && (pest.state == FLIES || pest.state == THROWN)) return SAYS_CATAPULTING;
    if (player.act == ACT_TUNE && tune.on && tune.full) return SAYS_HARMONIZING;
    return player.act == ACT_WALK && at_home() && ducks_out() ? SAYS_WADDLING : ANY_WORD;
}
// Nothing grows where they sit and walk, or before it.
int scenes_clear(float x, float z) {
    if (z < 0) return (x > TUNE_X - 60 && x < WATER_X + 40) || fabsf(lap_delta(x - PATH_X)) < 30 || fabsf(x - LANDS_X) < 24;
    if (z < 14 && fabsf(x - (ZONE_WOOD * ZONE_W + 34)) < 12) return 1;         // nothing in front of the rabbit there
    if (x > TUNE_X - 62 && x < TUNE_X - 6 && z < 42) return 1;
    if (x > SHORE_X - 10 && x < WATER_X + 26 && z < fmaxf(18, .8f * (x - SHORE_X) + 10)) return 1;
    return (z < 18 && fabsf(x - TUNE_X) < 44) || (z > 18 && z < 34 && fabsf(x - BUSH_X) < 22);
}

void scenes_tick(float t) {
    now = t;
    his_x = lap_x(player_x(t));
    his_x -= HOME_LAP * floor_int(his_x / HOME_LAP);
    seat_tick();
    if (!at_home()) {
        if (stage_count == 1) scenes_home();   // nobody saw them go
        return;
    }
    const float dt = TICK * .001f;
    if (!change.on || half_view <= 0) half_view = (float)half_width((int)(glass.horizon_home + (CAMERA_H - 3) * layout.pixels[0])) / layout.pixels[0];

    const float to_tune = his_x - TUNE_X;
    if (rabbit.state == AWAY && to_tune > -230 && to_tune < -120 && by_day()) rabbit.state = HIDES;
    else if (rabbit.state == HIDES && fabsf(to_tune) > 240) rabbit.state = AWAY;
    if (rabbit.state == HIDES && tune.on && t > tune.t0 + 300 && tune.over >= NEVER / 2) {
        rabbit.state = COMES;
        rabbit.t0 = t;
    } else if (rabbit.state == COMES && t > rabbit.t0 + HOPPED * 1000) rabbit.state = SITS;
    else if (rabbit.state == SITS && t > tune.over + 500) {
        rabbit.state = LEAVES;
        rabbit.t0 = t;
    } else if (rabbit.state == LEAVES && t > rabbit.t0 + HOPPED * 1000) rabbit.state = HIDES;

    for (int i = 0; i < 3; i++) {
        struct Robin* r = &robins[i];
        if (r->state == COMES && t < r->t0 && tune.over < NEVER / 2) r->state = AWAY;
        else if (r->state == COMES && t > r->t0 + FLIGHT * 1000) {
            r->state = SITS;
            r->x = robin_x(i);
            r->h = ROBIN_H[i];
        } else if (r->state == SITS && t > tune.over + 500 + 130 * i) {
            r->state = LEAVES;
            r->t0 = t;
        } else if (r->state == LEAVES && t > r->t0 + 2800 && out_of_sight(r->x + robin_away(i, (t - r->t0) * .001f), r->z + 129, 5)) r->state = AWAY;
    }
    for (int i = 0; i < 4; i++) if (ducks[i].state != SWIMS) duck_tick(i, t, dt);
    pest_tick(t, dt);
    robin_tick(t, his_x);
}
// lap: x of the picture's own lap, more than here.
void scenes_props(float cx) {
    const float t = on_this_lap(TUNE_X, cx) - TUNE_X, p = on_this_lap(PATH_X, cx) - PATH_X;
    if (fabsf(cx - t - TUNE_X) < 120 * glass.wide) {
        prop_put(PROP_BUSH, t + BUSH_X, BUSH_Z, 0, 1);
        rabbit_draw(t);
    }
    for (int i = 0; i < 3; i++) robin_draw(i, t);
    const float stone = on_this_lap(MONUMENT_X, cx);
    if (fabsf(stone - cx) < 90 * glass.wide) robin_put(stone, his_x);
    ducks_draw(t);
    pest_draw(p);
    seed_draw(p);
}

void scenes_home(void) {
    ducks_home();
    tune.on = 0;
    tune.over = -NEVER;
    rabbit.state = AWAY;
    for (int i = 0; i < 3; i++) robins[i].state = AWAY;
    for (int i = 0; i < 4; i++) drops[i].t0 = -NEVER;
    pest.state = NOWHERE;
    pest.hurry = 0;
    seed.t0 = -NEVER;
    lead_u = lead_cells = had = drifted = drifts = drift_now = seat = 0;
    robin_home();
}
void scenes_reset(void) {
    scenes_home();
    robin_reset();
    pond_turn = 0;
    tune.count = tune.friends = tune.full = 0;
    tune.next = 1;
    pest.before = 0;
    pest.passes = vg_laps;
    pest.next = 2;
}
void scenes_younger(float by) {
    clock_back(&now, by);
    clock_back(&tune.t0, by);
    clock_back(&tune.over, by);
    clock_back(&rabbit.t0, by);
    clock_back(&pest.t0, by);
    clock_back(&seed.t0, by);
    for (int i = 0; i < 3; i++) clock_back(&robins[i].t0, by);
    for (int i = 0; i < 4; i++) {
        clock_back(&ducks[i].t0, by);
        clock_back(&drops[i].t0, by);
    }
    pond_turn += by * .001f / POND_ROUND;
    pond_turn -= floor_int(pond_turn);
}
