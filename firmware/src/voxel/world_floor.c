// The floor he stands on at the meters of a round glass: tiles of four by four
// of the world's own blocks, seen by the world's own camera, from the ring back
// to the horizon. So with a tap the land comes out of it block by block. The meters
// (ui_round.cpp) and the change (world_change_rings.c) both have it from here,
// a row at a time.
#include "world_internal.h"
#include <string.h>

#define TILE 16                        // cells
#define FAR_END 312                    // the lines have faded out there,
#define UNDER_WORD (LANE_Z - TILE / 2)  // in front of the tile he is on they are fainter: there stands the word
#define SOFT 16                        // and so many pixels before the edge of the world
#define WIDE .3f                       // a line, in cells: far away it is finer

// How much of a pixel a line covers, that is so wide and so far from its middle.
static inline float covers(float wide, float away) { return clampf(wide * .5f + .5f - away, 0, fminf(wide, 1)); }

// k of 255 parts of the colour over a pixel, rounded: the lines are faint, and a
// step too low in green alone would be seen (mix565 is for speed).
static inline uint16_t turned(uint16_t c) { return (uint16_t)(c << 8 | c >> 8); }
static inline uint16_t mixed(uint16_t is, uint32_t rgb, int k) {
    const int r = (is >> 11) * 256, g = (is >> 5 & 63) * 256, b = (is & 31) * 256;
    const int red = (rgb >> 16 & 255) * 31 / 255.0f * 256, green = (rgb >> 8 & 255) * 63 / 255.0f * 256, blue = (rgb & 255) * 31 / 255.0f * 256;
    return (uint16_t)((r + (red - r) * k / 255 + 128) >> 8 << 11 | (g + (green - g) * k / 255 + 128) >> 8 << 5 | (b + (blue - b) * k / 255 + 128) >> 8);
}

void vg_floor_box(const VgDial* d, int box[4]) {
    box[0] = d->middle - d->hole;
    box[1] = d->horizon + (int)(CAMERA_H * d->cell * LANE_Z / FAR_END);
    box[2] = d->middle + d->hole;
    box[3] = d->middle + d->hole;
}
// at: where the middle of the glass is on it, in cells. k: how much of it there is.
void floor_row(const VgDial* d, float at, uint32_t rgb, float k, int y, int x0, int x1, uint16_t* to, int raw) {
    const float focal = d->cell * LANE_Z, down = y + .5f - d->horizon, across = y + .5f - d->middle, r2 = (float)d->hole * d->hole;
    if (down < 1 || across * across >= r2) return;
    const float zoom = down / CAMERA_H, z = focal / zoom;
    const float left_of_it = clampf((FAR_END - z) * (1.0f / (FAR_END - LANE_Z)), 0, 1), under = clampf((UNDER_WORD - z) * .1f, 0, 1), most = 255 * k * left_of_it * sqrtf(left_of_it) * (1 - .6f * under);
    const int half = (int)sqrtf(r2 - across * across);
    if (x0 < d->middle - half) { to += d->middle - half - x0; x0 = d->middle - half; }
    if (x1 > d->middle + half) x1 = d->middle + half;
    if (most < .5f || x0 >= x1) return;

    // The line across that is the nearest, and then those that go away from him.
    uint8_t much[VG_MAX_W];
    const float line_z = TILE * floor_int(z * (1.0f / TILE) + .5f), line_zoom = focal / line_z;
    const int along = (int)(most * covers(WIDE * line_zoom, fabsf(d->horizon + CAMERA_H * line_zoom - y - .5f)) + .5f);
    memset(much, along, x1 - x0);
    const int first = floor_int((at + (x0 - d->middle) / zoom) * (1.0f / TILE)), last = floor_int((at + (x1 - d->middle) / zoom) * (1.0f / TILE)) + 1;
    for (int i = first; i <= last; i++) {
        const float beside = i * TILE - at, x = d->middle + beside * zoom - .5f, lean = beside * (1 / CAMERA_H), straight = 1 / sqrtf(1 + lean * lean);
        const float wide = WIDE * zoom, reach = (wide * .5f + .5f) / straight;
        for (int p = floor_int(x - reach) + 1; p <= x + reach; p++) {
            if (p < x0 || p >= x1) continue;
            const int c = (int)(most * covers(wide, fabsf(p - x) * straight) + .5f);
            if (c > much[p - x0]) much[p - x0] = c;
        }
    }
    for (int x = x0; x < x1; x++, to++) {
        if (!much[x - x0]) continue;
        const float dx = x + .5f - d->middle, edge = (r2 - across * across - dx * dx) / (2 * SOFT * d->hole);
        const int c = edge < 1 ? (int)(much[x - x0] * fmaxf(edge, 0) + .5f) : much[x - x0];
        *to = raw ? turned(mixed(turned(*to), rgb, c)) : mixed(*to, rgb, c);
    }
}

// He comes home to the middle of a tile, or to the line between two: what is
// nearer. There the meters go on, and there he sets out again.
static float home_at = TILE / 2;
float floor_near(float x) { return TILE / 2 * floor_int(x * (2.0f / TILE) + .5f); }
void floor_home(float x) { home_at = x - TILE * floor_int(x * (1.0f / TILE)); }
float floor_at(void) { return home_at; }

void vg_floor_row(const VgDial* d, int y, int x0, int x1, uint32_t rgb, uint16_t* to) { floor_row(d, home_at, rgb, 1, y, x0, x1, to, 0); }
