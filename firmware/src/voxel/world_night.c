// Goodnight. Late, and when nobody has worked for a quarter of an hour, he walks on to
// his own door without stopping, looks at the moon once more and goes in. The camera
// stays outside: his windows go dark one after the other, the last one somewhat later,
// and those of the town with them. In the morning, or as soon as there is work or he is
// called, there is light again and he comes out.
// He never turns round on the doorstep: whatever changes meanwhile waits until he is
// all the way in or out (door_lets_go).
#include "world_rhythm.h"
#include "world_places.h"

#include <string.h>

float vg_night[2] = {23, 7};
float vg_idle = -1;
struct Night night;

#define QUIET_MS 900000.0f             // so long nobody has worked
#define SOON 300000.0f                 // so long before that he doesn't begin anything he would be fetched from
#define SOON_H .1f                     // and so many hours before the night
#define NEARER 30                      // cells the camera goes up to his house

static int in_the_night(float hour) {
    const float from = vg_night[0], to = vg_night[1];
    hour -= 24 * floor_int(hour / 24);
    return from <= to ? hour >= from && hour < to : hour >= from || hour < to;
}
static int due(float t, float ms, float ahead) { return vg_seed && !day.busy && in_the_night(hour_of_day() + ahead) && (vg_idle >= 0 ? vg_idle : rhythm_quiet(t)) >= ms; }
int night_due(float t) { return due(t, QUIET_MS, 0) && (night.stage || house_opens(&HOUSES[HIS_HOUSE])); }
int night_soon(float t) { return due(t, QUIET_MS - SOON, SOON_H); }
static int kept_up(void) { return call_pending || player.next >= 0; }

// He is on his way past his door, and it is time.
#define TURNS_BACK 60                  // cells: so little past it he doesn't walk all the way round
int night_here(float t) {
    const float past = lap_delta(lap_x(player.x + key_advance(&KEYS[ACTS[ACT_WALK].out])) - DOOR_AT);
    return !night.stage && !circuit.on && night_due(t) && !kept_up() && !cheer_pending && !change.on && player_settled() && stage_top()->place == PLACE_HOME &&
           past > -3.2f && past < TURNS_BACK;
}
int night_sleeps(float t) { return night_due(t) && !kept_up(); }
// What he does next. Below 0: it is no business of the night's.
int night_next(float t) {
    switch (night.stage) {
    case NIGHT_NONE:
        if (!night_here(t)) return -1;
        night.stage = NIGHT_LOOKS;
        return ACT_PAUSE;
    case NIGHT_LOOKS:
        if (!night_sleeps(t) || cheer_pending || !door_for_the_night(0)) break;
        night.stage = NIGHT_GOES_IN;
        return ACT_ROAM;
    case NIGHT_GOES_IN:
        night.stage = NIGHT_INSIDE;
        return ACT_PAUSE;
    case NIGHT_INSIDE:
        if (!door_for_the_night(1)) return ACT_PAUSE;
        night.stage = NIGHT_COMES_OUT;
        player_was_home(t);
        return ACT_ROAM;
    case NIGHT_COMES_OUT:
        if (kept_up() || cheer_pending || day.busy || in_the_night(hour_of_day())) break;
        night.stage = NIGHT_MORNING;
        return ACT_PAUSE;
    }
    night.stage = NIGHT_NONE;
    return -1;
}
// He is wanted on the meters. If he is in bed he is at the door at once.
void night_over(void) {
    if (night.stage == NIGHT_INSIDE && door_for_the_night(-1)) player_room(PLACE_ROOM, ROOM_AT, pic.ms);
    if (night.stage == NIGHT_GOES_IN || night.stage == NIGHT_INSIDE || night.stage == NIGHT_COMES_OUT) door_by_day();
    if (night.stage == NIGHT_INSIDE) player_was_home(world_now());
    night.stage = NIGHT_NONE;
    night.near_u = 0;                  // the camera is the door's now
}

void night_tick(float dt) {
    const int in = night.stage == NIGHT_GOES_IN || night.stage == NIGHT_INSIDE, home = night.stage == NIGHT_INSIDE;
    if (!night.stage && night.near_u <= 0 && night.lights_out <= 0 && night.dark <= 0) return;
    const float was = night.near_u;
    night.near_u = toward(night.near_u, in, dt / (in ? 6.5f : kept_up() ? 1.7f : 3.2f));
    night.lights_out = toward(night.lights_out, home, dt / (home ? 3.6f : .9f));
    night.in_s = home ? night.in_s + dt : 0;
    night.dark = toward(night.dark, home && night.in_s > 7.2f, dt / (home ? 1.4f : .5f));
    if (was <= 0 && night.near_u <= 0) return;
    // Not on a spring: its long end would move the house by single pixels for seconds.
    const float to = NEARER * ease(night.near_u);
    follow.cam_z_speed = dt > 0 && night.near_u > 0 && night.near_u < 1 ? (to - follow.cam_z) / dt : 0;
    follow.cam_z = follow.to = to;
}
// How dark this piece of his windows is, u of the way across the house: they go out one after the other.
float night_window(int the_one, float u) { return the_one ? ease(night.dark) : ease(clampf(night.lights_out * 4.2f - 3.2f * (1 - u), 0, 1)); }
float night_town(void) { return 1 - .82f * ease(night.lights_out); }
void night_reset(void) { memset(&night, 0, sizeof(night)); }
