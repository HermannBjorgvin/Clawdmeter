// The change between the meters and the world where he sits in a corner of the
// home screen, between bars or cards (world_change_cards.c): Clawd's way out of
// that corner and into the world, and back; the camera, that waits for him; and
// what a picture is made of.
//
// One clock, u, places everything but him: 0 are the meters, moments()->end is
// the world, in seconds of the way in. He has a stage at either end (corner,
// land) and a state on each, so that he is always on one of them, or on none
// for the moment he takes from one to the other.
#include "world_change.h"
#include <string.h>

// The land: cells a second, seconds for a block, and where it begins, in cells
// from the middle of the picture.
#define WAVE_SPEED 155.0f
#define WAVE_DUR .44f
#define WAVE_X (-34.0f)
static const struct ChangeWave WAVE = {1 / WAVE_SPEED, 1 / WAVE_DUR, .uneven = .10f, .depth = .55f};
static const Span GROUND = {0, .30f};  // the colour of the panel, from the theme's to black
// Him.
#define STROLL 14.7f                   // cells a second
#define CROUCH .067f                   // seconds
#define TOUCH_DOWN .034f
#define DRAWS_BACK .22f
#define BACK_TO_LANE .5f               // from the glass
#define WARM_UP 200                    // ms in which every row of blocks is worked out, before the first of them is seen

// ---- Him. First his corner

static inline int corner_cell(void) { return show->corner.large ? show->corner.large : show->m.him.cell; }
static inline int corner_feet(void) { return show->corner.large ? show->corner.low : show->m.him.feet; }
static float corner_edge(void) {       // there he is off the glass
    return rim(-1) - 12.5f * corner_cell();
}
static void corner_step(float d) {
    Corner* c = &show->corner;
    const struct Times* T = moments();
    const float q = corner_cell(), home = show->m.him.home, edge = corner_edge();
    c->t += d;
    if (c->state == LOOKS_IN && c->t >= DRAWS_BACK) {
        c->state = GONE_OFF;
        show->left_land = 0;
        show->gone = 0;
    }
    if (c->state == HOPS && c->t >= 2 * CROUCH + .30f) {
        c->x = c->x0;
        c->t = 0;
        c->state = !c->stay ? RUNS : fabsf(c->x0 - home) < 1 ? SITS : COMES;
        c->walked = 0;
    }
    if (c->state == RUNS) {
        c->v = STROLL * (3 + 17 * c->t);
        c->walked += c->v * d;
        c->x -= c->v * d * q;
        if (c->x < edge) {
            c->state = GONE_OFF;
            c->large = 0;
            show->left_land = 0;
            show->gone = 0;
        }
    }
    if (c->state == TURNS) {
        c->x += (c->next == COMES ? -1 : 1) * c->v * d * q * fmaxf(0, 1 - c->t / .12f);
        if (c->x < edge - 6) c->x = edge - 6;
        if (c->t >= .12f) {
            c->state = c->next;
            c->t = 0;
            c->walked = 0;
        }
    }
    if (c->state == COMES) {
        const float D = (home - c->x) / q;
        if (D <= .05f) {
            c->state = SETTLES;
            c->x = home;
            c->t = 0;
        } else {
            c->v = STROLL * sqrtf(1 + 1.5f * D);
            c->x = fminf(home, c->x + c->v * d * q);
        }
    }
    if (c->state == SETTLES && c->t >= .134f) c->state = SITS;
    show->gone += d;
    const float pause = !show->left_land ? 0 : show->land.ride >= 0 ? .10f : .24f;
    if (c->state == GONE_OFF && show->land.state == OUT && show->dir < 0 && show->gone >= pause && show->u <= T->corner) {
        c->state = COMES;
        c->x = edge;
        c->t = 0;
    }
}
// A hop on the official drawings: which one, and how high his feet are.
static int hop(float t, float air, float height, float* up) {
    *up = 0;
    if (t < CROUCH) return 1;
    const float a = (t - CROUCH) / air;
    if (a < 1) {
        *up = 4 * height * a * (1 - a);
        return a < .12f ? 2 : a < .25f ? 3 : a < .7f ? 4 : a < .85f ? 7 : 8;
    }
    return t - CROUCH - air < TOUCH_DOWN ? 9 : 10;
}
static inline float drawn_up(int frame) { return 37 - clawd_lowest(ANIM_JUMPING, frame); }
static void corner_draw(void) {
    const Corner* c = &show->corner;
    const float q = corner_cell(), feet = corner_feet(), D = (show->m.him.home - c->x) / q;
    const Key* k;
    float up;
    int f;
    switch (c->state) {
    case SITS: part_him(ANIM_WALKING, 0, 0, c->x, feet, q); break;
    case LOOKS_IN: {                   // he draws his head back
        const float a = clampf(c->t / DRAWS_BACK, 0, 1);
        part_picture(show->m.big.bits, show->m.big.x + (int)((glass.w - show->m.big.x) * a * a), show->m.big.y, show->m.big.w, show->m.big.h, show->m.paint);
        break;
    }
    case HOPS: {
        const float a = clampf((c->t - CROUCH) / .30f, 0, 1);
        f = hop(c->t, .30f, moments()->hop, &up);
        part_him(ANIM_JUMPING, f, a > .5f, c->x0 + moments()->side * px() * sinf(3.14159265f * a), feet - (up - drawn_up(f)) * q, q);
        break;
    }
    case RUNS:
        k = loop_key_far(ACT_WALK, c->walked);
        part_him(k->anim, k->frame, 1, c->x, feet, q);
        break;
    case TURNS:
        f = c->t < .05f ? (c->next == COMES ? 3 : 4) : 0;
        part_him(ANIM_WALKING, f, (c->next == COMES) == (c->t < .06f), c->x, feet, q);
        break;
    case COMES:
        k = loop_key_far(ACT_WALK, -D);
        part_him(k->anim, k->frame, 0, c->x, feet, q);
        break;
    case SETTLES:                      // he stops, sinks a little and stands
        if (c->t < .05f) part_him(ANIM_WALKING, 1, 0, c->x, feet, q); else part_him(ANIM_JUMPING, 11, 0, c->x, feet, q);
        break;
    }
}

// ---- And in the world

static inline float beyond(void) {     // there he is out of the picture
    return moments()->half * fmaxf(1, 1 + (player.deep - follow.cam_z) / LANE_Z) + 13;
}
static inline int on_ride(int act) { return act == ACT_RACE || act == ACT_SAIL || act == ACT_FLY; }
// His boat falls behind the picture. By itself it would have to go astern, through the quay.
static inline int astern(void) { return show->land.state == LEAVES_LAND && show->land.ride == ACT_SAIL; }
// He lives there again, from here on.
static void resume(void) {
    const float z = player_distance(world_now()), ahead = astern() ? show->land.v : 0;
    player_held = 0;
    const int deep = player.deep > 0;
    if (show->land.ride == ACT_SAIL) voyage_resumes(show->cam + show->land.x);          // his boat goes ahead again
    else if (deep) player_goes_on(show->cam + show->land.x);
    else player_place(show->cam + show->land.x);
    const int to_his_boat = !deep && player_goes_aboard();
    player.z = z;
    show->land.state = ENTERS;
    show->land.t = .8f;
    const int goes_to_him = deep || to_his_boat || show->land.ride == ACT_SAIL;
    show->hold = !goes_to_him;         // out of the land he comes to where the camera is, but his boat is too slow for that
    show->stand = show->cam;
    if (goes_to_him) {
        follow.cam_x = show->cam;
        follow.cam_speed = show->cam_speed + ahead;
    }
}
// He is in the world and is called back: he drops what he is doing.
static void leave_land(void) {
    static const struct { uint8_t anim, n, frames[6]; } PUT_AWAY[] = {{ANIM_LAPTOP, 6, {15, 17, 18, 19, 20, 21}}, {ANIM_TRUMPET, 2, {31, 32}}, {ANIM_MAGNIFIER, 5, {36, 37, 38, 39, 40}},
                                                                      {ANIM_BASKETBALL, 3, {34, 35, 36}}, {ANIM_SOCCER, 4, {45, 46, 47, 48}}};
    Land* w = &show->land;
    const Key* k = &KEYS[player.key];
    const float x = player_x(world_now()) - show->cam;
    player_held = 1;
    w->x = x;
    w->t = w->walked = 0;
    w->ride = -1;
    w->puts = 0;
    w->stows = -1;
    w->air = 0;
    show->brake = 0;
    const float z = player_distance(world_now());
    const int sails = k->anim == ANIM_SAILING_SCENE || player.act == ACT_HAIL, called = calling() && !sails, deep = player_deep(world_now()) > 0 && !sails, low = clawd_lowest(k->anim, k->frame);
    const float lift = voyage_lift();
    const int from_boat = !sails && (player.act == ACT_ABOARD || player.act == ACT_ASHORE);
    w->from = w->inside = w->hops = 0;
    if (from_boat) {
        w->puts = voyage_stows(w->put);
        w->hops = voyage_hops(show->cam + x);
    } else if (deep) w->inside = door_runs_out(show->cam + x);
    else if (called) player_place(show->cam + x);
    if (called) {                      // from the glass he goes back to the lane, as large as he is there
        player.z = z;
        w->from = z < LANE_Z - .5f ? z : 0;
        w->back = 0;
    }
    if (w->state == ENTERS && x < 9 - moments()->half) {         // only half in: he backs out the way he came
        w->state = BACKS_OUT;
        show->cam_speed = 0;
        return;
    }
    w->state = JUMPS;
    w->stay = 0;
    w->anim = k->anim;
    w->mirrored = k->flags & KEY_MIRRORED;
    w->turn = follow.turn;
    if (low - lift < 34) w->air = 37 - low + lift;
    if ((player.act == ACT_SKATE && k->anim == ANIM_SKATEBOARD) || (player.act == ACT_RACE && k->anim == ANIM_RACING_CAR) ||
        sails || (player.act == ACT_FLY && k->anim == ANIM_CLOUD)) {
        w->ride = sails ? ACT_SAIL : player.act;
        w->air = 0;
        if (w->ride == ACT_SAIL) w->state = LEAVES_LAND;       // a boat doesn't hop and doesn't turn round (astern)
    } else {
        for (int i = 0; i < 5; i++) {
            if (PUT_AWAY[i].anim != k->anim) continue;
            w->puts = PUT_AWAY[i].n;
            memcpy(w->put, PUT_AWAY[i].frames, 6);
        }
        if (k->anim == ANIM_COUNTING) {
            w->air = 0;                // he comes down before he does it
            if (abacus_stows(player.key, 0) >= 0) {            // his hands may be empty already
                w->stows = player.key;
                while (abacus_stows(w->stows, w->puts++) >= 0) {}
            }
        }
    }
}
static inline float hop_air(void) { return show->land.hops ? .30f : show->land.air > 0 ? .10f : .20f; }
static inline float hop_time(void) { return show->land.t - show->land.puts / 30.0f + (show->land.air > 0 ? CROUCH : 0); }
static void land_step(float d) {
    Land* w = &show->land;
    const struct Times* T = moments();
    w->t += d;
    if (w->from > 0) {
        w->back += d;
        player.z = mixf(w->from, LANE_Z, ease((w->back - CROUCH) / BACK_TO_LANE));
        if (w->back >= CROUCH + BACK_TO_LANE) w->from = 0;
    }
    switch (w->state) {
    case OUT:
        if (show->dir > 0 && show->corner.state == GONE_OFF && show->live && show->u >= T->enter && show->gone >= .10f) {
            if (w->ride == ACT_SAIL && voyage_sails()) {       // the sea is still there, and he comes as he went
                resume();
                break;
            }
            player_held = 0;
            player_place(show->cam - T->half - 13);
            w->state = ENTERS;
            w->t = 0;
            show->hold = 1;
            show->stand = show->cam;
            show->thud = -1;
        }
        break;
    case ENTERS:
        if (show->thud < 0 && player_x(world_now()) - show->cam > 6 - T->half) show->thud = 0;
        if (w->t > 1.3f) w->state = LIVES;
        break;
    case JUMPS:
        if (hop_time() < CROUCH + hop_air() + TOUCH_DOWN) break;
        w->x += w->hops;
        w->hops = 0;
        if (w->stay) resume();
        else {
            w->state = w->inside > 0 ? RUNS_OUT : LEAVES_LAND;
            w->t = w->walked = 0;
        }
        break;
    case RUNS_OUT:                     // towards us, out of the door
        w->v = STROLL * fminf(7, 4 + 16 * w->t);
        w->walked += w->v * d;
        w->inside -= w->v * d;
        player.deep -= w->v * d;
        if (w->inside <= 0) {
            w->state = LEAVES_LAND;
            w->walked = 0;
        }
        break;
    case LEAVES_LAND:
        w->v = STROLL * fminf(7, (w->ride == ACT_SAIL ? 0 : 4) + 16 * w->t);
        w->walked += w->v * d;
        w->x -= w->v * d;
        if (w->x < -beyond() - (on_ride(w->ride) ? 5 : 0)) w->state = OUT;
        break;
    case BACKS_OUT:
        w->v = STROLL * clampf(16 * w->t - 1, -1, 7);
        w->walked += w->v * d;
        w->x -= w->v * d;
        if (w->x < -beyond()) w->state = OUT;
        break;
    case TURNS_BACK:                   // called again on his way out: he brakes, turns on a small hop and is off to the right
        w->x -= w->v * d * fmaxf(0, 1 - w->t / .1f);
        if (w->t >= .267f) resume();
        break;
    }
    if (w->state == OUT && !show->left_land && w->t > 0 && w->walked > 0) {
        show->left_land = 1;
        show->gone = 0;
        w->walked = 0;
    }
    if (show->thud >= 0) show->thud += d;
}
// What the renderer has to know about him.
static void land_draw(void) {
    const Land* w = &show->land;
    const Key* k = 0;
    change.him = 1;
    change.him_x = w->x;
    change.him_z = w->from > 0 ? player.z : 0;
    change.him_up = change.him_turn = 0;
    switch (w->state) {
    case OUT: change.him = -1; return;
    case ENTERS:
    case LIVES: change.him = 0; return;
    case JUMPS: {
        const int i = (int)(w->t * 30 + .01f);
        if (i < w->puts) {
            change.him_anim = w->anim;
            if (w->stows < 0) change.him_frame = w->put[i];
            else {
                change.him_key = abacus_stows(w->stows, i > 0 ? i - 1 : 0);        // the first picture is a thirtieth later
                change.him_frame = KEYS[change.him_key].frame;
            }
            change.him_mirrored = w->mirrored;
            change.him_turn = w->turn;
            return;
        }
        const float a = hop_time(), air = hop_air(), b = clampf((a - CROUCH) / air, 0, 1), height = w->air > 0 ? 0 : moments()->up;
        change.him_x += w->hops * b;
        if (w->ride >= 0) {
            k = loop_key_after(w->ride, w->t * 1000);
            change.him_up = 4 * height * b * (1 - b);
            change.him_mirrored = b > .5f;
            change.him_turn = mixf(w->turn, -FRAME_SIDE[ANIM_FRAMES[k->anim] + k->frame] * .01f, ease(b));
            break;
        }
        change.him_anim = ANIM_JUMPING;
        change.him_mirrored = b > .5f;
        float up;
        if (w->air > 0) {
            change.him_frame = b < 1 ? 8 : 9;
            change.him_mirrored = 1;
            change.him_turn = mixf(w->turn, 0, b);
            up = w->air * (1 - b * b);
        } else {
            change.him_frame = hop(a, air, height, &up);
            change.him_turn = mixf(w->turn, 0, ease(a / .1f));
        }
        change.him_up = up - drawn_up(change.him_frame);
        return;
    }
    case LEAVES_LAND:
        k = loop_key_far(w->ride >= 0 ? w->ride : ACT_WALK, w->walked);
        change.him_mirrored = 1;
        change.him_turn = -FRAME_SIDE[ANIM_FRAMES[k->anim] + k->frame] * .01f * (w->ride >= 0 ? 1 : ease(w->t / .1f));
        if (w->ride == ACT_SAIL) {
            k = player.act == ACT_HAIL ? voyage_drifts(w->t * 1000) : loop_key_after(ACT_SAIL, w->t * 1000);
            change.him_mirrored = w->mirrored;
            change.him_turn = w->turn;
        }
        break;
    case RUNS_OUT:
        k = walk_key(0, w->walked);
        change.him_mirrored = k->flags & KEY_MIRRORED;
        break;
    case BACKS_OUT:
        k = loop_key_far(ACT_WALK, -w->walked);
        change.him_mirrored = 0;
        change.him_turn = FRAME_SIDE[ANIM_FRAMES[k->anim] + k->frame] * .01f;
        break;
    case TURNS_BACK: {
        const float b = clampf((w->t - CROUCH) / .166f, 0, 1);
        change.him_anim = ANIM_JUMPING;
        change.him_frame = w->t < CROUCH ? 1 : b < .3f ? 3 : b < .75f ? 4 : b < 1 ? 8 : 10;
        change.him_mirrored = b < .5f;
        change.him_up = 4 * 2.4f * b * (1 - b) - drawn_up(change.him_frame);
        return;
    }
    }
    change.him_anim = k->anim;
    change.him_frame = k->frame;
}

// ---- The clock

static void turn_round(void) {
    Corner* c = &show->corner;
    Land* w = &show->land;
    if (show->dir > 0) {
        if (c->state == SITS || c->state == SETTLES || (c->state == COMES && fabsf(c->x - show->m.him.home) < 14 * show->m.him.cell)) {
            c->state = HOPS;
            c->t = 0;
            c->stay = 0;
            c->x0 = c->x;
        } else if (c->state == COMES) {
            c->state = TURNS;
            c->t = 0;
            c->next = RUNS;
        } else if (c->state == TURNS) c->next = RUNS;
        else if (c->state == HOPS) c->stay = 0;
        else if (w->state == JUMPS) w->stay = 1;
        else if (w->state == BACKS_OUT || w->state == RUNS_OUT || (w->state == LEAVES_LAND && w->ride == ACT_SAIL)) resume();
        else if (w->state == LEAVES_LAND) {
            w->state = TURNS_BACK;
            w->t = 0;
        }
    } else {
        if (c->state == HOPS) c->stay = 1;
        else if (c->state == RUNS && !c->large) {      // as large as that he goes out first
            c->state = TURNS;
            c->t = 0;
            c->next = COMES;
        } else if (c->state == TURNS) c->next = COMES;
        else if (w->state == JUMPS) w->stay = 0;
        else if (w->state == ENTERS || w->state == LIVES || w->state == TURNS_BACK) leave_land();
    }
}
// Seconds until the last of the ground may go: what he still has to do before
// he runs, and the run.
static float time_on_land(void) {
    const Land* w = &show->land;
    const float D = fmaxf(0, w->x + w->hops + beyond()) + w->inside, top = 7, a = 16;
    float t = 0, v = 4;
    if (w->state == JUMPS) t = fmaxf(0, CROUCH + hop_air() + TOUCH_DOWN - hop_time());
    else v = fminf(top, (w->ride == ACT_SAIL || w->state == BACKS_OUT ? 0 : 4) + a * w->t);
    const float A = (top - v) / a, reached = STROLL * (v * A + a * A * A / 2);
    return t + (D > reached ? A + (D - reached) / (STROLL * top) : (sqrtf(v * v + 2 * a * D / STROLL) - v) / a);
}
// He has gone from a place away from home, or from the middle of his way there or back, and won't be there
// when he comes back: home is what rises then.
static int left_a_place(void) {
    const Land* w = &show->land;
    int away = 0;
    for (int i = 0; i < stage_count; i++) away |= stages[i].place != PLACE_HOME;
    return show->live && w->state == OUT && away && !track_walks() && !(w->ride == ACT_SAIL && voyage_sails());
}
static void clock_step(float d) {
    const struct Times* T = moments();
    const int w = show->land.state;
    float goal = left_a_place() ? -2.6f : 1, need = 0;       // called back: first the rest of that place goes
    if (show->dir < 0) {
        goal = -1.12f;
        if (w == JUMPS || w == RUNS_OUT || w == LEAVES_LAND || w == BACKS_OUT || w == TURNS_BACK) {      // the land goes evenly, just so fast that the last of it goes with him
            need = T->land + WAVE_DUR * .97f;
            need = fmaxf(need, T->shut);
            goal = -clampf((show->u - need) / fmaxf(time_on_land(), .034f), 0, 2.6f);
            if (show->land.x > -T->half - 4) need = fmaxf(need, T->land + fmaxf(0, show->land.x - WAVE_X) / WAVE_SPEED + WAVE_DUR * .97f);
        }
    }
    show->v += clampf(goal - show->v, -12.5f * d, 12.5f * d);
    if (show->u <= 0 && show->dir > 0 && show->v < 1) show->v = 1;
    if (show->u >= T->end && show->dir < 0 && show->v > -1) show->v = -1;
    float u = show->u + show->v * d;
    if (need > 0 && u < need) {
        u = fmaxf(fminf(show->u, need), u);
        if (show->u <= need + .01f) show->v = fmaxf(show->v, -1.1f);
    }
    show->u = clampf(u, 0, T->end);
    if (show->u <= 0 || show->u >= T->end) show->v = 0;
}
static void world_starts(void) {
    if (show->live) return;
    show->live = 1;
    player_held = 1;                   // he isn't there yet
    world_run(0);
    show->cam = home_camera();
    player_home(show->cam);
    show->hold = 1;
    show->land.state = OUT;
}
static void camera_step(float d) {
    const int w = show->land.state;
    const float was = show->cam;
    if (w == ENTERS || w == LIVES) {
        const float cam = world_cam(), h = 7, e = show->hold ? cam - show->stand : 9;
        show->cam = !show->hold || e > h ? cam : e < -h ? show->stand : show->stand + (e + h) * (e + h) / (4 * h);
        if (show->hold && e > h) show->hold = 0;
        show->cam_speed = (show->cam - was) / d;
    } else if (w != OUT) {             // it comes to rest. From his boat it runs ahead, which sails on, or only just gets to the quay
        if (!(astern() && player.act == ACT_SAIL)) show->brake += d;
        show->cam += (show->cam_speed * (1 - clampf(show->brake / .3f, 0, 1)) + (astern() ? show->land.v : 0)) * d;
    }
}
static void step(float d) {
    clock_step(d);
    home_step(d);
    corner_step(d);
    land_step(d);
    if (show->live) {
        world_run(d * 1000 * (show->land.state == ENTERS ? 1 + 3.5f * (1 - clampf(show->land.t / 1.3f, 0, 1)) : 1));
        camera_step(d);
    }
}

// ---- One picture of it

// What the world would write, while its window is as at rest.
static void read(void) {
    glass_at_rest();
    if (show->land.state != LIVES && show->land.state != ENTERS && show->land.state != JUMPS) {
        pic.nearness = 5;
    }
    words_written(show->w);
    home_read();
}
static int arrived(void) {
    return show->dir > 0 && show->u >= moments()->end && show->land.state == LIVES && !show->hold && (show->thud < 0 || show->thud >= .7f);
}
// How much of the panel is not as it was.
static inline int min_int(int a, int b) { return a < b ? a : b; }
static inline int max_int(int a, int b) { return a > b ? a : b; }
static void look_around(int was_whole) {
    int now[4] = {glass.w, glass.h, 0, 0}, *was = show->seen;
    if (!change.whole) return;
    parts_extent(now);
    if (change.world) {
        now[0] = min_int(now[0], glass.left + glass.dx);
        now[1] = min_int(now[1], glass.top + glass.dy);
        now[2] = max_int(now[2], glass.right + glass.dx);
        now[3] = max_int(now[3], glass.bottom + glass.dy);
    }
    const int everything = !was_whole || !was[2] || show->seen_bg != change.bg;
    show->seen_bg = change.bg;
    for (int i = 0; i < 4; i++) {
        const int end = i & 1 ? glass.h : glass.w, first = i < 2;
        now[i] = first ? max_int(now[i], 0) & ~1 : min_int((now[i] + 1) & ~1, end);
        change.window[i] = everything ? (first ? 0 : end) : first ? min_int(now[i], was[i]) : max_int(now[i], was[i]);
        was[i] = now[i];
    }
}
static void draw(float u, float dt) {
    const struct Times* T = moments();
    change.world = show->live && u > T->sky.a;
    const int was_whole = change.whole;
    change.whole = !(show->live && u >= T->bars_home && home_bars_rest());
    change.own_words = change.world && u >= T->own_words && home_words_rest();
    change.bg = color_of(mix_rgb(show->m.bg, 0, over_span(u, GROUND)));
    change.wave = WAVE;
    change.wave_s = u - T->land;
    change.held = 1;
    change.cam_x = show->cam;
    change.wave_x = show->cam + WAVE_X;
    change.orb = 1 - over_span(u, T->orb);
    change.thud_s = show->thud;
    change.thud_x = show->cam + 4 - T->half;
    home_pose(u);
    if (change.world) {
        home_window();
        land_draw();
        world_picture();
    } else {
        change.rise = change.him = 0;
        change.wave_s = 99;            // the blocks as they will be
        glass_at_rest();
        if (left_a_place()) {
            show->live = 0;
            if (show->dir > 0) show->v = 0;
        }
        if (show->dir > 0) world_starts();
        world_no_picture(show->live && show->dir > 0 && show->ms > 40 ? (int)(row_count * fminf(dt, WARM_UP) / WARM_UP) + 1 : 0);
    }
    if (change.whole || bars_due()) bars_draw(change.whole ? 8 : MAX_PIECES);
    if (!change.whole) {                             // from here on the background has the bars, and the world its word
        parts_clear();
        if (show->word[0]) words_keep(show->word, fmodf(show->star_ms + show->ms, 1560));
        if (was_whole) words_init();
    }
    corner_draw();
    look_around(was_whole);
}

// ---- Its two ends

static void begin(int from_world) {
    const VgMeters* m = &show->m;
    Corner* c = &show->corner;
    show->thud = -1;
    show->land.ride = -1;
    home_begin(from_world);
    if (from_world) {
        show->live = 1;
        show->land.state = LIVES;
        c->state = GONE_OFF;
        show->left_land = 1;
        show->cam = pic.cam_x;
        show->cam_speed = follow.cam_speed;
        return;
    }
    c->state = m->him.here == 1 ? SITS : m->him.here ? RUNS : GONE_OFF;
    c->x = m->him.here == 2 ? m->him.x : m->him.home;
    if (!m->him.here && m->big.bits) c->state = LOOKS_IN;
    if (m->him.here == 2 && m->him.large_cell) {
        c->large = m->him.large_cell;
        c->low = m->him.large_feet;
    } else if (m->him.here == 2 && !m->him.left) {             // on his way in: he turns first
        c->state = TURNS;
        c->next = RUNS;
        c->v = STROLL;
    }
    if (m->him.here == 1 && m->him.up) {                       // in the middle of a jump: he comes down from it
        c->state = HOPS;
        c->x0 = c->x;
        c->t = CROUCH + .30f * (.5f + .5f * sqrtf(1 - fminf(1, m->him.up / moments()->hop)));
    }
    show->gone = 9;
    change.whole = 1;
}
static int at_meters(void) { return show->u <= 0 && show->corner.state == SITS && home_rests(0); }

const struct HomeScreen CORNER_HOME = {begin, turn_round, step, read, draw, arrived, at_meters, CORNER_END};
