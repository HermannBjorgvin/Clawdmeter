// High up: what he flies over on his cloud. Far below lies the land, small and
// in haze, and goes by slowly. Between that and him there is nothing but air,
// and in it hang white heaps of cloud, in blocks: round on top and underneath,
// where they are in the shade. A few small ones like his own come by, and wind.
#include "world_shapes.h"

// Soft hills of chance between 0 and 1, one a unit.
static float noise(float x, float z, int seed) {
    const int i = floor_int(x), j = floor_int(z);
    float u = x - i, w = z - j;
    u = u * u * (3 - 2 * u);
    w = w * w * (3 - 2 * w);
    return (rand01(i, j, seed) * (1 - u) + rand01(i + 1, j, seed) * u) * (1 - w) +
           (rand01(i, j + 1, seed) * (1 - u) + rand01(i + 1, j + 1, seed) * u) * w;
}

// ---- The land, far below. No blocks: it is painted right behind them.

#define HIGH 420.0f                    // so far below
#define FIELD 210.0f                   // one is as deep as that
#define FIELD_W 330                    // and about as wide as that
#define RIVERS 1700.0f                 // so far apart
static float river_x(int n, float z) { return n * RIVERS + 700 + 260 * sine(z / 1500 + n * .37f); }

// One field, or a piece of a river: from x0 to x1 at its far edge, x2 to x3 at the near one.
static void land_piece(const float* y, float x0, float x1, float x2, float x3, const float* c, const float* sky, float haze) {
    int out[3];
    for (int i = 0; i < 3; i++) out[i] = to_byte(c[i] * day.tint[i] * pic.sky * (1 - haze) + sky[i] * haze);
    shape_trapezoid(y[0], x0, x1 + 1, y[1] + 1, x2, x3 + 1, rgb565(out[0], out[1], out[2]), SHAPE_FILL);
}
void clouds_land(void) {
    static const float meadow[3] = {120, 169, 79}, wood[3] = {55, 112, 62}, corn[3] = {222, 196, 96}, earth[3] = {176, 132, 88}, water[3] = {96, 166, 204};
    const Stage* s = stage_of(PLACE_SKY);
    const float horizon = pic.horizon + (change.on ? change.rise : 0);
    if (!s || pic.sky < .01f || horizon >= glass.bottom - 1) return;
    const float cx = pic.cam_x + s->base, sky[3] = {day.fog[0] * pic.sky, day.fog[1] * pic.sky, day.fog[2] * pic.sky};
    shape_rect(glass.left, horizon, glass.right, glass.bottom, rgb565(sky[0], sky[1], sky[2]));
    const int first = floor_int(HIGH * glass.focal / (glass.bottom - horizon) / FIELD);
    for (int j = 20; j >= first && j > 0; j--) {
        const float z0 = j * FIELD, z1 = z0 + FIELD, q0 = glass.focal / z0, q1 = glass.focal / z1;
        const float y[2] = {horizon + HIGH * q1, horizon + HIGH * q0}, haze = clampf(.10f + (z0 - 1500) / 3000, 0, 1);
        const float half = (glass.right - glass.left) * .5f / q1 + FIELD_W;
        for (int i = floor_int((cx - half) / FIELD_W); i * FIELD_W < cx + half; i++) {
            const float x0 = (i + .7f * rand01(i, j, 82)) * FIELD_W - cx, x1 = (i + 1 + .7f * rand01(i + 1, j, 82)) * FIELD_W - cx, n = rand01(i, j, 81);
            const float* like = noise((x0 + cx) / 900, z0 / 700, 83) > .58f ? wood : n > .70f ? corn : n > .62f ? earth : meadow;
            const float light = .92f + .16f * rand01(i, j, 84), c[3] = {like[0] * light, like[1] * light, like[2] * light};
            land_piece(y, CENTER + x0 * q1, CENTER + x1 * q1, CENTER + x0 * q0, CENTER + x1 * q0, c, sky, haze);
        }
        for (int n = floor_int((cx - half) / RIVERS) - 1; n * RIVERS < cx + half; n++) {
            const float far = river_x(n, z1) - cx, near = river_x(n, z0) - cx;
            land_piece(y, CENTER + far * q1, CENTER + (far + 70) * q1, CENTER + near * q0, CENTER + (near + 70) * q0, water, sky, haze);
        }
    }
}

// ---- The heaps

// How far a ball of radius r reaches up over its middle, below 0 beside it.
static float ball(float dx, float dz, float r) {
    const float d2 = (dx * dx + dz * dz) / (r * r);
    return d2 >= 1 ? -1 : r * sqrtf(1 - d2);
}
// How tall the cloud is there; below 0: only air. There is one in most fields
// of a grid behind him, larger the further away: a large ball, smaller ones
// around it, and billows on all of that.
#define HEAPS_X 165
#define HEAPS_Z 100
#define HEAPS_FROM 70
static float heap(float x, float z) {
    float top = -1;
    const int i0 = floor_int(x / HEAPS_X - .5f), j0 = floor_int((z - HEAPS_FROM) / HEAPS_Z - .5f);
    for (int j = j0 < 0 ? 0 : j0; j <= j0 + 1; j++) {
        for (int i = i0; i <= i0 + 1; i++) {
            if (rand01(i, j, 91) > .8f) continue;
            const float r = 27 * (.75f + .6f * rand01(i, j, 94)) * (1 + .13f * j);
            const float dx = (x - (i + .25f + .5f * rand01(i, j, 92)) * HEAPS_X) * (rand01(i, j, 95) < .5f ? -1 : 1);
            const float dz = z - HEAPS_FROM - (j + .3f + .4f * rand01(i, j, 93)) * HEAPS_Z;
            if (fabsf(dx) > 1.9f * r || fabsf(dz) > 1.3f * r) continue;
            top = fmaxf(top, ball(dx, dz, r) * 1.25f);
            top = fmaxf(top, ball(dx - r * .75f, dz + r * .25f, r * .66f) * 1.25f);
            top = fmaxf(top, ball(dx + r * .85f, dz + r * .1f, r * .58f) * 1.1f);
            top = fmaxf(top, ball(dx - r * 1.35f, dz, r * .46f));
            top = fmaxf(top, ball(dx + r * 1.45f, dz + r * .2f, r * .40f));
            top = fmaxf(top, ball(dx - r * .2f, dz + r * .7f, r * .5f));
        }
    }
    if (top <= 0) return -1;
    return top + clampf(top / 12, 0, 1) * (4 - 7 * fabsf(2 * noise(x / 13, z / 13, 96) - 1));
}
void clouds_ground(const Stage* s, float x, float z, int ix, int iz, Look* k) {
    (void)s, (void)ix, (void)iz;
    const float top = heap(x, z);
    k->kind = K_CLOUD;
    k->h = NOTHING_THERE;
    if (top <= 0) return;
    const int up = 2 * floor_int(top / 2);
    k->h = CLOUDS_H + up;
    k->full = up + 3 + 2 * floor_int(fminf(top * .55f, 9) / 2 + .5f);
    // What it is to look like in the end. world_draw.c still puts the air in
    // front of it, and with all of that a white cloud would be too bright.
    const float haze = .52f * clampf((z - 90) / 280, 0, 1), light = distance_light(z + LANE_Z), glow = clampf(1 / fmaxf(light, .01f), 1, 2.9f);
    const float lit = clampf(top / 20, 0, 1), own[6] = {255, 252, 244, 214 + 50 * lit, 216 + 44 * lit, 232 + 18 * lit};
    float tint[3], c[6], most = 255;
    day_light(z, tint);
    for (int i = 0; i < 6; i++) {
        const float air = day.fog[i % 3] * pic.sky;
        c[i] = (own[i] * tint[i % 3] * (1 - haze) + air * haze - (1 - light) * air) / (light * glow);
        most = fmaxf(most, c[i]);
    }
    for (int i = 0; i < 6; i++) c[i] *= 255 / most;        // the furthest cannot get as bright as that: no other colour for it
    k->r = c[0];
    k->g = c[1];
    k->b = c[2];
    k->side_r = c[3];
    k->side_g = c[4];
    k->side_b = c[5];
    k->glow = glow - 1;
}

// ---- What comes by

void clouds_props(const Stage* s, float cx, float t) {
    const float arrival = s->arrival;
    static const struct {
        short step, half;              // one every so many cells; so far to either side one can be seen
        uint8_t wind, seed;            // cells a second against him
        uint8_t kinds[2];
        uint8_t loose;                 // how far off its place it may be
        short z, h;
        uint8_t higher;                // up to so many cells
        float scale;
    } layers[] = {
        {260, 100, 6, 7, {PROP_CLD, PROP_CLB}, 63, 60, 14, 7, 1.1f},
        {330, 70, 12, 5, {PROP_CLA, PROP_CLB}, 127, -24, -20, 3, 1},
        {58, 90, 46, 11, {PROP_WIND0, PROP_WIND1}, 31, 30, -8, 31, 1},
        {90, 60, 60, 12, {PROP_WIND1, PROP_WIND0}, 63, -10, -21, 9, 1},
    };
    const float blown = pic.ms * .001f;
    for (int n = 0; n < (int)(sizeof(layers) / sizeof(layers[0])); n++) {
        const float middle = cx + layers[n].wind * blown, half = layers[n].half * glass.wide;
        for (int i = floor_int((middle - half) / layers[n].step); i <= floor_int((middle + half) / layers[n].step) + 1; i++) {
            const uint32_t q = hash3(i, layers[n].seed, 34);
            prop_put_scaled(layers[n].kinds[q >> 5 & 1], i * layers[n].step + (int)(q & layers[n].loose) - blown * layers[n].wind, layers[n].z,
                            layers[n].h + (int)((q >> 8 & 31) * (layers[n].higher + 1)) / 32, 1, layers[n].scale);
        }
    }
    prop_put_scaled(PROP_BALLOON, around(arrival + 92 + t * 61, cx, 420), 176, 8 + 2 * sine(t / 6), 1.7f, 1.3f);
    prop_put(PROP_BIRDS0 + (((int)(pic.ms / 260)) & 1), around(arrival - 60 + t * 74, cx, 380), 60, 21 + 1.5f * sine(t / 3), 1);
}
