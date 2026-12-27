// The robin of the monument. It lives on top of the stone and looks after him when he
// passes. Once he sits on the bench beside it, as still as the stone, it flies over to him and keeps him company on his head: it
// turns round, it hops, it looks down at him when he looks up, and it sleeps when he does. When he gets up it
// flies back. By night it is in the light of the lamp there, or nobody would know what that dark thing is.
#include "world_weather.h"

#include <string.h>

#define SETS_OUT 900                   // ms after he has sat down. Before that
#define DUCKS 300                      // it ducks for so long
#define FLIES_OVER 1400                // and so long it is in the air,
#define FLIES_BACK 1100
#define FLIES_FAST 520                 // when somebody is needed
#define FLIES_OFF 200                  // and when the meters come: the stone is about to go
#define HOP_MS 190
#define FLUTTERS_MS 700
#define WINGS_ROUND 2000               // ms: 13 beats to the last bit. A float that only grew would stand still after a day and a half at home
#define FALLS_ASLEEP 900               // so long after him

enum { LOOKS_RIGHT, LOOKS_LEFT, LOOKS_AT_US, PEERS, SLEEPS, FLUTTERS };       // each of the first three begins with a hop
static struct {
    float over;                        // 0: on the stone, 1: on him
    float down;                        // 1: down on the back of the bench, while somebody is needed: up there are the words. On a low glass always: there is the clock
    float head;                        // so high up he is under it, in cells: it goes up and down with him
    int does, lots;                    // lots: so often it has thought of something
    float ms, lasts;                   // so long it has done that, and so long it will
    float asleep;                      // ms since he dozed off
    float wings;                       // ms they have been at it
    int he;                            // what he did a moment ago: his drawing (minds_him)
} robin;

int robin_on_him(void) { return robin.over >= 1 && robin.down <= 0; }
int robin_comes(void) { return robin.over <= 0 && robin.down <= 0; }
void robin_home(void) {
    const int lots = robin.lots;
    memset(&robin, 0, sizeof(robin));
    robin.lots = lots;
}
void robin_reset(void) { memset(&robin, 0, sizeof(robin)); }

static int on_the_bench(void) { return player.act == ACT_REST || player.act == ACT_SIT; }
static void does(int what, float lasts) {
    robin.does = what;
    robin.ms = 0;
    robin.lasts = lasts;
}
static float lot(int what) { return rand01(robin.lots, what, vg_seed + 240); }
// Of its own accord. On the stone it always has an eye on him.
static void thinks_of_something(int left) {
    robin.lots++;
    const float q = lot(1), ms = 700 + 2800 * lot(2);
    if (lot(3) < .2f) does(robin.does <= LOOKS_AT_US ? robin.does : LOOKS_AT_US, HOP_MS + 90);       // only a hop, and another thought
    else if (!robin_on_him()) does(q < .3f ? LOOKS_AT_US : left ? LOOKS_LEFT : LOOKS_RIGHT, ms);
    else if (q < .2f) does(PEERS, 500 + .3f * ms);
    else does(q < .6f ? LOOKS_AT_US : q < .8f ? LOOKS_LEFT : LOOKS_RIGHT, ms);
}
// What he does under it, and what it makes of that. he: his drawing on the bench (moves/bench.py), below 0: he has his laptop.
static void minds_him(int he) {
    const int nods = he == SEATED_NODS || he == SEATED_SINKS, before = robin.he;
    robin.he = he;
    robin.asleep = nods ? robin.asleep + TICK : 0;
    if (robin.does == FLUTTERS) return;
    if ((he == SEATED_STARTS && robin.does == SLEEPS) || (he == SEATED_STRETCHES && before != he && before != SEATED_STRETCHED)) does(FLUTTERS, FLUTTERS_MS);
    else if (he == SEATED_SKY) {
        if (robin.does != PEERS) does(PEERS, 400);
        robin.lasts = robin.ms + 400;
    } else if (he == SEATED_GLAD) {
        if (robin.does != LOOKS_AT_US || robin.ms > 2.6f * HOP_MS) does(LOOKS_AT_US, 900);
    } else if (robin.asleep > FALLS_ASLEEP) {        // its head sinks first
        const int now = robin.asleep > FALLS_ASLEEP + 500 ? SLEEPS : PEERS;
        if (robin.does != now) does(now, 0);
        robin.lasts = robin.ms + 400;
    }
}
void robin_tick(float t, float his_x) {
    const int needed = vg_calling() || change.on, sits = on_the_bench() && player.seg == SEG_LOOP && !needed, left = his_x < MONUMENT_X + 8;
    const float sat = sits ? t - player.loop_ms : 0, was = robin.over;
    robin.over = toward(was, sat > SETS_OUT, TICK / (sat > SETS_OUT ? FLIES_OVER : change.on ? FLIES_OFF : needed ? FLIES_FAST : FLIES_BACK));
    const int room = glass_ceiling(MONUMENT_Z, 1) > PROPS[PROP_STONE].h + PROPS[PROP_ROBIN].h + 1;
    robin.down = !room ? 1 : toward(robin.down, vg_calling(), TICK / 400);
    if ((robin.wings += TICK) >= WINGS_ROUND) robin.wings -= WINGS_ROUND;
    robin.ms += TICK;
    if (robin.over > 0 && robin.over < 1) does(sits ? LOOKS_LEFT : LOOKS_RIGHT, 600);        // that way it flies, and that way it lands
    else if (robin.over >= 1) minds_him(player.act == ACT_SIT ? player.key - ACTS[ACT_SIT].loop : -1);
    else if (sat > SETS_OUT - DUCKS) does(PEERS, DUCKS);
    if (robin.ms > robin.lasts) thinks_of_something(left);
}

static float arc(float u) { return u > 0 && u < 1 ? 4 * u * (1 - u) : 0; }
void robin_put(float lap, float his_x) {
    static const uint8_t DRAWN[] = {PROP_ROBIN, PROP_ROBINL, PROP_ROBIN_AT_US, PROP_ROBIN_PEERS, PROP_ROBIN_SLEEPS};
    const float down = ease(robin.down), hx = lap - MONUMENT_X + his_x + 1.5f, sx = lap + 8 - 29 * down, z = MONUMENT_Z - .2f - (MONUMENT_Z - 5) * down, u = ease(robin.over);
    const float stone = PROPS[PROP_STONE].h, high = stone + (art_of(rest_bench()).h - stone) * down;
    const float his_top = clawd_top(pic.anim, pic.frame, 28) + scenes_seat() + pic.lift;
    if (on_the_bench() && player.seg == SEG_LOOP && !change.on) robin.head = his_top;
    const int flies = (robin.over > 0 && robin.over < 1) || (robin.down > 0 && robin.down < 1), flap = (int)(robin.wings * .013f) & 1;
    const int left = robin.over > 0 && robin.over < 1 ? robin.does == LOOKS_LEFT : vg_calling();
    const float up = flies ? 4 * arc(robin.over) : robin.does == FLUTTERS ? 4 * arc(robin.ms / FLUTTERS_MS) : robin.does <= LOOKS_AT_US ? 1.5f * arc(robin.ms / HOP_MS) : 0;
    const float at_z = z + (-.2f - z) * u, x = sx + (hx - sx) * u;
    float h = high + (robin.head - high) * u + up;
    if (flies && robin.over > .5f && fabsf(x - hx) < 13) h = fmaxf(h, his_top + 1);       // he jumps up, and it is still over him
    // It comes and goes with what it sits on, and goes under with it: all of it, so by its own height more. In the air the less, the nearer it is to him.
    prop_on = down > 0 ? (struct On){art_of(rest_bench()).h, lap + REST_X + 2 - MONUMENT_X, 5} : (struct On){PROPS[PROP_STONE].h, lap, MONUMENT_Z};
    prop_on.high += PROPS[PROP_ROBIN].h;
    const float sunk = (1 - change_grown(prop_on.x - stage_top()->base, prop_on.z + LANE_Z)) * (prop_on.high + 3);
    h += sunk * u;
    // Tall things are darker below the clock, but it is small and never comes near it.
    const float bright = 1 + (1 / fmaxf(haze(screen_y(h - sunk + 5, glass.focal / (at_z + LANE_Z))), .45f) - 1);
    prop_lamplit = 1;
    prop_put(flies ? (left ? PROP_RFLY0L : PROP_RFLY0) + flap : robin.does == FLUTTERS ? PROP_RFLY0L + flap : DRAWN[robin.does], x, at_z, h, bright);
    prop_lamplit = prop_on.high = 0;
}
