// The sky, wherever he is out of doors: the glow on the horizon, the sun, the moon as it is
// tonight, and stars.
#include "world_shapes.h"
#include "world_weather.h"
#include <stdlib.h>
#include <string.h>

uint32_t vg_epoch = 1798012800u;

static struct Orb {
    float x, y, r, alpha;
    float sunk;                        // so much of y is because he goes where there is none
    float phase;                       // 0 new, .25 first quarter, .5 full; below 0: the sun
    float up;                          // how far it has come up at this hour, 1: all the way
    uint8_t c[3], rim[3];              // the sun's outermost pixels have a colour of their own
} orbs[2];
enum { SUN, MOON };
#define GLOW 3.25f                     // of its own pixels, around it
#define HALO 5.5f                      // and by day around the sun

// Counted in mean months from the new moon of 6 January 2000, 18:14 UTC, so it
// can be half a day off.
float sky_phase(void) {
    const uint32_t month = 2551443u, new_moon = 947182440u;
    const uint32_t now = day_epoch();
    return (now ? (now - new_moon) % month : month / 2) / (float)month;      // full without a date
}
int sky_side(int moon) { return orbs[moon ? MOON : SUN].x < CENTER ? -1 : 1; }
int probe_orb(int which, float out[3]) {       // where it is and how large, after sky_place(); false: not to be seen
    out[0] = orbs[which].x;
    out[1] = orbs[which].y;
    out[2] = orbs[which].r;
    return orbs[which].alpha > .1f;
}

// Each has a lane and keeps to it: it comes up from behind the land, stands at
// the top through the middle of its day and goes down the way it came. up: how
// far, at 0 all of it is behind the land, with its glow. When the camera looks
// down on him at the glass the land comes up in front of it. When he leaves for
// where there is none it goes down as well, and on his way back comes up again once the
// land there is lit, or it would be cut off in the middle of the air.
static float risen(void) { return ease(day.sky * 1.5f - .5f); }        // of the moon and all that comes and goes with the sky of a place: 1: it is where it belongs
// across: how much of its time up there is over. Where the clock leaves it the room it goes all the way, from one side to the other.
static int crosses(void) { return !layout.orb_one && layout.orb_top - 6.5f * layout.orb_pixel > layout.clock.y; }
static void orb_place(int which, float up, float across, float phase, int r, int g, int b) {
    struct Orb* o = &orbs[which];
    const float glow = GLOW * layout.orb_pixel;
    o->x = which == MOON && !layout.orb_one ? CENTER + layout.orb_dx : CENTER - layout.orb_dx;
    if (crosses()) o->x = CENTER + layout.orb_dx * (2 * clampf(across, 0, 1) - 1);
    o->alpha = 0;
    if (up <= 0 || day.sky < .02f) return;
    o->r = 6.5f * layout.orb_pixel;
    const float down = pic.horizon + pic.cam_h * glass.focal / FAR_Z + o->r + glow, room = layout.orb_top - 6.5f * layout.orb_pixel - layout.clock.y, lift = !crosses() ? 0 : room < 24 ? room - 24 : clampf(room - 60, 0, 40);      // in the middle it passes under the clock, and not close
    const float top = on_picture_y(layout.orb_top) - lift * sine(clampf(across, 0, 1) * .5f);
    const float there = down + (top - down) * fminf(up, 1), here = risen();
    o->sunk = (down - there) * (1 - here);
    o->y = there + o->sunk;
    // When the camera goes up to a house its roof ends under the clock, in the
    // dark: that must not cut it off. So it goes outwards as the house does, and
    // is out of the picture before the house is all of it.
    const float grows = door_grows();
    if (grows > 1) {
        o->x = CENTER + (o->x - CENTER) * grows;
        o->y = pic.horizon + (o->y - pic.horizon) * grows;
        if (crosses()) {                       // from under the clock it goes aside, and not up into the figures
            o->x += (o->x < CENTER ? -1 : 1) * (grows - 1) * 400;
            o->y = fmaxf(o->y, on_picture_y(layout.clock.y) + 24 + o->r);
        }
        if (fabsf(o->x - CENTER) > CENTER + o->r + glow) return;
    }
    if (change.on) {
        if (change.orb >= 1) return;
        o->y += (glass.bottom + o->r + 3 - o->y) * change.orb + change.rise;     // and with the sky, or it would stand there again where the land has gone
    }
    o->alpha = here > 0;
    o->up = up;
    o->phase = phase;
    o->c[0] = to_byte(r);
    o->c[1] = to_byte(g);
    o->c[2] = to_byte(b);
}
static void orb_draw(int which) {
    const struct Orb* o = &orbs[which];
    const float reach = o->r + (which == SUN && day.clear > 0 ? HALO : GLOW) * layout.orb_pixel;
    if (o->alpha <= 0) return;
    int y0 = (int)(o->y - reach), y1 = (int)(o->y + reach);
    if (y0 < glass.top) y0 = glass.top;
    if (y1 > glass.bottom) y1 = glass.bottom;
    if (y1 > y0) shape_special(SHAPE_ORB, y0, y1, which);
}
// How much of the colour at the horizon there is in this row: it goes up in steps.
#define GLOWS 22
static float glow_step(int i) {
    const float a = 1 - (i + .5f) / GLOWS;
    return i < GLOWS ? (layout.glow_rows ? a * sqrtf(a) * (.55f + .45f * a) : a * a * sqrtf(a)) * pic.sky : 0;
}
static float glow_rows(void) { return layout.glow_rows ? layout.glow_rows * (1.0f / GLOWS) : 5 * glass.sky_scale; }   // of one step
static float sky_ground(void) { return pic.horizon + (change.on ? change.rise : 0); }
static float sky_glow(float y) {       // how much of day.fog there is in that row, but for the blue
    const float up = sky_ground() - y;
    return pic.sky < .01f || up < 0 ? 0 : glow_step((int)(up / glow_rows()));
}
// By day the sky is blue from the land up to the top of the glass, paler over the land,
// and deeper behind the clock, as all there is (haze).
static float sky_blue(float y) {       // so much light there is in that row
    const float u = clampf((y - (change.on ? change.rise : 0) - glass.top) / (.9f * (glass.horizon_home - glass.top)), 0, 1);
    const float high = change.on ? glass.behind_clock * change.high : glass.behind_clock;
    return high + (1 - high) * u * u * (3 - 2 * u);
}
void sky_at(float y, float* rgb) {
    // Late light goes over into the blue by way of a pale sky. Straight from one to the other would be grey.
    static const float pale[3] = {36, 46, 44};
    const float late = clampf((day.fog[0] - day.blue[0] - 50) * (1 / 120.0f), 0, 1), up = clampf((sky_ground() - y) / (glass.horizon_home - glass.quiet_from) * (1 + .5f * late), 0, 1), warm = late * 6.75f * up * (1 - up) * (1 - up);
    const float glow = day.clear < 1 ? sky_glow(y) * (1 - day.clear) : 0, light = day.clear > 0 && y <= sky_ground() ? day.clear * pic.sky * sky_blue(y) : 0;
    for (int i = 0; i < 3; i++) rgb[i] = day.fog[i] * glow + (day.fog[i] + (day.blue[i] - day.fog[i]) * up + pale[i] * warm) * light;
}
// Its rows are made of pixels less than half as large as the sun's: close by one
// sees them, and from the chair a sky. Neighbours have the colour of a slightly
// higher or lower place, and the one next to it that the panel has, so there are no
// bands to be seen, and as the day goes by it changes one pixel at a time. Every
// fourth in a row is the same. They are kept until the sky is another one.
#define SKY_LOOSE .6f                  // so many of them higher or lower
static uint16_t (*sky_cells)[4];       // from the ground up
static struct SkyIs { float fog[3], blue[3], clear, air, ground, from; int size; } sky_is;
// How much of its pixel x, y a true circle covers, in quarters.
static int circle_cover(float x, float y, float r) {
    int n = 0;
    for (int a = 0; a < 8; a++) {
        for (int b = 0; b < 8; b++) {
            const float u = x + (a - 3.5f) / 8, v = y + (b - 3.5f) / 8;
            n += u * u + v * v <= r * r;
        }
    }
    return (n + 8) / 16;
}
static uint8_t orb_cover[7][7];        // of a quarter of the sun or the moon
void sky_open(void* cells) {
    sky_cells = cells;
    sky_is.size = 0;
    for (int a = 0; a < 7; a++) for (int b = 0; b < 7; b++) orb_cover[a][b] = circle_cover(a, b, 6.52f);
}
static inline int sky_size(void) { return layout.orb_pixel / 2; }
static int same_sky(const struct SkyIs* now) {
    const float *a = now->fog, *b = sky_is.fog;
    int same = now->size == sky_is.size && now->ground == sky_is.ground && now->from == sky_is.from && now->air == sky_is.air && fabsf(now->clear - sky_is.clear) < .002f;
    for (int i = 0; i < 6; i++) same &= fabsf(a[i] - b[i]) < .3f;        // of 255: no pixel is off by more than one of the panel's shades
    return same;
}
static void sky_prepare(void) {
    static const uint8_t order[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    struct SkyIs now = {.clear = day.clear, .air = pic.sky, .ground = sky_ground(), .from = glass.quiet_from + (change.on ? change.rise : 0), .size = sky_size()};
    memcpy(now.fog, day.fog, sizeof(now.fog));
    memcpy(now.blue, day.blue, sizeof(now.blue));
    if (same_sky(&now)) return;
    sky_is = now;
    float here[3], over[3];
    sky_at(now.ground - .5f * now.size, here);
    for (int row = 0; row < SKY_ROWS && now.ground - row * now.size > glass.top; row++) {
        sky_at(now.ground - (row + 1.5f) * now.size, over);
        for (int i = 0; i < 4; i++) {
            const float turn = order[row & 3][i] * (1 / 16.0f), up = (.47f - turn) * SKY_LOOSE, more = turn * day.clear;
            // Green goes the other way than red and blue: so they differ in their colour more than in their light, and that one sees less.
            sky_cells[row][i] = rgb565(here[0] + (over[0] - here[0]) * up + 8 * more, here[1] + (over[1] - here[1]) * up + 4 * (15 / 16.0f * day.clear - more), here[2] + (over[2] - here[2]) * up + 8 * more);
        }
        memcpy(here, over, sizeof(here));
    }
}
void IRAM_ATTR sky_row(int y, uint16_t* line) {
    const int size = sky_is.size, row = (int)((sky_is.ground - y - .5f) / size), right = CENTER + half_width(y);
    const uint16_t* const c = sky_cells[row < 0 ? 0 : row < SKY_ROWS ? row : SKY_ROWS - 1];
    int x = CENTER - half_width(y), at = x - glass.left;
    if (x < right && (uintptr_t)(line + x) & 2) line[x++] = c[at++ / size & 3];
    uint32_t two[4];                   // pixels at once
    for (int i = 0; i < 4; i++) two[i] = c[(at + 2 * i) / size & 3] | (uint32_t)c[(at + 2 * i + 1) / size & 3] << 16;
    uint32_t* to = (uint32_t*)(line + x);
    int n = right - x;
    for (; n >= 16; n -= 16, to += 8) {
        to[0] = two[0], to[1] = two[1], to[2] = two[2], to[3] = two[3];
        to[4] = two[0], to[5] = two[1], to[6] = two[2], to[7] = two[3];
    }
    for (int i = 0; i < n; i++) ((uint16_t*)to)[i] = c[(at + right - x - n + i) / size & 3];
}
// None where the header is, if there is one, and none where the moon stands at this hour, also when it has gone down with a place.
static void stars(int moon, float dy) {
    const int header = layout.round || told.clock[0];
    const float r = orbs[MOON].r + 7, turned = day.days * 528 % 1000 * .001f + day.hour * .022f;       // 22 thousandths of the way across in an hour, 528 in a day
    for (int i = 0; i < layout.stars; i++) {
        float x = rand01(i, 1, 55) + turned;
        x = glass.left + (x - floor_int(x)) * (glass.right - glass.left);
        const float at_rest = glass.top + 4 + rand01(i, 2, 55) * layout.star_rows, y = at_rest + (change.on ? change.rise : 0);
        int hidden = 0;
        for (int k = 0; k < 2 && header; k++)
            hidden |= fabsf(x - CENTER - layout.starless[k].dx) < layout.starless[k].half && y > on_picture_y(layout.starless[k].top) && y < on_picture_y(layout.starless[k].bottom);
        if (hidden) continue;
        const float mx = x + 1 - orbs[MOON].x, my = y + 1 + dy - (orbs[MOON].y - orbs[MOON].sunk);
        if (moon && mx * mx + my * my < r * r) continue;
        const float bright = .35f + .65f * rand01(i, 3, 55);
        // Every star has a new light in about every fourth picture, and all of
        // a strip in the same one: the panel has the other strips already.
        const float turn = (strip_of_row[(int)at_rest + glass.dy] & 3) * .25f, ms = (floor_int(pic.ms * (1 / 132.0f) + turn) - turn) * 132;
        const float a = (.62f + .38f * sine(ms / (1700 + 1900 * rand01(i, 4, 55)) + rand01(i, 5, 55))) * bright * day.night * day.sky * (change.on ? change.stars : 1);
        const int size = (layout.pixels[0] < 5 ? 1 : 2) + (bright > .82f);
        const float glows = sky_glow(y + dy);          // it shines through that: by itself it would be a dark spot at dusk
        shape_rect(x, y + dy, x + size, y + size + dy, rgb565(fminf(250 * a + day.fog[0] * glows, 255), fminf(246 * a + day.fog[1] * glows, 255), fminf(255 * a + day.fog[2] * glows, 255)));
    }
}
// The sun goes down as the moon comes up, and the other way round. With one
// lane the moon waits until the sun is gone, and is gone before it is back.
static float moon_up;
void sky_sun(float high, float* rgb, float* rim) {
    static const float low[3] = {255, 166, 84}, middle[3] = {255, 236, 142}, edge[3] = {255, 208, 78}, pale[3] = {255, 252, 240};
    for (int i = 0; i < 3; i++) {
        rgb[i] = low[i] + (middle[i] - low[i]) * high;
        rim[i] = low[i] + (edge[i] - low[i]) * high;
        // Behind falling snow it is pale, and has no rim.
        rgb[i] += (pale[i] - rgb[i]) * .9f * weather.fall;
        rim[i] += (pale[i] - rim[i]) * .9f * weather.fall;
    }
}
void sky_hours(float* sun, float* moon, float* lit) {
    const float hour = sun_now(), night_hour = hour < 12 ? hour + 24 : hour, wait = layout.orb_one;
    *sun = fminf(hour - 5.0f, 20.4f - hour) / 4.7f;
    *moon = fminf(night_hour - 19.4f - wait, 29.9f - wait - night_hour) / 3.4f;
    *lit = .5f - .5f * sine(sky_phase() + .25f);
}
void sky_place(void) {
    orbs[SUN].alpha = orbs[MOON].alpha = 0;
    if (day.sky < .01f) return;
    float sun_up, lit;
    sky_hours(&sun_up, &moon_up, &lit);
    const float high = clampf(sun_up, 0, 1);
    float c[3], rim[3];
    sky_sun(high, c, rim);
    orb_place(SUN, sun_up, (sun_now() - 5.0f) / 15.4f, -1, c[0], c[1], c[2]);
    for (int i = 0; i < 3; i++) orbs[SUN].rim[i] = to_byte(rim[i]);
    if (orbs[SUN].alpha > 0) orbs[SUN].alpha = 1 - .12f * weather.fall;
    orb_place(MOON, moon_up, ((sun_now() < 12 ? sun_now() + 24 : sun_now()) - 19.4f - layout.orb_one) / 10.5f, sky_phase(), 250, 245, 228);
}
// What they throw onto water: the moon as much as it is lit, the sun only while
// it is low, and both no more than there is of them.
int sky_gleams(Gleam* g) {
    int n = 0;
    for (int i = SUN; i <= MOON; i++) {
        const struct Orb* o = &orbs[i];
        if (o->alpha <= 0) continue;
        const float much = i == MOON ? (1 - sine(o->phase + .25f)) * .5f : ease((.80f - o->up) * 2) * (1 - .8f * weather.fall), there = much * clampf(o->up * 5, 0, 1) * risen() * (change.on ? 1 - change.orb : 1);
        if (there < .02f) continue;
        g[n].slope = (o->x - CENTER) / glass.focal;
        g[n].from = FAR_Z;
        g[n].much = there;
        for (int j = 0; j < 3; j++) g[n].rgb[j] = o->c[j];
        n++;
    }
    return n;
}
// Northern lights: a curtain between the woods and the header, in columns as
// wide as a pixel of the moon. It comes up out of the horizon and goes down
// again, a faint low arc at first and at last. When he goes where there is
// another sky it sets whole, with the moon, and on a tap as well: so soon that
// it is down before anything that is written gets there, and on the way in it
// only comes up once there is land.
// It waves so slowly that one has to look twice, and all its waves are whole in
// the time by which the clocks go back (CLOCKS_BACK).
static void aurora(void) {
    static const uint8_t colors[4][3] = {{126, 236, 176}, {62, 176, 134}, {42, 112, 122}, {48, 58, 108}};
    static const float parts[5] = {0, .13f, .45f, .75f, 1};
    const float much = weather.aurora * day.night, t = pic.ms / CLOCKS_BACK, scale = glass.sky_scale;
    const float horizon = sky_ground(), room = fminf(glass.horizon_home - on_picture_y(layout.clock.y) - 14, 100 * scale);
    const int wide = layout.orb_pixel;
    const float set = room * (1 - risen()), down = change.on ? fminf(change.orb * (layout.round ? 3 : 2), 1) : 0;
    const float ground = horizon + down * (glass.bottom - horizon + room);
    if (much <= 0 || set >= room || down >= 1 || room < 48 * scale) return;        // where the sky is that low, a sliver of it would be a stain
    for (int x = glass.left; x < glass.right; x += wide) {
        const float u = (x - CENTER) / (scale * 480);
        const float foot = room * (.45f + .55f * much) * (.30f + .13f * sine(u * .8f + 2 * t) + .06f * sine(u * 2.1f - 3 * t + .3f));
        const float strong = clampf(.55f + .35f * sine(u * 1.3f - 2 * t + .6f) + .22f * sine(u * 3.1f + 5 * t), 0, 1), ray = .80f + .20f * sine(u * 11 + 9 * t);
        const float tall = (room * .97f - foot) * (.25f + .75f * strong * ray) * (.15f + .85f * much), light = (.30f + .55f * strong * ray) * (.35f + .65f * much);
        const float under = set + (foot + tall) * (1 - ease(much * 3));      // still behind the horizon
        for (int k = 0; k < 4; k++) {
            const float low = fmaxf(foot + tall * parts[k] - under, 0), high = foot + tall * parts[k + 1] - under, glow = sky_glow(ground - (low + high) * .5f), a = light * (1 - .12f * k);
            if (high > low) shape_rect(x, ground - high, x + wide, ground - low, rgb565(fminf(colors[k][0] * a + day.fog[0] * glow, 255), fminf(colors[k][1] * a + day.fog[1] * glow, 255), fminf(colors[k][2] * a + day.fog[2] * glow, 255)));
        }
    }
}
void sky_draw(void) {
    if (day.air < .01f) return;
    const float dy = pic.horizon - glass.horizon_home, scale = glass.sky_scale, step = glow_rows();
    const float ground = sky_ground();
    if (pic.sky >= .01f) {
        if (day.clear > 0) {
            sky_prepare();
            shape_special(SHAPE_SKY, glass.top, (int)(ground + .5f), 0);
        } else for (int i = 0; i < GLOWS; i++) {
            const float a = glow_step(i);
            shape_rect(glass.left, ground - step * (i + 1), glass.right, ground - step * i, rgb565(day.fog[0] * a, day.fog[1] * a, day.fog[2] * a));
        }
        // Below there is land in front of it, or the sea, which far out may lie nine cells lower. While that is still coming up it
        // goes on, darker step by step.
        const int bands = change.on ? 16 : 1;
        for (int i = 0; i < bands; i++) {
            const float high = 12 * scale, y = ground + high * i, a = (1 - .052f * i) * pic.sky;
            shape_rect(glass.left, y, glass.right, !change.on ? y + 34 * scale : i < bands - 1 ? y + high : glass.bottom, rgb565(day.fog[0] * a, day.fog[1] * a, day.fog[2] * a));
        }
    }
    if (weather.aurora > 0) {          // before the stars, and behind the moon
        stars(moon_up > 0, dy);
        aurora();
    }
    orb_draw(SUN);
    orb_draw(MOON);
    if (day.night > .05f && weather.aurora <= 0) stars(moon_up > 0, dy);
}

// ---- A row of the sun or the moon, straight onto the line: 13 of its own
// pixels across, the ones on the edge as strong as the true circle covers
// them, a glow of two steps, and the moon as lit as it is tonight

void IRAM_ATTR sky_orb_row(int y, uint16_t* line, int which) {
    static const uint16_t spots[13] = {0, 0, 0x180, 0x030, 0x030, 0x200, 0x004, 0x040, 0x0E0, 0x200, 0, 0, 0};     // of the moon, a bit per pixel
    const struct Orb* o = &orbs[which];
    const int size = layout.orb_pixel, middle = 6 * size + size / 2, x0 = (int)(o->x + .5f) - middle, y0 = (int)(o->y + .5f) - middle;
    const int row = floor_int((y - y0) / (float)size);
    const int moon = o->phase >= 0, av = abs(row - 6), wide = !moon && day.clear > 0 ? 5 : 3;
    if (row < -wide || row > 12 + wide) return;
    const float v = row - 6, s2 = 42.5f - v * v, half = s2 > 0 ? sqrtf(s2) : 0;
    // The edge of the light, seen from the side, and how much of the moon is lit.
    const float turned = moon ? sine(o->phase + .25f) : 0, lit = moon ? (1 - turned) * .5f : 1;
    const float edge = o->phase < .5f ? half * turned : -half * turned;
    const uint8_t* c = o->c;
    const uint16_t full = rgb565(c[0], c[1], c[2]), rim = moon ? full : rgb565(o->rim[0], o->rim[1], o->rim[2]);
    // By day it has a wide halo as well, as bright as the sky is there: on the black behind the clock there is none.
    const float day_here = wide > 3 ? day.clear * sky_blue(y) * (1 - .5f * weather.fall) : 0;
    const uint16_t halo = rgb565(255, 244, 196);
    const int left = CENTER - half_width(y), right = CENTER + half_width(y);
    for (int k = -wide; k < 13 + wide; k++) {
        const float u = k - 6, d2 = u * u + v * v;
        int from = x0 + k * size, to = from + size;
        if (from < left) from = left;
        if (to > right) to = right;
        if (to <= from) continue;
        uint16_t color = d2 > 27 ? rim : full;
        float a = (d2 <= 61 ? (moon ? .19f : .28f) : d2 <= 82 ? (moon ? .08f : .12f) : 0) * lit;       // the glow
        if (day_here > 0) a += ((d2 <= 61 ? .56f : d2 <= 82 ? .36f : d2 <= 106 ? .20f : d2 <= 130 ? .10f : 0) - a) * day_here;
        const int au = abs(k - 6), quarters = av < 7 && au < 7 ? orb_cover[av][au] : 0;
        if (!quarters && wide > 3) color = halo;
        if (quarters) {
            float light = 1;
            if (moon) {
                light = clampf((o->phase < .5f ? u - edge : edge - u) + .5f, 0, 1);
                light = (int)(light * 4 + .5f) * .25f;
                if (spots[row] >> k & 1) color = rgb565(c[0] * .80f, c[1] * .79f, c[2] * .76f);
                light = .10f + .90f * light;
            }
            a += (light - a) * quarters * .25f;
        }
        const int m = (int)(a * o->alpha * 32 + .5f);
        if (m >= 32) fill_pixels(line + from, to - from, color);
        else if (m > 0) for (int x = from; x < to; x++) line[x] = mix565(line[x], color, m);
    }
}
