// Any room behind a door (world_room.h says how to add one): its floor and its walls, its
// ceiling, its window with the world in it, and its light, which is that of the hour.
#include "world_room.h"
#include "world_shapes.h"
#include "world_weather.h"

// They go up behind the clock to the top of the picture, however high that is on this glass.
int room_high(void) { return walls_high(BACK, ROOM_WALL_H); }
#define BEAM 56                        // over that one crosses the wall,
static const Inside* inside(const Stage* s) { return PLACES[s->place].inside; }
int room_age(const Stage* s) { return town_inside(inside(s)->house); }
const Room* room_row(const Stage* s) { return &inside(s)->ages[room_age(s)]; }
static const Stage* the_room(void) {   // there is one at most, the other is the street
    for (int i = stage_count - 1; i >= 0; i--) if (inside(&stages[i])) return &stages[i];
    return 0;
}

// ---- Its light: that of the hour, which comes in by the window, and by night a lamp

static float slope(void) { return clampf(.62f + (sun_now() - 13) * .04f, .42f, .82f); }        // the later, the further into the room
static struct { float rgb[3], much, slope; } falls;    // through the window, onto the floor
static float lamps_now;                // the lamp, by night, as it flickers
static float shade = 1;                // on a round glass, on the floor before him
// His word stands there. The floor goes on in its own colours down to the ring, and is only so much in the shade that one reads
// the word on it as well as on the tiles of the club: a pale one more, a dark one hardly.
#define FLOOR_LIGHT .068f              // so much of white at most
static float shade_for(const Stage* s, const Room* a) {
    static const float sees[3] = {.2126f, .7152f, .0722f};
    float most = 0, light[3];
    shade = 1;
    room_light(s, s->arrival, -18, light);
    for (int tone = 0; tone < 2; tone++) {
        float much = 0;
        for (int i = 0; i < 3; i++) {
            const float c = a->floor[tone][i] * (1 / 255.0f) * 1.1f * light[i];
            much += sees[i] * c * c;   // about as the eye has it
        }
        most = fmaxf(most, much);
    }
    return most > FLOOR_LIGHT ? sqrtf(FLOOR_LIGHT / most) : 1;
}
void room_prepare(void) {
    const Stage* s = the_room();
    if (!s) return;
    float sun, moon, lit;
    sky_hours(&sun, &moon, &lit);
    const float clear = 1 - .8f * weather.fall, by_day = clampf(sun * 3, 0, 1) * (1 - day.night) * clear, by_night = clampf(moon * 3, 0, 1) * day.night * lit * clear;
    falls.rgb[0] = .34f * by_day + .16f * by_night;
    falls.rgb[1] = .28f * by_day + .24f * by_night;
    falls.rgb[2] = .14f * by_day + .42f * by_night;
    falls.much = by_day + by_night;
    falls.slope = slope();
    const Room* a = room_row(s);
    lamps_now = day.night * (1 + a->lamp.flickers * (sine(pic.ms / 310) + .7f * sine(pic.ms / 173)));
    if (layout.round) shade = shade_for(s, a);
}
void room_light(const Stage* s, float x, float z, float* rgb) {
    const Room* a = room_row(s);
    const float dx = x - s->arrival, half = (a->window.x1 - a->window.x0) * .5f, wx = dx - a->window.x0 - half;
    float by_day = .72f, by_lamp = 0;
    if (z >= -50) {
        const float far = wx * wx + (z - BACK) * (z - BACK) * .5f;
        by_day = .72f + .32f * clampf(1 - far * (1 / 5200.0f), 0, 1);
    }
    if (lamps_now > 0) {
        const float lx = dx - a->lamp.x, lz = (z - a->lamp.z) * 1.2f, pool = clampf(1 - (lx * lx + lz * lz) * (1 / 3400.0f), 0, 1);
        by_lamp = lamps_now * (.12f + .92f * pool * pool);
    }
    for (int i = 0; i < 3; i++) rgb[i] = day.tint[i] * by_day + a->lamp.rgb[i] * by_lamp;
    if (layout.round && z < 16) {
        const float dark = 1 - (1 - shade) * clampf((16 - z) * (1 / 28.0f), 0, 1);
        for (int i = 0; i < 3; i++) rgb[i] *= dark;
    }
    if (falls.much <= 0 || z >= BACK - 10 || z < (layout.round ? -10 : -30)) return;
    const float in = wx - (BACK - z) * falls.slope + half, bar = half / 1.5f;
    if (in <= 0 || in >= 2 * half) return;
    if (a->window.bars & (TWO_UPRIGHTS | UPRIGHT) && in - bar * (int)(in / bar) < 1.2f) return;
    for (int i = 0; i < 3; i++) rgb[i] += falls.rgb[i];
}

// ---- Floor, walls and heaps

static void floor_of(const Room* a, int ix, int iz, float light, Look* k) {
    const int board = floor_int((ix + (iz & 1) * 3) / 6.f);
    int tone;
    switch (a->pattern) {
    case EARTH: tone = rand01(floor_int(ix / 3.f), floor_int(iz / 2.f), 61) > .56f; light *= 1 + grain_at(ix, iz) * .10f; break;
    case BOARDS: tone = hash3(board, iz, 71) & 1; light *= 1 + .05f * ((hash3(board, iz, 72) & 3) - 1.5f); break;
    case CHECKS: tone = (floor_int(ix / 2.f) + floor_int(iz / 2.f)) & 1; break;
    case PALE_BOARDS: tone = hash3(floor_int((ix + iz * 5) / 9.f), iz, 73) & 1; break;
    default: tone = wrap_int(ix, 9) == 0 && wrap_int(iz, 2) == 0; break;
    }
    top(k, a->floor[tone][0], a->floor[tone][1], a->floor[tone][2], light);
    front_like_top(k, .55f);
}
void room_ground(const Stage* s, float x, float z, int ix, int iz, Look* k) {
    const Room* a = room_row(s);
    const float dx = x - s->arrival, ax = fabsf(dx);
    ix -= floor_int(s->arrival / 4);   // every visit is to another stretch of it (Place.wide), and it is the same room
    k->h = 0;
    if (z < -50 && hall_ground(s, dx, z, iz, k)) return;
    if (z >= BACK || ax >= HALF) {
        k->h = k->full = room_high();
        top(k, a->wall[0], a->wall[1], a->wall[2], .5f);
        front(k, a->wall[0], a->wall[1], a->wall[2]);
        k->kind = K_ROOM;
        return;
    }
    if (inside(s)->ground && inside(s)->ground(s, dx, z, ix, iz, k)) return;
    const float light = 1.08f - .0035f * ax;
    floor_of(a, ix, iz, light, k);
    if (a->rug[0][0] && ax < 36 && z >= -14 && z < 26) {
        const int border = ax >= 32 || iz == -4 || iz == 6, inside = ax < 28 && iz > -3 && iz < 5, knot = ((int)(ax / 4) + iz) & 3;
        const uint8_t* c = a->rug[border ? 1 : inside && knot == 0 ? 2 : 0];
        top(k, c[0], c[1], c[2], light * (inside && knot == 2 ? .90f : 1));
        front_like_top(k, .55f);
    }
}
// What is on the front of one of its blocks: a wall, or a heap. b has the light already.
int room_panels(const Block* b, int i, RoomPanel* to) {
    const Stage* s = &stages[b->kind >> 4];
    const Room* a = room_row(s);
    int n = 0;
    if (b->full >= ROOM_WALL_H) {
        const float r = side_r(b) / a->wall[0], g = side_g(b) / a->wall[1], bl = side_b(b) / a->wall[2];
        to[n++] = (RoomPanel){0, 0, 1, ROOM_WALL_H, side_r(b), side_g(b), side_b(b), .92f};
        if (b->full > ROOM_WALL_H) {
            const uint8_t *w = a->above.wall, *c = a->above.beam;
            to[n++] = (RoomPanel){0, ROOM_WALL_H, 1, b->full, w[0] * r, w[1] * g, w[2] * bl, .78f};
            to[n++] = (RoomPanel){0, ROOM_WALL_H, 1, ROOM_WALL_H + 1.4f, c[0] * r, c[1] * g, c[2] * bl, .92f};
            if (b->full > BEAM + 4) to[n++] = (RoomPanel){0, BEAM, 1, BEAM + 3, c[0] * r, c[1] * g, c[2] * bl, .84f};
        }
        for (const Band* v = a->bands; v < a->bands + 4 && v->to; v++) to[n++] = (RoomPanel){0, v->from, 1, v->to, v->c[0] * r, v->c[1] * g, v->c[2] * bl, .92f};
        return n;
    }
    // One thing on another: a book, a box, a board.
    i = wrap_int(i, 1320);
    const float r = side_r(b) / PLAIN, g = side_g(b) / PLAIN, bl = side_b(b) / PLAIN;
    to[n++] = (RoomPanel){0, 0, 1, b->full, 62 * r, 44 * g, 34 * bl, .8f};           // in the shade between them
    for (int v = 0; v < b->full && n + 2 <= ROOM_PANELS; v += 2) {
        const uint32_t chance = hash3(i, v, 213 + b->full);
        const uint8_t* c = a->stuff[chance & 3];
        if (room_age(s) <= AGE_18TH && (chance >> 6) % 5 < 2 && n + 3 <= ROOM_PANELS && v + 2 <= b->full) {
            static const Rgb scroll = {236, 224, 190}, end = {150, 118, 80}, ribbon = {176, 60, 52};
            to[n++] = (RoomPanel){0, v, 1, v + 2, scroll[0] * r, scroll[1] * g, scroll[2] * bl, 1};
            to[n++] = (RoomPanel){.06f, v + .5f, .24f, v + 1.5f, end[0] * r, end[1] * g, end[2] * bl, 1};
            to[n++] = (RoomPanel){.56f, v, .68f, v + 2, ribbon[0] * r, ribbon[1] * g, ribbon[2] * bl, 1};
            continue;
        }
        const float in0 = ((chance >> 2) & 3) * .06f, in1 = 1 - ((chance >> 4) & 3) * .06f, up = fminf(v + 2, b->full);
        to[n++] = (RoomPanel){in0, v, in1, up, c[0] * r, c[1] * g, c[2] * bl, 1};
        if (up < b->full) to[n++] = (RoomPanel){in0, up - .35f, in1, up, c[0] * r, c[1] * g, c[2] * bl, .62f};
    }
    return n;
}

// ---- What hangs on the back wall, and the window in it

static struct { float zoom, cam, left, right, top, light[3], sunk; } wall;   // the picture of it that is being drawn
static float middle;                   // of the room, on this picture's x
void room_light_at(const Stage* s, float dx) { room_light(s, s->arrival + dx, BACK, wall.light); }
void room_light_own(void) { wall.light[0] = wall.light[1] = wall.light[2] = 1; }
static void rect(float x0, float v0, float x1, float v1, float r, float g, float b) {
    v0 -= wall.sunk, v1 -= wall.sunk;
    const float xa = fmaxf(screen_x(middle + x0, wall.zoom), wall.left), xb = fminf(screen_x(middle + x1, wall.zoom), wall.right);
    const float ya = fmaxf(screen_y(v1, wall.zoom), wall.top), yb = screen_y(v0, wall.zoom), k = haze((ya + yb) * .5f);
    if (xb > xa && yb > ya) shape_rect(xa, ya, xb, yb, rgb565(fminf(r * k, 255), fminf(g * k, 255), fminf(b * k, 255)));
}
void room_rect(float x0, float v0, float x1, float v1, const uint8_t* c, float light) {
    rect(x0, v0, x1, v1, c[0] * wall.light[0] * light, c[1] * wall.light[1] * light, c[2] * wall.light[2] * light);
}
// What one sees through the window is the world: the further off, the more it goes along with whoever looks.
static struct { float x0, x1, v0, v1, mid; } pane;
static void beyond(float x0, float v0, float x1, float v1, float r, float g, float b, float far) {
    const float at = pane.mid + wall.cam * far;
    x0 = fmaxf(x0 + at, pane.x0), x1 = fminf(x1 + at, pane.x1), v0 = fmaxf(v0, pane.v0), v1 = fminf(v1, pane.v1);
    if (x1 > x0 && v1 > v0) rect(x0, v0, x1, v1, r, g, b);
}
static void land(float x0, float v0, float x1, float v1, const uint8_t* c, float white, float air, float far) {
    static const float snow[3] = {228, 233, 244};
    float rgb[3];
    for (int i = 0; i < 3; i++) rgb[i] = (c[i] + (snow[i] - c[i]) * white) * day.tint[i] * (1 - air) + day.fog[i] * air;
    beyond(x0, v0, x1, v1, rgb[0], rgb[1], rgb[2], far);
}
static void orb(float x, float v, const float* rgb, float phase) {
    static const uint8_t half[6] = {1, 2, 3, 3, 2, 1};
    for (int j = 0; j < 6; j++) {
        const float w = half[j] == 1 ? 1.5f : half[j] == 2 ? 2.5f : 3;
        beyond(x - w, v + j - 3, x + w, v + j - 2, rgb[0], rgb[1], rgb[2], 1);
        if (phase < 0) continue;       // the moon: the part of it that is dark tonight
        const float edge = w * sine(phase + .25f), a = phase < .5f ? -w : -edge, e = phase < .5f ? edge : w;
        beyond(x + a, v + j - 3, x + e, v + j - 2, rgb[0] * .14f + day.fog[0] * .8f, rgb[1] * .14f + day.fog[1] * .8f, rgb[2] * .14f + day.fog[2] * .8f, 1);
    }
}
static void out_there(int k) {
    static const Rgb wood = {44, 84, 58}, field = {78, 128, 66}, hedge = {52, 92, 50}, crown = {86, 140, 62}, crown_dark = {58, 104, 52}, bark = {98, 70, 48}, warm_pane = {255, 206, 120};
    // the far town of the age: its walls and its roofs
    static const Rgb walls[TOWN_AGES] = {{176, 140, 92}, {232, 226, 210}, {150, 70, 56}, {200, 190, 170}, {150, 170, 190}, {226, 226, 240}};
    static const Rgb roofs[TOWN_AGES] = {{190, 150, 66}, {78, 104, 140}, {62, 62, 72}, {150, 80, 70}, {70, 96, 120}, {96, 200, 190}};
    static const uint8_t high[TOWN_AGES][3] = {{2, 2, 2}, {3, 2, 3}, {4, 6, 4}, {6, 8, 5}, {9, 12, 8}, {11, 14, 9}};
    const float night = day.night, white = weather.cover, ground = CAMERA_H;
    float sun, moon, lit;
    sky_hours(&sun, &moon, &lit);
    for (int i = 0; i < 14; i++) {     // the sky as it is over the land, step by step
        const float a = (1.12f - .125f * (i >> 1)) * (1 - day.clear), up = i * (1 / 13.0f);
        float c[3];
        for (int j = 0; j < 3; j++) c[j] = (day.fog[j] + (day.blue[j] - day.fog[j]) * up) * day.clear + day.fog[j] * a;
        beyond(-60, ground + i * 1.1f - 1, 60, ground + i * 1.1f + 1.3f, c[0] + 6, c[1] + 8, c[2] + 14, 0);
    }
    if (night > .3f && weather.fall < .3f)
        for (int i = 0; i < 7; i++) {
            const float a = night * (.6f + .4f * sine(turns_of(1700 + 400 * i) + i * .3f)), x = -14 + 28 * rand01(i, 1, 216), v = ground + 5 + 11 * rand01(i, 2, 216);
            beyond(x, v, x + .7f, v + .7f, 250 * a, 246 * a, 255 * a, 1);
        }
    const float high_sun = clampf(sun, 0, 1), moon_rgb[3] = {250, 245, 228};
    float sun_rgb[3], rim[3];
    sky_sun(high_sun, sun_rgb, rim);
    if (sun > 0) orb(-4, fminf(ground - 4 + 13.5f * fminf(sun, 1), pane.v1 - 3.4f), sun_rgb, -1);
    if (moon > 0) orb(4, fminf(ground - 4 + 13.5f * fminf(moon, 1), pane.v1 - 3.4f), moon_rgb, sky_phase());
    for (int i = 0; i < 12; i++) land(-24 + i * 4, ground - 2, -20 + i * 4, ground + .8f + 2.6f * rand01(i, 3, 216), wood, white * .7f, .42f, .72f);
    for (int i = 0; i < 3; i++) {
        const float x = 3.5f + i * 4.2f, up = ground + high[k][i];
        land(x, ground - 2, x + 3, up, walls[k], 0, .30f, .64f);
        land(x - .5f, up, x + 3.5f, up + 1, roofs[k], white, .30f, .64f);
        if (night > .4f) for (int n = 0; n < high[k][i] - 1; n += 2) if (hash3(i, n, 217) & 3) beyond(x + 1, ground + n + .4f, x + 2, ground + n + 1.4f, warm_pane[0] * night, warm_pane[1] * night, warm_pane[2] * night, .64f);
    }
    land(-60, 0, 60, ground - 1, field, white, .12f, 0);
    for (int i = 0; i < 9; i++) land(-22 + i * 5, ground - 3, -18 + i * 5, ground - 1.6f + (i & 1), hedge, white * .8f, .12f, .5f);
    // his tree
    land(-6.5f, ground - 4, -4.8f, ground + 4, bark, 0, .06f, .42f);
    land(-12, ground + 2, 0, ground + 7, crown_dark, white * .6f, .06f, .42f);
    land(-10.5f, ground + 5, -1.5f, ground + 9.5f, crown, white, .06f, .42f);
    land(-12.5f, ground + 4, -7, ground + 6.6f, crown, white, .06f, .42f);
    for (int i = 0; i < (int)(14 * weather.fall + .5f); i++) {
        const float down = turns_of(2300 + 170 * (i * 5 % 9)) + rand01(i, 4, 216), u = down - floor_int(down), x = pane.x0 - pane.mid + (pane.x1 - pane.x0) * rand01(i, 5, 216) + 1.2f * sine(down * 2);
        const float bright = 120 + 135 * (1 - night);
        beyond(x, pane.v1 - u * (pane.v1 - pane.v0), x + .8f, pane.v1 - u * (pane.v1 - pane.v0) + .8f, bright, bright + 6, bright * 1.06f + 8, 0);
    }
}
static void window(const Stage* s, const Room* a) {
    const uint8_t* f = a->window.frame;
    const float x0 = a->window.x0, x1 = a->window.x1, v0 = a->window.v0, v1 = a->window.v1, w = x1 - x0, h = v1 - v0;
    pane.x0 = x0, pane.x1 = x1, pane.v0 = v0, pane.v1 = v1, pane.mid = (x0 + x1) * .5f;
    room_light_at(s, pane.mid);
    room_rect(x0 - 1.3f, v0 - 1.3f, x1 + 1.3f, v1 + 1.3f, f, .86f);
    out_there(room_age(s));
    if (weather.cover > .3f) {         // it lies on the sill, and in the corners of the glass there is frost
        const float k = 236 * clampf(weather.tint[2], 0, 1);
        rect(x0, v0, x1, v0 + 1.1f * weather.cover, 228 * clampf(weather.tint[0], 0, 1), 234 * clampf(weather.tint[1], 0, 1), k);
    }
    if (a->window.bars & UPRIGHT) room_rect(pane.mid - .5f, v0, pane.mid + .5f, v1, f, .94f);
    if (a->window.bars & CROSSBAR) room_rect(x0, v0 + h * .5f - .4f, x1, v0 + h * .5f + .4f, f, .94f);
    if (a->window.bars & TWO_UPRIGHTS) for (int i = 1; i < 3; i++) room_rect(x0 + w * i / 3 - .4f, v0, x0 + w * i / 3 + .4f, v1, f, .94f);
    if (a->window.bars & BLIND) for (float v = v1 - 1.5f; v > v0 + h * .4f; v -= 3) room_rect(x0, v, x1, v + 1.4f, f, 1);
    room_rect(x0 - 2, v0 - 2.2f, x1 + 2, v0 - 1, f, 1.02f);                // the sill
    room_rect(x0 - 2, v0 - 2.8f, x1 + 2, v0 - 2.2f, f, .62f);
}
// Only where all of it is under the clock.
static int something_hangs(void) { return glass_ceiling(BACK, 1) >= HANGS_FROM; }
// After the row of blocks with the wall in it, and before what stands in front of that.
void room_on_wall(int row) {
    int stage = stage_count - 1;
    while (stage >= 0 && !inside(&stages[stage])) stage--;
    if (stage < 0) return;
    const Stage* s = &stages[stage];
    const Row* r = &rows[row];
    const float z = r->z - LANE_Z - s->z + r->size * .5f;
    if (z < BACK || z - r->size >= BACK) return;
    middle = s->arrival - s->base;
    const int at = floor_int(middle / r->size) - r->first;             // the wall goes down with what is on it when the land comes
    if (at < 0 || at >= r->count) return;
    const Block* b = &row_blocks[row][at];
    if (b->kind >> 4 != stage || block_kind(b) != K_ROOM || b->full < ROOM_WALL_H) return;
    wall.sunk = way_in.on ? 0 : b->full - b->h;
    wall.zoom = glass.focal / fmaxf(r->near_z, ground_begins);
    wall.cam = pic.cam_x - middle;
    wall.left = glass.left;
    wall.right = glass.right;
    wall.top = glass.top;
    if (s->door && way_in.on && way_in.z >= 5) {        // nothing of it beside the door it is seen through
        const float q = glass.focal / way_in.z;
        wall.left = fmaxf(wall.left, screen_x(way_in.x + way_in.left, q));
        wall.right = fminf(wall.right, screen_x(way_in.x + way_in.right, q));
        wall.top = fmaxf(wall.top, screen_y(way_in.foot + way_in.top, q));
    }
    if (wall.right <= wall.left) return;
    const Room* a = room_row(s);
    window(s, a);
    if (inside(s)->on_wall) inside(s)->on_wall(s, a);
    if (something_hangs()) {
        static const Rgb line = {70, 60, 54};
        room_light_at(s, HANGS_AT);
        room_rect(HANGS_AT - .3f, HANGS_FROM - 2, HANGS_AT + .3f, b->full, line, 1);
    }
}

// ---- What stands there, and what hangs

int room_drawing(const Stage* s, int thing) {
    const TownThing* t = &TOWN_THINGS[thing][room_age(s)];
    return TOWN_PROP + t->art + (t->every ? wrap_int(floor_int(turns_of((float)t->every * t->many) * t->many), t->many) : 0);
}
float room_beside(int id, float z, float x) {        // so far to the side that all of it can be seen while he stands in the middle
    const float seen = (glass.right - glass.left) * .5f * (z + LANE_Z) / glass.focal - art_of(id).w * .5f;
    return fminf(x, seen + (layout.round ? 1 : 3));
}
void room_hangs(const Stage* s, int thing) {
    const int id = room_drawing(s, thing);
    if (something_hangs()) prop_put(id, s->arrival + HANGS_AT, 43, HANGS_FROM - art_of(id).h, 1);
}

