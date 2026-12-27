// When he does what at home, and for how long. Every lap is another one: chance picks which of
// his SPOTS he stops at, how long he stays there, and where he only stands and looks, and it is never the same
// lap twice running. Late at night, while nobody works, he stays in one place for
// minutes: by the fire, up on the bench or in his room. Whatever he does here ends as soon as
// he is needed or work begins.
// Without chance (vg_seed 0) every lap is the same one, with all of the stops in it.
#include "world_rhythm.h"

#include <string.h>

// ---- What a lap has in it

enum { AT_DAY = 1, AT_NIGHT = 2 };
enum { SPOT_BUG, SPOT_GREET, SPOT_CHASE, SPOT_PUDDLE, SPOT_TUNE, SPOT_FIRE, SPOT_CRAB, SPOT_SNAIL, SPOT_BENCH, N_SPOTS };
static int puddle_wet(void) { return !weather.ice; }
// In every part of his home there is one thing he likes to do. when: only then, 0: always.
static const struct { short x; uint8_t act, hours; int (*when)(void); } SPOTS[N_SPOTS] = {
    [SPOT_BUG] = {STOPS_X, ACT_POUNCE, AT_DAY | AT_NIGHT, scenes_bug_waits}, [SPOT_GREET] = {GREETS_X, ACT_GREET, AT_DAY},
    [SPOT_CHASE] = {ZONE_MEADOW * ZONE_W + 120, ACT_CHASE, AT_DAY}, [SPOT_PUDDLE] = {PUDDLE_X - 17, ACT_PUDDLE, AT_DAY | AT_NIGHT, puddle_wet},
    [SPOT_TUNE] = {TUNE_X, ACT_TUNE, AT_DAY}, [SPOT_FIRE] = {FIRE_X - 27, ACT_CAMP, AT_DAY | AT_NIGHT},
    [SPOT_CRAB] = {ZONE_FIELDS * ZONE_W + 100, ACT_CRAB, AT_DAY}, [SPOT_SNAIL] = {SNAIL_X - 22, ACT_PEER, AT_DAY | AT_NIGHT},
    [SPOT_BENCH] = {REST_X, ACT_REST, AT_DAY | AT_NIGHT, scenes_rests}};
#define BY_CHANCE (1 << SPOT_CHASE | 1 << SPOT_PUDDLE | 1 << SPOT_TUNE | 1 << SPOT_FIRE | 1 << SPOT_CRAB | 1 << SPOT_SNAIL | 1 << SPOT_BENCH)

#define NEXT_LAP 1060                  // behind the bridge: here he makes up his mind about the next. His house is out of the picture
#define MOST_STOPS 4
#define HOME_IN 4                      // while nobody works he goes home once in so many laps,
#define GREETS_IN 12                   // and waves to nobody once in so many
#define GONE_MS 600000.0f              // so long nobody has worked: then he is glad to see us
#define LATE_FROM 22.5f
#define LATE_TO 6.0f
enum { BY_THE_FIRE, ON_THE_BENCH, IN_HIS_ROOM, N_STAYS };

static struct {
    int n;                             // so many he has made up his mind about
    int does;                          // the SPOTS of this one, a bit each
    uint8_t left_out[N_SPOTS];         // so many laps he hasn't been there
    float stops[MOST_STOPS];           // where on his lap he stands and looks. NEVER: he has
    int home, stays;                   // he goes in; and where he stays if it is late
    int greets;                        // somebody has come
    float x;                           // where he was a tick ago
    float quiet_ms;                    // since then nobody works, NEVER: somebody does
    float until;                       // he stays where he is until then, 0: he doesn't
} lap;

static float lot(int what) { return rand01(lap.n, what, vg_seed + 230); }
int rhythm_late(void) {
    const float hour = hour_of_day();
    return vg_seed && !day.busy && (hour >= LATE_FROM || hour < LATE_TO);
}
int rhythm_goes_home(void) { return vg_seed && !day.busy && !night_soon(world_now()) && (rhythm_late() ? lap.stays == IN_HIS_ROOM : lap.home); }

// Not on the bridge or in the water, not where he does something else or where he sets out, and not two close together.
static int may_stop_at(float x, int so_far) {
    if (fabsf(lap_delta(x - BRIDGE_X)) < 90 || fabsf(lap_delta(x - ICE_X)) < ICE_HALF + 60 || fabsf(lap_delta(x - NEXT_LAP)) < 20) return 0;
    for (int i = 0; i < N_SPOTS; i++) if (fabsf(lap_delta(x - SPOTS[i].x)) < (lap.does >> i & 1 || i == SPOT_BUG ? 60 : 14)) return 0;
    for (int i = 0; i < N_ADDRESSES; i++) if (fabsf(lap_delta(x - ADDRESSES[i].x)) < 14) return 0;
    for (int i = 0; i < so_far; i++) if (fabsf(lap_delta(x - lap.stops[i])) < 170) return 0;
    return 1;
}
static void make_up_his_mind(void) {
    const int before = lap.does, stayed = lap.stays;
    float wants[N_SPOTS];
    for (int i = 0; i < N_SPOTS; i++) wants[i] = lot(i) + .22f * lap.left_out[i];           // the longer ago, the sooner again
    const int many = 3 + (int)(lot(20) * 2.99f);
    int best = -1, first_out = -1;
    lap.does = 0;
    for (int n = 0; n <= many; n++) {
        best = -1;
        for (int i = 0; i < N_SPOTS; i++) if (BY_CHANCE >> i & 1 && !(lap.does >> i & 1) && (best < 0 || wants[i] > wants[best])) best = i;
        if (n < many) lap.does |= 1 << best; else first_out = best;
    }
    if (lap.does == (before & BY_CHANCE)) lap.does |= 1 << first_out;
    for (int i = 0; i < N_SPOTS; i++) lap.left_out[i] = lap.does >> i & 1 ? 0 : lap.left_out[i] + 1;
    if (lot(21) * GREETS_IN < 1) lap.does |= 1 << SPOT_GREET;
    lap.home = lot(22) * HOME_IN < 1;
    lap.stays = (stayed + 1 + (int)(lot(23) * 1.99f)) % N_STAYS;             // never where he was the night's last lap
    if (lap.stays == ON_THE_BENCH && !header_clear()) lap.stays = stayed == BY_THE_FIRE ? IN_HIS_ROOM : BY_THE_FIRE;
    const int stops = 2 + (int)(lot(24) * 2.99f);
    int found = 0;
    for (int i = 0; i < 40 && found < stops; i++) {
        const float x = lot(30 + i) * HOME_LAP;
        if (may_stop_at(x, found)) lap.stops[found++] = x;
    }
    while (found < MOST_STOPS) lap.stops[found++] = NEVER;
}
static int does(int i) {
    if (!vg_seed) return 1;
    if (night_due(world_now())) return 0;                  // he is on his way to bed
    if (i == SPOT_GREET && lap.greets) return 1;
    if (!(SPOTS[i].hours & (rhythm_late() ? AT_NIGHT : AT_DAY))) return 0;
    if (rhythm_late() && ((i == SPOT_FIRE && lap.stays == BY_THE_FIRE) || (i == SPOT_BENCH && lap.stays == ON_THE_BENCH))) return 1;
    if (rhythm_late() && i == SPOT_BENCH) return 0;        // he doesn't get out his laptop
    return i == SPOT_BUG || lap.does >> i & 1;
}
// Flat out he has other things on his mind.
static int stop_here(float x) {
    if (!vg_seed || scenes_busy() || night_due(world_now())) return -1;
    for (int i = 0; i < (day.busy == 2 ? 1 : MOST_STOPS); i++) {
        const float d = lap.stops[i] >= NEVER ? NEVER : lap_delta(lap.stops[i] - x);
        if (d >= -3 && d < 3) return i;
    }
    return -1;
}
int spot_here(void) {
    if (stage_top()->place != PLACE_HOME) return -1;
    const float x = lap_x(player.x + key_advance(&KEYS[ACTS[ACT_WALK].out]));
    for (int i = 0; i < N_SPOTS; i++) {
        const float d = lap_delta(SPOTS[i].x - x);
        if (d < -3 || d >= 3 || (SPOTS[i].when && !SPOTS[i].when()) || !does(i)) continue;
        return i == SPOT_BENCH && rhythm_late() ? ACT_SIT : SPOTS[i].act;
    }
    const int ice = ice_here(x);
    return ice >= 0 ? ice : stop_here(x) >= 0 ? ACT_PAUSE : -1;
}

// ---- How long

static float round_ms(const Act* a) {
    float ms = 0;
    for (int i = a->loop; i < a->out; i++) ms += key_ms(&KEYS[i]);
    return ms;
}
// ms he stays in the loop of what he does, of the ones it is directed to have.
float rhythm_hold(int act, float hold) {
    const Act* a = &ACTS[act];
    const int in_his_room = stage_top()->place == PLACE_ROOM;
    if (!vg_seed || a->kind == KIND_OTHER || (a->kind != KIND_HOME && !in_his_room)) return hold;       // KIND_OTHER: he puts his abacus away once, not once more
    if (act == ACT_DOZES && rhythm_stays(world_now())) return 60000 + 90000 * rhythm_room_lot(act);      // he is fast asleep
    const float u = act == ACT_DOZES ? 1 : in_his_room ? 1.4f + .9f * rhythm_room_lot(act) : .7f + .8f * lot(40 + act);
    if (hold > 0) return hold * u;
    return u > 1.25f ? round_ms(a) * 1.02f : 0;       // it has an end of its own: once more, or not
}

// ---- He stands and looks

#define GLANCE_MS 100                  // each of the drawings
#define MOST_LOOKS 40
static struct {
    struct { uint8_t glance, times; } looks[MOST_LOOKS];
    int count, at, left;               // left: of this one
    int phrases, all;                  // so many since he stands there, and since the world began
    int glance;                        // the one that is up
    int asked;                         // so often chance was, for this one (next_die)
    int did;                           // on the bench: what he did last, of IDLES
    int stretched;                     // and whether he has: once each time he sits there
    float ms;                          // so long he means to stay, 0: only for a moment
    int stays;                         // it is part of a night's stay
    int busy;                          // how much work there was when he began
} idle;
static float die(int what) { return rand01(idle.all, what, vg_seed + 231); }
static void look(int glance, float ms) {
    if (idle.count == MOST_LOOKS) return;
    const int times = (int)(ms / GLANCE_MS + .5f);
    idle.looks[idle.count].glance = (uint8_t)glance;
    idle.looks[idle.count++].times = (uint8_t)(times < 1 ? 1 : times > 200 ? 200 : times);
}
static void blinks(int twice) {
    look(GLANCE_SHUT, 100);
    if (!twice) return;
    look(GLANCE_STANDS, 200);
    look(GLANCE_SHUT, 100);
}
// up: his head goes up as well. To the left the three of them are mirrored.
static void looks_aside(int left, float ms, int up) {
    const int side = left ? GLANCE_TURNS_LEFT - GLANCE_TURNS : 0;
    look(GLANCE_TURNS + side, 100);
    look(GLANCE_ASIDE + side, up ? 300 : ms);
    if (up) {
        look(GLANCE_UP + side, ms);
        look(GLANCE_ASIDE + side, 200);
    }
    look(GLANCE_TURNS + side, 100);
}
static int sky_left(void) {            // that way there is something in the sky
    const int side = flyers_side();
    return side ? side < 0 : die(9) < .4f;
}
static int fire_right(void) { return stage_top()->place == PLACE_HOME && fabsf(lap_delta(lap_x(player.x) - SPOTS[SPOT_FIRE].x)) < 12; }
// A moment on his way: he stops, looks at something, looks at us, and it is as if he had thought of something.
static void a_moment(void) {
    const float q = die(1);
    look(GLANCE_STANDS, 200 + 300 * die(2));
    if (q < .12f) {                    // only a look at us
        look(GLANCE_STANDS, 700 + 500 * die(3));
        blinks(die(5) < .5f);
    } else if (q < .5f) {
        looks_aside(sky_left(), 800 + 1800 * die(3), 1);
        look(GLANCE_STANDS, 400 + 500 * die(4));
        blinks(die(5) < .4f);
    } else if (q < .75f) {
        blinks(0);
        look(GLANCE_STANDS, 700 + 700 * die(3));
        looks_aside(die(4) < .5f, 500 + 500 * die(5), 0);
        look(GLANCE_STANDS, 300);
        blinks(1);
    } else {                           // where he has come from, and on
        looks_aside(1, 700 + 600 * die(3), 0);
        look(GLANCE_STANDS, 300 + 300 * die(4));
        blinks(0);
        look(GLANCE_STANDS, 300);
        looks_aside(0, 400 + 300 * die(5), 0);
    }
    look(GLANCE_STANDS, 200 + 200 * die(6));
}
// One of many, while he stays. By night his eyes are heavy.
static void a_while(void) {
    const float q = die(1), slow = rhythm_late() ? 1 : .4f;
    look(GLANCE_STANDS, 700 + 1500 * die(2));
    if (fire_right() && q < .5f) looks_aside(0, 1800 + 2600 * die(3), 0);
    else if (q < .35f) looks_aside(sky_left(), 1500 + (rhythm_late() ? 2200 : 1300) * die(3), 1);
    else if (q < .55f) looks_aside(die(4) < .5f, 900 + 1300 * die(3), 0);
    else {
        look(GLANCE_SHUT, 200 + 900 * slow * die(3));
        look(GLANCE_STANDS, 300 + 900 * die(4));
        look(GLANCE_SHUT, 200 + 2200 * slow * die(5));
    }
    look(GLANCE_STANDS, 300 + 500 * die(6));
    blinks(die(7) < .2f);
}

// ---- He sits on the bench (tools/voxel/moves/bench.py)

static float next_die(void) { return die(40 + idle.asked++); }
static float some(float least, float most) { return least + (most - least) * next_die(); }
// He breathes, and no breath is as long as the one before. in, out: the drawings of it.
static void breathes(int in, int out, float ms) {
    while (ms > 0) {
        const float a = some(900, 1500), b = some(1100, 2000), blinks = in == SEATED_SITS ? 1.6f * next_die() * b : b;
        look(in, a);
        if (blinks < b - 300) {
            look(out, blinks);
            look(SEATED_SHUT_LOW, 100);
            look(out, b - blinks);
        } else look(out, b);
        ms -= a + b;
    }
}
static void sits_and_blinks(int twice) {
    look(SEATED_SHUT, 100);
    if (twice) {
        look(SEATED_SITS, 200);
        look(SEATED_SHUT, 100);
    }
    look(SEATED_SITS, 100);
}
enum { HE_LOOKS, HE_SWINGS, HE_NODS, HE_STRETCHES, THE_ROBIN, HIS_EYES, IDLES };
static void he_looks(void) {
    const int side = sky_left() ? SEATED_TURNS_LEFT - SEATED_TURNS : 0, up = next_die() < .6f;
    look(SEATED_TURNS + side, 100);
    look(SEATED_ASIDE + side, some(500, 1100));
    if (up) look(SEATED_ASIDE_UP + side, some(1300, 2600));
    look(SEATED_ASIDE_LOW + side, some(800, 1500));
    look(SEATED_ASIDE + side, some(300, 900));
    look(SEATED_TURNS + side, 100);
    sits_and_blinks(0);
}
static void he_swings(void) {          // his feet, and less and less
    for (int n = 3 + (int)(3 * next_die()), i = 0; i < n; i++) {
        const float ms = 200 + 100 * i / n;
        look(SEATED_SWING, ms);
        look(SEATED_SITS, 100);
        look(SEATED_SWUNG, ms);
        look(SEATED_SITS, i == n - 1 ? 400 : 100);
    }
}
static void he_nods(void) {            // off, and starts up: has anybody seen it?
    look(SEATED_SHUT, some(400, 900));
    look(SEATED_SITS, some(300, 700));
    look(SEATED_SHUT, some(500, 900));
    look(SEATED_SHUT_LOW, some(800, 1300));
    breathes(SEATED_NODS, SEATED_SINKS, some(5000, 16000));
    look(SEATED_STARTS, 300);
    look(SEATED_SITS, some(500, 900));
    const int side = next_die() < .5f ? SEATED_TURNS_LEFT - SEATED_TURNS : 0;
    look(SEATED_TURNS + side, 100);
    look(SEATED_ASIDE + side, some(500, 900));
    look(SEATED_TURNS + side, 100);
    sits_and_blinks(1);
}
static void he_stretches(void) {
    look(SEATED_SHUT_LOW, 300);
    look(SEATED_STRETCHES, 200);
    look(SEATED_STRETCHED, some(700, 1200));
    look(SEATED_STRETCHES, 100);
    look(SEATED_LOW, some(500, 900));
    sits_and_blinks(1);
}
static void it_comes(void) {           // the robin (world_robin.c). He watches it come and feels it land, looks up, and is glad
    look(SEATED_SITS, 600);
    look(SEATED_TURNS, 100);
    look(SEATED_ASIDE_UP, 1000);
    look(SEATED_TURNS, 100);
    look(SEATED_SITS, 300);
    look(SEATED_LOW, 300);
    look(SEATED_SITS, 200);
    look(SEATED_SKY, 1200);
    look(SEATED_SHUT, 100);
    look(SEATED_SKY, 500);
    look(SEATED_GLAD, 1500);
    look(SEATED_SITS, 300);
}
static void the_robin(void) {          // is still there. He doesn't stir
    look(SEATED_SKY, some(900, 1500));
    look(SEATED_SHUT, 100);
    look(SEATED_SKY, some(600, 1200));
    look(SEATED_GLAD, some(1100, 1800));
}
static void his_eyes(void) {           // are heavy
    look(SEATED_SHUT, some(200, 500));
    look(SEATED_SITS, some(300, 800));
    look(SEATED_SHUT, some(500, 1100));
    look(SEATED_SHUT_LOW, some(700, 1500));
    look(SEATED_LOW, some(400, 900));
    sits_and_blinks(0);
}
// For a while he only sits there, and then he does something, never the same twice running.
static void on_the_edge(void) {
    static void (*const DOES[IDLES])(void) = {he_looks, he_swings, he_nods, he_stretches, the_robin, his_eyes};
    if (!idle.phrases && robin_comes()) {
        idle.did = THE_ROBIN;
        it_comes();
        return;
    }
    int now = (idle.did + 1 + (int)(next_die() * (IDLES - 1.01f))) % IDLES;
    if (now == HE_STRETCHES && idle.stretched) now = idle.did == HE_SWINGS ? THE_ROBIN : HE_SWINGS;
    if (now == THE_ROBIN && !robin_on_him()) now = idle.did == HE_LOOKS ? HIS_EYES : HE_LOOKS;
    idle.stretched |= now == HE_STRETCHES;
    breathes(SEATED_SITS, SEATED_LOW, some(2500, 8000));
    idle.did = now;
    DOES[now]();
}
int rhythm_looks(int act) { return act == ACT_PAUSE || act == ACT_SIT; }
void rhythm_stands(float ms) { idle.ms = ms; }
// He has turned aside: the drawing that is between that and one in which he faces us. Below 0: he does.
static int turns_back(int act) {
    const int g = idle.glance;
    if (act == ACT_SIT) return g == SEATED_ASIDE || g == SEATED_ASIDE_LOW || g == SEATED_ASIDE_UP ? SEATED_TURNS : g > SEATED_TURNS_LEFT ? SEATED_TURNS_LEFT : -1;
    return g > GLANCE_TURNS && g != GLANCE_TURNS_LEFT ? g > GLANCE_TURNS_LEFT ? GLANCE_TURNS_LEFT : GLANCE_TURNS : -1;
}
static int needed(void) { return call_pending || cheer_pending || player.leave || change.on || (idle.stays && lap.until <= 0) || (day.busy && !idle.busy); }
// The next drawing of it, a key of ACT_PAUSE or of ACT_SIT. Below 0: that was it.
int rhythm_look(float t) {
    const int loop = ACTS[player.act].loop;
    if (night.stage == NIGHT_INSIDE) return night_sleeps(t) ? loop + GLANCE_STANDS : -1;
    if (night.stage && !idle.left && idle.at == idle.count && !(needed() && !player_held)) {
        if (idle.phrases++) return -1;
        idle.count = idle.at = 0;
        const int morning = night.stage == NIGHT_MORNING;
        look(GLANCE_STANDS, morning ? 200 : 400);
        looks_aside(sky_side(!morning) < 0, morning ? 1100 : 1900, 1);      // at the sun, or at the moon
        look(GLANCE_STANDS, morning ? 300 : 700);
        look(GLANCE_SHUT, morning ? 100 : 700);
        look(GLANCE_STANDS, morning ? 200 : 300);
    }
    if (needed() && !player_held) {
        const int back = turns_back(player.act);
        idle.count = idle.at = 0;
        idle.left = 0;
        if (back < 0) return -1;
        idle.glance = back;
        return loop + idle.glance;
    }
    if (!idle.left && idle.at == idle.count) {
        const float stood = (t - player.loop_ms) * vg_pace;
        const int stays = lap.until > 0 && stage_top()->place == PLACE_HOME, again = stays ? t < lap.until && !(fire_right() && idle.phrases > 3 && die(8) < .16f) : stood < idle.ms;       // by the fire he dances now and then
        if (idle.phrases && !again) return -1;
        idle.count = idle.at = idle.asked = 0;
        idle.all++;
        if (player.act == ACT_SIT) on_the_edge(); else if (stays || idle.ms > 0) a_while(); else a_moment();
        idle.phrases++;
    }
    if (!idle.left) {
        idle.glance = idle.looks[idle.at].glance;
        idle.left = idle.looks[idle.at++].times;
    }
    idle.left--;
    return loop + idle.glance;
}

// ---- He stays

static float stay_ms(void) { return (240000 + 300000 * lot(25)) / vg_pace; }
int rhythm_stays(float t) { return lap.until > 0 && t < lap.until; }
void rhythm_stays_in(float t) {        // he has come into his room
    lap.until = rhythm_late() ? t + stay_ms() : 0;
}
// What comes after what he has just done, while he stays by the fire. -1: he walks on.
int rhythm_next(float t) {
    if (stage_top()->place != PLACE_HOME || !fire_right()) return -1;
    if (player.act == ACT_CAMP && lap.until <= 0 && rhythm_late() && lap.stays == BY_THE_FIRE) lap.until = t + stay_ms();
    if (!rhythm_stays(t)) return -1;
    return player.act == ACT_CAMP ? ACT_PAUSE : player.act == ACT_PAUSE ? ACT_CAMP : -1;
}
void rhythm_act(int act, float t) {    // he begins it
    if (rhythm_looks(act)) {
        const int stop = act == ACT_PAUSE && stage_top()->place == PLACE_HOME ? stop_here(lap_x(player.x)) : -1;
        if (stop >= 0) lap.stops[stop] = NEVER;
        idle.count = idle.at = idle.left = idle.phrases = 0;
        idle.all++;
        idle.glance = idle.stretched = 0;
        if (stage_top()->place != PLACE_ROOM) idle.ms = 0;
        if (act == ACT_PAUSE && stage_top()->place == PLACE_HOME && !fire_right()) lap.until = 0;
        if (act == ACT_SIT) {
            if (rhythm_late()) lap.until = t + stay_ms(); else idle.ms = 6000;
        }
        idle.stays = lap.until > 0;
        idle.busy = day.busy;
    } else if (act == ACT_GREET) lap.greets = 0;
    else if (act == ACT_DOZES) abacus_nods_off();
    if (act == ACT_WALK || (ACTS[act].kind == KIND_GLASS && !indoors())) lap.until = 0;         // called at home he goes on with his night
}

void rhythm_opened(void) { lap.greets = 1; }
float rhythm_quiet(float t) { return lap.quiet_ms >= NEVER / 2 ? 0 : t - lap.quiet_ms; }
void rhythm_tick(float t) {
    if (day.busy) {
        if (lap.quiet_ms < NEVER / 2 && t - lap.quiet_ms > GONE_MS) lap.greets = 1;          // somebody is back
        lap.quiet_ms = NEVER;
    } else if (lap.quiet_ms >= NEVER / 2) lap.quiet_ms = t;
    if (lap.until > 0 && (!rhythm_late() || night_due(t))) lap.until = 0;
    if (stage_count != 1 || stage_top()->place != PLACE_HOME) return;
    const float x = lap_delta(lap_x(player.x) - NEXT_LAP);
    if (lap.x < 0 && lap.x > -60 && x >= 0 && x < 60) {
        lap.n++;
        make_up_his_mind();
    }
    lap.x = x;
}
void rhythm_reset(void) {
    memset(&lap, 0, sizeof(lap));
    memset(&idle, 0, sizeof(idle));
    lap.n = vg_laps;
    lap.greets = 1;
    lap.quiet_ms = NEVER;
    lap.x = NEVER;
    lap.stays = IN_HIS_ROOM;
    make_up_his_mind();
}
void rhythm_younger(float by) {
    clock_back(&lap.quiet_ms, by);
    if (lap.until > 0) lap.until = fmaxf(lap.until - by, 1);
}
void rhythm_say(char* out, int size) {
    snprintf(out, size, "lap %d does %03x stops %.0f %.0f %.0f %.0f home %d stays %d", lap.n, lap.does, lap.stops[0], lap.stops[1], lap.stops[2], lap.stops[3], lap.home, lap.stays);
}
