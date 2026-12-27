// The sea and what his ship does to it. As in the official drawing the crests
// stand still in the water and the ship runs through them: they break along the
// hull at the speed it makes, and every third is a large one, which lifts it and
// throws spray off the bow. Around the hull they are small cubes, further out
// ridges of blocks; behind the bow the water opens in a V, and behind the stern
// it stays white for a while.
//
// Nothing here is switched on and off: all of it is a function of where the
// water is and how far the ship has come. Only the spray remembers when it
// flew up.
#include "world_places.h"
#include "world_shapes.h"

// Along the ship, from its middle. The hull is 35 cells long.
#define BOW 18.0f
#define STERN (-17.0f)

// The water in the light of the hour, and what is seen on it of the sky. Of that:
// its top and its front in a trough, what a crest has more, and foam.
static struct { float light[3], sky[3], trough[6], more[6], foam[6]; } water;
static Gleam gleams[3];
static int gleam_count;
static float camera_x;                 // in the sea's own cells
static struct { float from, to; } shines_on[128];      // by row, 4 cells deep: beyond these no path of light is on it
#define PATH_HALF(far) (6 + .10f * (far))              // wide, that far from the camera
static struct { float x, size; int dir, base; } ship;   // x in the sea's own cells, base more than the world's; dir: 1 it sails to the right

// ---- The water

#define CREST 16                       // cells from one crest to the next
#define SET 3                          // the first of so many is a large one
static inline float crest_x(int i) { return i * CREST + 8 + 4 * (rand01(i, 0, 60) - .5f); }
static inline float crest_size(int i) { return wrap_int(i, SET) ? .5f + .2f * rand01(i, 1, 60) : 1; }
// How high the water stands here because of them, 0 to 1.
static float crest(float x) {
    const int i = floor_int(x * (1.0f / CREST));
    const float d = (x - crest_x(i)) * (1 / 6.0f), h = 1 - d * d;
    return h <= 0 ? 0 : h * crest_size(i);
}
#define SWELL_1 4600.0f                // ms from one wave to the next
#define SWELL_2 3500.0f
static float run_on[2];                // what they had run when the clocks were turned back, in waves: a swell doesn't jump
float sea_swell(float x, float z) {
    return 2.5f * sine(x * (1 / 62.0f) - pic.ms * (1 / SWELL_1) - run_on[0]) + 1.7f * sine(z * (1 / 54.0f) + x * (1 / 120.0f) + pic.ms * (1 / SWELL_2) + run_on[1]);
}
// Steps of one cell, with a short way between them.
static inline float stepped(float v) {
    const int n = floor_int(v);
    return n + ease((v - n - .3f) * (1 / .4f));
}
// The hull calms the water it lies in; dx: from the middle of the ship.
static inline float calm(float dx, float z) {
    const float a = fabsf(dx) - 16, b = fabsf(z) - 8, d = fmaxf(a, b);
    return (d < 26 ? .42f + .58f * ease(d * (1 / 26.0f)) : 1) * (z < -6 ? 1 - .6f * ease((-6 - z) * (1 / 26.0f)) : 1);
}
// What the ship does to it: how much higher it stands, and how white it is.
static inline void wake(float x, float z, float dx, float grain, float* up, float* foam) {
    const float a = fabsf(z), chance = grain + .5f;
    if (a < 28) *up += 1.3f * crest(x + .3f * a) * (1 - ease((a - 6) * (1 / 22.0f))) * (1 - ease((fabsf(dx) - 30) * (1 / 30.0f)));
    const float behind = BOW + 3 - dx;
    if (behind > 0) {                  // the V: it leaves the bow and gets wider and lower
        const float d = (a - 5 - .40f * behind) * (1 / 3.4f), left = 1 - behind * (1 / 90.0f);
        if (d * d < 1 && left > 0) {
            const float k = (1 - d * d) * left;
            *up += (z < 0 ? 1.1f : 2.2f) * k;           // never so high that he is behind it
            *foam += k * k * (1.5f - 1.3f * chance);
        }
    }
    const float after = STERN + 2 - dx;
    if (after > 0 && a < 8) {
        const float left = 1 - after * (1 / 60.0f) - .85f * chance;
        if (left > 0) *foam += left * 1.5f * ease(after * .2f);
    }
}
// Under the moon, and under a low sun, a path of light comes towards him: it is
// wider the nearer it is, lies on the wave tops and is never still.
static inline void shine(float x, float far, float high, float own, float* c) {
    const float from = x - camera_x, half = PATH_HALF(far);
    for (const Gleam* g = gleams; g < gleams + gleam_count; g++) {
        const float off = from - g->slope * far;
        if (off >= half || off <= -half || far > g->from) continue;
        const float d = off / half, there = (1 - d * d) * (.75f + 1.1f * high) - .72f;
        if (there <= -.42f) continue;
        const float much = clampf((there + .42f * sine(pic.ms * (.00030f + .00025f * own) + own * 7)) * 1.7f, 0, 1) * g->much;
        for (int i = 0; i < 3; i++) c[i] += (.84f * g->rgb[i] - c[i]) * much;
    }
}
// So far out it is, x in its own cells.
static inline float off_shore(const Stage* s, float x, float z) { return beside.on ? fabsf(x - s->base - beside_line(z)) : NEVER; }
void sea_ground(const Stage* s, float x, float z, int ix, int iz, Look* k) {
    const float grain = grain_at(ix, iz);
    const float dx = (x - ship.x) * ship.dir;
    const float out = off_shore(s, x, z), swell = sea_swell(x, z) * 1.5f * calm(dx, z) * (out < 56 ? .2f + .8f * ease(out * (1 / 56.0f)) : 1), v = (swell + grain) * .5f + .5f;
    const int n = floor_int(v);        // in steps of two cells, with a short way between them
    float up = 0, foam = swell > 3.3f ? clampf((swell - 3.3f - 1.9f * rand01(ix, iz, 61)) * .9f, 0, 1) : 0;      // where the swell is highest it breaks
    if (ship.size > 0 && dx < BOW + 16 && dx > -110 && z < 56) {
        wake(x, z, dx, grain, &up, &foam);
        up *= ship.size;
        foam = clampf(foam * ship.size, 0, 1);
    }
    k->h = -1.0f + 2 * (n + ease((v - n - .36f) * (1 / .28f))) + up;
    float light = clampf((swell + .6f * up + grain * .8f + 4.2f) * (1 / 8.4f), 0, 1);
    light *= light;
    float c[6];
    for (int i = 0; i < 6; i++) c[i] = water.trough[i] + water.more[i] * light;
    if (foam > 0) for (int i = 0; i < 6; i++) c[i] += (water.foam[i] - c[i]) * foam;
    if (x > shines_on[iz & 127].from && x < shines_on[iz & 127].to) shine(x, z + LANE_Z + s->z - pic.cam_z, light, grain + .5f, c);
    k->r = c[0];
    k->g = c[1];
    k->b = c[2];
    k->side_r = c[3];
    k->side_g = c[4];
    k->side_b = c[5];
}

// Isles, and nothing else: the one light he sees out there is that of the quay he
// makes for (world_port.c). Each time he puts to sea elsewhere before one of them.
int sea_arrival(int visit) { return visit / 2 * 7280 + visit % 2 * 2912; }
void sea_props(const Stage* s, float cx, float t) {
    ALONG(i, cx, 130, 520) if (off_shore(s, i * 520 + 250, 140) > 60) prop_put_scaled(PROP_ISLE, i * 520 + 250, 140, -1, 1.3f, 1.7f);
    const float x = around(s->arrival + 120 + t * 6, cx, 700), up = fminf(sine(t / 7.0f), off_shore(s, x, 52) * (1 / 40.0f) - 1.3f);        // no whale swims onto the land
    voyage_boat(s->base);
    if (up > -.3f) prop_put(PROP_WHALE0 + flap() * (up > .3f), x, 52, -19 + 17 * ease((up + .3f) * 1.6f), 1);
}

// ---- The ship in it

// By night the light of the quay he makes for has a path on the water as well.
static void beacon(const Stage* sea) {
    const Stage* home = stage_of(PLACE_HOME);
    float x, z;
    if (!home || !port_light(&x, &z)) return;
    const float off = on_this_lap(x, pic.cam_x + home->base) - home->base - pic.cam_x, far = z + LANE_Z + sea->z - pic.cam_z;
    const float there = day.night * (1 - ease((fabsf(off) - 130) * (1 / 60.0f)));
    if (there > .02f) gleams[gleam_count++] = (Gleam){off / far, far, .8f * there, {255, 214, 120}};
}
void sea_prepare(void) {
    const Stage* sea = stage_of(PLACE_SEA);
    const int base = sea ? sea->base : 0;
    static const uint8_t TROUGH[6] = {24, 92, 150, 22, 84, 142}, MORE[6] = {66, 104, 82, 26, 48, 44}, FOAM[6] = {232, 243, 250, 176, 214, 244};
    // By day it keeps its blue, also in a low sun. As it gets dark it has no more light than the land,
    // and the evening is seen on it.
    const float dark = clampf((.97f - (day.tint[0] + day.tint[1] + day.tint[2]) * (1 / 3.0f)) * 6, 0, 1);
    for (int i = 0; i < 6; i++) {
        const int c = i % 3;
        const float hour = 1 + (day.tint[c] - 1) * (.15f + .85f * dark), sky = (i < 3 ? .40f : .15f) * dark * (1 - .9f * day.clear);
        if (i < 3) {
            water.light[c] = hour * (1 - .8f * sky);
            water.sky[c] = day.fog[c] * sky;
        }
        water.trough[i] = TROUGH[i] * hour * (1 - .8f * sky) + day.fog[c] * sky;
        water.more[i] = MORE[i] * hour * (1 - .4f * sky) + day.fog[c] * .3f * sky;
        water.foam[i] = FOAM[i] * hour;
    }
    gleam_count = 0;
    camera_x = pic.cam_x + base;
    if (sea) {
        gleam_count = sky_gleams(gleams);
        beacon(sea);
        for (int k = 0; k < row_count; k++) {
            const float z = rows[k].z - sea->z + rows[k].size * .5f - LANE_Z, far = rows[k].z + rows[k].size * .5f - pic.cam_z;
            float from = NEVER, to = -NEVER;
            for (int i = 0; i < gleam_count; i++) {
                from = fminf(from, camera_x + gleams[i].slope * far - PATH_HALF(far));
                to = fmaxf(to, camera_x + gleams[i].slope * far + PATH_HALF(far));
            }
            shines_on[floor_int(z * .25f) & 127].from = from;
            shines_on[floor_int(z * .25f) & 127].to = to;
        }
    }
    ship.base = base;
    ship.dir = pic.mirrored ? -1 : 1;
    ship.x = pic.x + base + .5f * ship.dir;
    ship.size = pic.afloat;
    if (pic.afloat <= 0) return;
    float sum = 0;
    for (int i = -2; i <= 2; i++) sum += .63f * sea_swell(pic.x + base + i * 7, -2);
    // It rides the swell, and every set of crests lifts it once.
    const float up = sum / 5 - 4.4f + .55f * sine((ship.x - 8) * (1.0f / (CREST * SET)) + .25f);
    pic.lift = up * pic.afloat + pic.lift * (1 - pic.afloat);
}
static int lit(float r, float g, float b) {
    return rgb565(fminf(r * water.light[0] + water.sky[0], 255), fminf(g * water.light[1] + water.sky[1], 255), fminf(b * water.light[2] + water.sky[2], 255));
}
int sea_colour(void) { return lit(26, 96, 152); }
// The water holds the ship: never lower than the edge of its hull, which is
// rounder at both ends, so there the water stands higher. And never so high that
// it hides it: beside it and behind it it may rise only little by little.
void sea_hold(Block* b, float x, float z, int other) {
    const float ax = fabsf(x - pic.x), dz = pic.z + pic.cam_z - z;
    if (!(dz > -30 && dz < 14) || block_kind(b) == K_DECK) return;
    const float ends = dz < 5 ? ease((ax - 10) * (1 / 5.0f)) : 0;
    const float out = fmaxf((ax - 25) * .32f, 0) + fmaxf((ax - 34) * .45f, 0) + fmaxf((dz - 6) * .16f, 0) + fmaxf((-3 - dz) * .5f, 0), k = clampf(pic.afloat * 2.6f, 0, 1);
    const float lowest = pic.lift + (4.05f + 1.1f * ends) * k - 2 * out, highest = pic.lift + 4.3f + 1.4f * ends + out;
    if (other && b->h < lowest + 3 && k > .5f && block_kind(b) != K_WET) {        // the last of the sea goes when he has landed
        b->r = to_byte((36 + (b->h > lowest ? 10 : 0)) * water.light[0] + water.sky[0]);
        b->g = to_byte(112 * water.light[1] + water.sky[1]);
        b->b = to_byte(182 * water.light[2] + water.sky[2]);
        const uint16_t side = lit(26, 96, 156);
        b->side = (uint16_t)(side << 8 | side >> 8);           // that is kept as it is, not as the panel takes it
        b->kind &= 0xf0;
    }
    if (b->h < lowest) b->h = lowest;
    if (b->h > highest && b->h < 8) b->h = highest;
}

// ---- Along the hull, in cubes

// How high the water stands against it, over the lowest it ever is.
static float at_hull(float x, float dx) {
    const float ends = 1 - ease((fabsf(dx) - 16) * (1 / 7.0f)), bow = (dx - 17) * (1 / 6.0f), stern = (dx + 17) * (1 / 6.0f);
    float h = 2.6f * crest(x) * ends;
    if (bow * bow < 1) h += 2.6f * (1 - bow * bow);
    if (stern * stern < 1) h += 1.7f * (1 - stern * stern);
    return h;
}
#define CUBE 2                         // cells wide, and as deep
static void water_run(float x0, float x1, float top, float foot, float white, float far) {
    const float q1 = glass.focal / far, q0 = glass.focal / (far - CUBE), y = screen_y(top, q0), end = screen_y(foot, q0);
    const float a = screen_x(x0, q0), b = screen_x(x1, q0), cap = y + (end - y < q0 ? end - y : q0);
    shape_trapezoid(screen_y(top, q1), screen_x(x0, q1), screen_x(x1, q1), y, a, b, lit(138 + 110 * white, 188 + 62 * white, 236 + 18 * white), SHAPE_FILL);
    shape_rect(a, y, b, cap, lit(115 + 105 * white, 165 + 68 * white, 222 + 26 * white));
    if (end > cap) shape_rect(a, cap, b, end, lit(92, 145, 206));
}
static void along_hull(const Row* r, int k) {
    const int first = floor_int((ship.x - 26) / CUBE), last = floor_int((ship.x + 26) / CUBE);
    float run_x = 0, run_top = 0, run_foot = 0, run_white = 0;
    int length = 0;
    for (int i = first; i <= last + 1; i++) {
        const float x = i * CUBE + CUBE * .5f, h = i > last ? 0 : at_hull(x, (x - ship.x) * ship.dir) * ship.size;
        const int b = floor_int((x - ship.base) / r->size) - r->first;
        const float foot = b < 0 || b >= r->count || is_gone(row_blocks[k][b].h) ? 99 : row_blocks[k][b].h;
        const float top = pic.lift + (4 + stepped(h)) * clampf(pic.afloat * 2.6f, 0, 1), white = clampf(h - 1.9f, 0, 1);
        const int there = i <= last && top > foot + .15f;
        if (length && (!there || fabsf(top - run_top) > .01f || fabsf(foot - run_foot) > .01f || fabsf(white - run_white) > .01f)) {
            water_run(run_x, run_x + length * CUBE, run_top, run_foot, run_white, r->far_z);
            length = 0;
        }
        if (!there) continue;
        if (!length++) {
            run_x = i * CUBE - ship.base;
            run_top = top;
            run_foot = foot;
            run_white = white;
        }
    }
}

// ---- Spray

#define DROPS 9
static struct Burst { float t0, x, size; int seed; } bursts[4];     // x: the world's
static int next_burst, passed;         // passed: the last crest the bow has met
static float seen_afloat;

static void burst(float t, float x, float size) {
    struct Burst* b = &bursts[next_burst & 3];
    b->t0 = t;
    b->x = x;
    b->size = size;
    b->seed = next_burst++;
}
void sea_reset(void) {
    for (int i = 0; i < 4; i++) bursts[i].t0 = -NEVER;
    next_burst = 0;
    passed = INT32_MIN;
    seen_afloat = NEVER;
    run_on[0] = run_on[1] = 0;
}
void sea_younger(float by) {
    run_on[0] = fmodf(run_on[0] + by / SWELL_1, 1);
    run_on[1] = fmodf(run_on[1] + by / SWELL_2, 1);
    for (int i = 0; i < 4; i++) clock_back(&bursts[i].t0, by);
    clock_back(&seen_afloat, by);
}
void sea_shift(float by) {
    for (int i = 0; i < 4; i++) bursts[i].x -= by;
    passed = INT32_MIN;
}
void sea_tick(float t) {
    if (stage_top()->place != PLACE_SEA || t < ride.afloat + 250 || t > ride.ashore) {
        passed = INT32_MIN;
        return;
    }
    const float x = player_x(t);
    if (seen_afloat != ride.afloat) {  // it drops into the water
        seen_afloat = ride.afloat;
        burst(t, x + BOW - 2, 1);
        burst(t, x + STERN + 2, .8f);
    }
    const float bow = x + BOW + 2 + stage_top()->base;
    int i = floor_int(bow / CREST);
    if (bow < crest_x(i)) i--;
    if (passed != INT32_MIN && i > passed) burst(t, x + BOW, crest_size(i));
    passed = i;
}
static void spray(float far) {
    const float q1 = glass.focal / far, q0 = glass.focal / (far - 1);
    for (int n = 0; n < 4; n++) {
        const struct Burst* b = &bursts[n];
        const float s = (pic.ms - b->t0) * .001f;
        if (s < 0 || s > 1.1f) continue;
        const int drops = (int)(DROPS * b->size * b->size);
        for (int i = 0; i < drops; i++) {
            const float r0 = rand01(i, b->seed, 62), r1 = rand01(i, b->seed, 63), r2 = rand01(i, b->seed, 64), u = s - .10f * r2;
            if (u < 0) continue;
            const float x = b->x + (10 + 34 * r0) * u, h = pic.lift + 4.2f + (16 + 17 * r1) * b->size * u - 34 * u * u, size = 1.5f - .7f * r2;
            if (h < pic.lift + 2.5f) continue;
            const float y = screen_y(h, q0), a = screen_x(x, q0), e = a + size * q0, white = .55f + .45f * r1;
            shape_trapezoid(screen_y(h, q1) - .4f * size * q0, a + (a < CENTER ? .3f : -.3f) * q0, e + (a < CENTER ? .3f : -.3f) * q0, y, a, e, lit(252, 254, 255), SHAPE_FILL);
            shape_rect(a, y, e, y + size * q0, lit(150 + 82 * white, 196 + 48 * white, 236 + 14 * white));
        }
    }
}
// In front of the hull; k: the row there.
void sea_at_hull(int k) {
    if (pic.afloat <= .02f || change.him < 0) return;
    along_hull(&rows[k], k);
    spray(rows[k].far_z);
}
