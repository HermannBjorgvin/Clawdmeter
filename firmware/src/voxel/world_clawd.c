// Clawd himself: where he stands, how high he leaps and the light he is in. What
// he looks like there is in world_body.c.
#include "world_shapes.h"
#include <string.h>

Body* him;
// What he has with him and is no part of his drawing (HOLDS): a thing, and a bead that has come off it. 0: he hasn't
static Body *thing, *bead;
static int bead_before;                // it is before him, not behind him

int clawd_lowest(int anim, int frame) {
    const int f = ANIM_FRAMES[anim] + frame;
    int low = 0;
    for (int i = FRAME_RUNS[f][0]; i < (int)FRAME_RUNS[f][1]; i++) if (CLAWD_RUNS[i].row + 1 > low) low = CLAWD_RUNS[i].row + 1;
    return low;
}
// How high he is in this column of the drawing, in cells over the ground.
int clawd_top(int anim, int frame, int column) {
    const int f = ANIM_FRAMES[anim] + frame;
    int top = 37;
    for (int i = FRAME_RUNS[f][0]; i < (int)FRAME_RUNS[f][1]; i++) if (CLAWD_RUNS[i].from <= column && column < CLAWD_RUNS[i].to && CLAWD_RUNS[i].row < top) top = CLAWD_RUNS[i].row;
    return 37 - top;
}
int vg_anim(const char* name) {
    for (int i = 0; i < N_ANIMS; i++) if (!strcmp(ANIM_NAMES[i], name)) return i;
    return -1;
}
int clawd_airborne(int anim, int frame) { return clawd_lowest(anim, frame) < 34; }

// He leaps when he has been answered, wherever he is by then. Close to the glass
// only as high as there is room over him, and under the clock. Of all its drawings
// the one that fits worst says how high.
static float leap(float feet, float q) {
    float most = 1;
    if (!calling() || player.seg != SEG_OUT || pic.anim != ANIM_JUMPING_HAPPY) return 1;
    for (int f = ANIM_FRAMES[pic.anim]; f < ANIM_FRAMES[pic.anim + 1]; f++) {
        const int rise = 37 - clawd_lowest(pic.anim, f - ANIM_FRAMES[pic.anim]);
        if (rise <= 0) continue;
        for (int i = FRAME_RUNS[f][0]; i < (int)FRAME_RUNS[f][1]; i++) {
            const Run* r = &CLAWD_RUNS[i];
            const int out = r->to - 27 > 27 - r->from ? r->to - 27 : 27 - r->from;
            float top = glass.top;
            if (layout.round) {        // there the glass is only so wide
                const float radius = layout.hole, wide = out * q;
                top = CENTER - (wide < radius ? sqrtf(radius * radius - wide * wide) : 0);
            }
            if (header_clear()) top = fmaxf(top, on_picture_y(layout.clock.y));       // and the clock stands there
            most = fminf(most, 1 - (top + 3 - (feet - (37 - r->row) * q)) / (rise * q));
        }
    }
    return fmaxf(most, 0);
}

// ---- The light he stands in: that of the place, but never so little of it that
// he is hard to find

// So much of his own orange stays, however dark it is: on his way, and where he
// waits for you when he is needed. In between it goes with the way.
#define HIS_OWN .84f
#define HIS_OWN_CALLED .97f
static float his_own(void) {
    const float home = 5, waits = 7, z = change.him <= 0 ? player_distance(pic.ms) : change.him_z > 0 ? change.him_z : LANE_Z;
    return HIS_OWN + (HIS_OWN_CALLED - HIS_OWN) * clampf((440 / z - home) / (waits - home), 0, 1);        // as pic.nearness, also while a change moves him
}
static void light_in(const Stage* s, float* rgb) {
    float lamp[3] = {0, 0, 0};
    place_light(s->place, rgb);
    if (PLACES[s->place].lit) PLACES[s->place].lit(s, pic.x + s->base, pic.z + pic.cam_z - LANE_Z - s->z, rgb);
    if (s->place == PLACE_HOME) lamp_light(pic.x + s->base, pic.z + pic.cam_z - LANE_Z, lamp);
    const float own = his_own(), grey = (rgb[0] + rgb[1] + rgb[2]) * (.35f / 3);         // he keeps his hue better than the grass does
    // By lamp light, as at noon, he is exactly as the artist painted him.
    for (int i = 0; i < 3; i++) rgb[i] = fminf(own + (1 - own) * (grey + .65f * rgb[i]) + .55f * lamp[i], 1);
}
void clawd_light(float* rgb) {
    const Stage* s = stage_top();
    light_in(s, rgb);
    if (track_walks() && beside.on && stage_count == 1) {      // from the light of his lap into that of the track
        float before[3];
        const float in = ease(track_line(pic.x + s->base, 0) * (1.0f / TRACK_REACHES));
        light_in(&stages[NEIGHBOUR], before);
        for (int i = 0; i < 3; i++) rgb[i] = before[i] + (rgb[i] - before[i]) * in;
        return;
    }
    const float u = ease((pic.ms - s->t0) * (1 / 700.0f));
    if (s->door) {                     // through a door: as far as he is in
        float before[3];
        const float in = ease((pic.z - way_in.z + 6) * (1 / 24.0f));
        light_in(s - 1, before);
        for (int i = 0; i < 3; i++) rgb[i] = before[i] + (rgb[i] - before[i]) * in;
    } else if (stage_count > 1 && u < 1) {    // the place he comes from still has some of him
        float before[3];
        light_in(s - 1, before);
        for (int i = 0; i < 3; i++) rgb[i] = before[i] + (rgb[i] - before[i]) * u;
    }
}
static void stands_in_light(void) {
    const Stage* s = stage_top();
    clawd_light(him->light);
    for (int i = 0; i < 3; i++) him->light[i] = 1 + (him->light[i] - 1) * him->solid;
    him->moon = s->place == PLACE_HOME || s->place == PLACE_SEA ? day.night * clampf((.96f - him->light[0]) * 7, 0, 1) * him->solid : 0;           // not by a lamp
}

// It is as large as he is and in his light, and wherever he is it is with him to the pixel: x cells to the right of
// where it stands beside him, and so many higher.
static Body* with_him(int drawing, int x, int up) {
    Body* b = drawing ? guest_next() : 0;
    if (!b) return 0;
    *b = *him;
    b->frame = ANIM_FRAMES[ANIM_ABACUS] + drawing - 1;
    b->thick = ANIM_THICK[ANIM_ABACUS];
    b->x += (b->mirrored ? -x : x) * b->q;
    b->feet -= up * b->q;
    b->shade = 0;
    body_read(b);
    if (clawd_lowest(ANIM_ABACUS, drawing - 1) - up == 37) {          // it stands there, too: one shadow lies under both
        him->shadow_from = fminf(him->shadow_from, b->shadow_from);
        him->shadow_to = fmaxf(him->shadow_to, b->shadow_to);
    }
    return b;
}
void clawd_pose(void) {
    const float q = pic.zoom, path = day.path_h * (change.on ? change.ground : 1);
    him->frame = ANIM_FRAMES[pic.anim] + pic.frame;
    him->mirrored = pic.mirrored;
    him->turn = pic.turn;
    him->q = q;
    him->x = CENTER + (pic.x - pic.cam_x) * q;
    him->ground = screen_y(path, q);
    him->feet = him->ground - (pic.lift + scenes_seat() + voyage_stands()) * q;
    him->feet += (1 - leap(him->feet, q)) * (37 - clawd_lowest(pic.anim, pic.frame)) * q;
    him->solid = change.on ? change.solid : 1;
    him->thick = 0;
    him->colors = change.him_colors ? change.him_colors : CLAWD_565;
    stands_in_light();
    him->shade = pic.afloat < .05f && pic.anim != ANIM_CLOUD ? (int)(18 * him->solid + .5f) : 0;         // none on the water, and none under his cloud
    body_read(him);
    body_hides(him);
    const Holds* with = abacus_with_him();
    thing = with ? with_him(with->thing, with->x, with->up) : 0;
    bead = with ? with_him(with->bead, with->bead_x, with->bead_up) : 0;
    bead_before = with && with->before;
}
static inline void draw_guest(const Body* b) { if (b) body_draw(b, guest_number(b)); }
void clawd_draw(void) {
    shape_special(SHAPE_WORDS, glass.top, glass.bottom, 0);
    if (change.him < 0 || night.stage == NIGHT_INSIDE) return;
    body_shadow_behind(him);
    draw_guest(thing);
    if (!bead_before) draw_guest(bead);
    body_draw(him, 0);
    if (bead_before) draw_guest(bead);
}
void clawd_shadow_before(void) { if (change.him >= 0 && night.stage != NIGHT_INSIDE) body_shadow_before(him); }
