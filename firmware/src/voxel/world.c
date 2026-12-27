// The voxel world: Clawd's home, and the places he goes to, in blocks. One
// renderer for the board (voxel_panel.cpp) and for the laptop (tools/voxel).
// world.h is what everybody else sees of it; world_internal.h says how a
// picture is made and which file does what.
//
// This file keeps the clocks. The world has its own: it runs faster while he
// hurries to the glass. It moves on in ticks, whatever the frame rate, so the
// laptop and the board always agree.
#include "world_weather.h"

Picture pic;

static int started;
static float real_ms;                  // vg_begin's clock at the last tick
static float world_ms;                 // and the world's
static float tick_ms;                  // the world has been worked out up to here
static float step_ms;                  // vg_step's own clock
static unsigned ticks;

void world_forget(void) { started = 0; }
void vg_reset(void) {
    pic.ms = tick_ms = real_ms = world_ms = step_ms = 0;
    ticks = 0;
    player_reset();
    day_reset();
    night_reset();
    wander_reset();
    weather_reset();
    town_reset();
    tree_reset();
    room_reset();
    office_reset();
    words_reset();
    bars_reset();
    started = 1;
}

static void tick(float t) {
    ticks++;
    day_tick(t, ticks);
    if ((ticks & 3) == 1) bars_tick();
    night_tick(TICK * .001f);
    player_tick(t);
    club_tick();
    if (stage_top()->place == PLACE_OFFICE) office_tick(t);
    weather_tick(t, ticks);
    tree_tick();
    sea_tick(t);
    shade_tick();
    scenes_tick(t);                    // after the weather: the bug only comes when it is dry
    const float lap = 4096;            // a float can't tell one cell from the next for ever
    // A change has places of its own that would stay behind: it waits for the end of that.
    if (!change.on && player_settled() && player_x(t) > lap) player_shift(lap);
}

// What the change has him, the camera and the sky do instead.
static void directed(void) {
    if (change.held) pic.cam_x = change.cam_x;
    pic.dim_tall *= change.dim;
    pic.sky *= change.glow;
    if (change.him <= 0) return;
    pic.x = change.cam_x + change.him_x;
    pic.z = glass_z(change.him_z > 0 ? change.him_z : LANE_Z) + player_deep(pic.ms) - pic.cam_z;
    pic.zoom = glass.focal / pic.z;
    pic.anim = change.him_anim;
    pic.frame = change.him_frame;
    pic.mirrored = change.him_mirrored;
    pic.turn = change.him_turn;
    day.path_h = stage_top()->place == PLACE_HOME ? under_him(pic.x + stage_top()->base, player_deep(pic.ms)) : 0;
}
// Where everything is at this moment.
static void picture(float ms) {
    const Key* k = &KEYS[player.key];
    pic.ms = ms;
    pic.nearness = 440 / player_distance(ms);
    pic.dim_tall = 1;
    pic.x = player_x(ms);
    pic.cam_z = follow.cam_z + follow.cam_z_speed * (ms - tick_ms) * .001f;
    pic.z = glass_z(player_distance(ms)) + player_deep(ms) - pic.cam_z;
    pic.cam_x = follow.cam_x + follow.cam_speed * (ms - tick_ms) * .001f;
    const int eases = voyage_sails();  // from the quay the swell takes his boat little by little, and lets go of it as slowly
    pic.afloat = ease((ms - ride.afloat) / (eases ? 1400 : 450)) * (1 - ease((ms - ride.ashore) / (eases ? 1200 : 600)));
    pic.on_cloud = (4.6f * ease((ms - ride.up) / 500) + .8f * sine(ms / 2640) * ease((ms - ride.up) / 900)) * (1 - ease((ms - ride.down) / 500));
    pic.turn = follow.turn;
    pic.zoom = glass.focal / pic.z;
    const int whole = (int)(pic.zoom + .5f);
    if (fabsf(pic.zoom - whole) < .004f) pic.zoom = whole;       // so his pixels are all the same size
    const float ducks = stage_top()->door ? door_ducks(HOUSE_AT + LANE_Z - pic.cam_z) : 0;
    pic.cam_h = CAMERA_H - ducks;
    pic.horizon = glass.horizon_home - (glass.horizon_home - glass.horizon_call) * ease((pic.nearness - 7) / 5) + ducks * pic.zoom;     // his feet stay on their row
    pic.anim = k->anim;
    pic.frame = k->frame;
    pic.mirrored = k->flags & KEY_MIRRORED;
    pic.act = player.act;
    pic.sky = day.air;
    pic.bottom = glass.bottom;
    if (change.on) directed();
    pic.afloat *= voyage_floats();
}

static float run(float ms) {
    if (!started || ms < real_ms) vg_reset();
    while (real_ms + TICK <= ms) {
        real_ms += TICK;
        world_ms += TICK * hurry;
        while (tick_ms + TICK <= world_ms) {
            tick_ms += TICK;
            player_run(tick_ms);
            tick(tick_ms);
        }
    }
    ms = world_ms + (ms - real_ms) * hurry;
    if (ms < tick_ms) ms = tick_ms;
    player_run(ms);
    return ms;
}
static void lay_out(float ms) {
    shapes_reset();
    picture(ms);
    day_lamps(ms);
    door_prepare();
    sky_place();
    shade_ready();
    room_prepare();
    blocks_layout();
    blocks_events();
}
static void begin(float ms, int most) {
    ms = run(ms);
    piece_count = 0;
    if (!wander_on(ms)) bars_draw(most);
    lay_out(ms);
    blocks_share_reset(0, row_count);
}
void vg_begin(float ms) { begin(ms, MAX_PIECES); }

// ---- For the change, which moves the world on in small steps of its own

static float now_ms;
float world_now(void) { return now_ms; }
float world_cam(void) { return follow.cam_x + follow.cam_speed * (now_ms - tick_ms) * .001f; }
void world_picture(void) {
    lay_out(now_ms);
    blocks_share_reset(0, row_count);
}
void world_no_picture(int warm_up) {
    static int next;
    shapes_reset();
    if (!warm_up) {
        blocks_share_reset(0, 0);
        return;
    }
    lay_out(now_ms);
    if (next >= row_count) next = 0;
    const int from = next;
    next += warm_up;
    blocks_share_reset(from, next < row_count ? next : row_count);
}

// All clocks go back by so many ms: a float can't tell one ms from the next
// for ever. Whoever keeps a time turns it back here, by clock_back, in use or
// not; tools/voxel/twin.c finds the one that was forgotten.
void world_younger(float by) {
    player_younger(by);
    club_younger(by);
    scenes_younger(by);
    sea_younger(by);
    day_younger(by);
    weather_younger(by);
    tree_younger(by);
    town_younger(by);
    words_younger(by);
    world_ms -= by;
    tick_ms -= by;
    now_ms -= by;
    pic.ms -= by;
}
static void stay_young(void) {
    if (!started) vg_reset();
    // The clouds may jump by a little, so not while anybody sees them, if it
    // can wait.
    if (tick_ms > 1.2e7f || (tick_ms > 5.4e6f && stage_top()->place != PLACE_HOME)) {
        world_younger(CLOCKS_BACK * floorf((tick_ms - 10000) / CLOCKS_BACK));
        step_ms -= real_ms;
        real_ms = 0;
    }
}
void vg_step(float dt) {
    if (change.on && change_step(dt)) return;
    stay_young();
    step_ms += dt;
    begin(step_ms, RUNS_SLOWLY);
    change_catch_up();
}
void world_run(float dt) {
    stay_young();
    step_ms += dt;
    now_ms = run(step_ms);
}

#ifndef ESP_PLATFORM
void vg_time(float ms) {
    vg_begin(ms);
    vg_blocks_share();
    vg_prep();
    vg_shapes(0);
    vg_shapes(1);
}
#endif
