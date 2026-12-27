// The puddle on his path. In winter more of the path is under it, frozen, and he on that (tools/voxel/moves/slip.py). It
// freezes and thaws where nobody looks. What he does there follows from what he knows of the ice: on new ice he takes a run-up and falls, the next time
// round he feels his way and falls from joy, and from then on he can do it, nearly always. After a thaw, or when fresh
// snow comes down on it, it is new to him again.
#include "world_weather.h"

#include <string.h>

#define SLIPS_X (ICE_X - ICE_HALF - 46)         // so far before it he takes his run-up,
#define CREEPS_X (ICE_X - ICE_HALF - 13)        // and here his toe gets to it
#define FALLS_AGAIN 8                           // once he can do it he falls once in so many times, and never soon after the last time
static int rounds;                              // so many times he has been over it

void ice_new(void) { rounds = 0; }
static float from_ice(float x) { return lap_delta(x - ICE_X); }
// It is over whatever his path is there: from the 20th century on that is the pavement before the subway.
int puddle_lies(float lx, float z) {
    const float in = weather.ice ? from_ice(lx) / ICE_HALF : lap_delta(lx - PUDDLE_X) / 17, deep = (z - 1) / 8;
    return in * in + deep * deep < 1;
}
static int in_sight(void) {
    const float half = (glass.right - glass.left) * .5f * (LANE_Z + 12) / glass.focal + 24;       // the camera goes ahead of him, or lags behind
    return stage_of(PLACE_HOME) && fabsf(lap_delta(lap_x(player.x) - ICE_X)) < ICE_HALF + half;
}
// opens: nobody has been looking.
void ice_tick(int opens) {
    const int is = weather.cover > (weather.ice ? .1f : .3f);
    if (is == weather.ice || (!opens && in_sight())) return;
    weather.ice = is;
    ice_new();
    if (opens && remembered) memset(remembered, 0, MAX_REMEMBERED * sizeof(*remembered));      // the ground he sees again is what it was before
}

// ---- What he does there

static int act_now(void) {
    if (!weather.ice) return -1;
    if (rounds < 2) return rounds ? ACT_SPLITS : ACT_SLIP;
    const uint32_t q = hash3((rounds - 2) / FALLS_AGAIN, 0, vg_seed + 210);
    if ((rounds - 2) % FALLS_AGAIN != FALLS_AGAIN / 2 + (int)(q % (FALLS_AGAIN / 2))) return ACT_CREEP;
    return q >> 8 & 1 ? ACT_SLIP : ACT_SPLITS;
}
// The act for him who has come to this x of his lap on foot, -1: none.
int ice_here(float x) {
    const int act = act_now();
    const float runs = lap_delta(x - SLIPS_X), creeps = lap_delta(x - CREEPS_X);
    if (act == ACT_SLIP && runs >= -3 && runs < 3) return act;
    return act >= 0 && creeps >= -3 && creeps < 3 ? act == ACT_SLIP ? ACT_SPLITS : act : -1;       // he has been kept from his run-up
}
int ice_under(void) { return weather.ice && stage_top()->place == PLACE_HOME && fabsf(from_ice(lap_x(player.x))) < ICE_HALF; }
// So much of it is in the picture before he runs.
int ice_ahead(void) {
    if (stage_top()->place != PLACE_HOME || vg_calling()) return 0;
    const float to = lap_delta(lap_x(player.x) - SLIPS_X);
    return player.act == ACT_SLIP ? player.seg == SEG_IN && player.key < ACTS[ACT_SLIP].in + SLIP_RUNS : player.act == ACT_WALK && act_now() == ACT_SLIP && to > -18 && to < 3;
}
void ice_crossed(void) { if (rounds >= 2 || player.act != ACT_CREEP) rounds++; }
// He is needed, or on his way to the meters: the key he gets to his feet with, -1: he is in the air.
int ice_lets_go(void) {
    if (!(call_pending || change.hurry > 0) || player.act < ACT_SLIP || player.act > ACT_CREEP) return -1;
    const int up = UP_FROM[player.key - ACTS[ACT_SLIP].in];
    if (!up) return -1;
    if (up <= UP_SEATED) ice_crossed();         // he has been down, and knows it
    return ACTS[ACT_UP].loop + up - 1;
}
