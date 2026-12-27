// Fronts of blocks with something on them: windows, doors, lights, panels.
#include "world_places.h"
#include "world_shapes.h"

// The front being drawn. On it u runs from 0 to size, v up from the ground.
typedef struct {
    float x, zoom, top, bottom;        // on the screen
    float risen;                       // still so much to rise: what is on it rises along
    float light;
} Front;

static const uint8_t BARE[3] = {104, 54, 44}, BEAM[3] = {92, 62, 46};
static void panel(const Front* f, float u0, float v0, float u1, float v1, float r, float g, float b, float light) {
    float y0 = screen_y(v1 - f->risen, f->zoom), y1 = screen_y(v0 - f->risen, f->zoom);
    if (y0 < f->top) y0 = f->top;
    if (y0 < glass.top) y0 = glass.top;
    if (y1 > f->bottom) y1 = f->bottom;
    if (y1 - y0 > .45f) {
        const float k = f->light * light * haze((y0 + y1) * .5f);
        shape_rect(f->x + u0 * f->zoom, y0, f->x + u1 * f->zoom, y1, rgb565(r * k, g * k, b * k));
    }
}

static void beam(const Front* f, float u0, float v0, float u1, float v1, const uint8_t* c, int covers) {
    float y0 = fmaxf(fmaxf(screen_y(v1 - f->risen, f->zoom), f->top), glass.top), y1 = fminf(screen_y(v0 - f->risen, f->zoom), f->bottom);
    if (y1 - y0 <= .45f) return;
    const float there = haze((y0 + y1) * .5f), k = f->light * there;
    shape_add((int)(y0 + .5f), (int)(y1 + .5f), f->x + u0 * f->zoom, f->x + u1 * f->zoom, 0, 0, rgb565(c[0] * k, c[1] * k, c[2] * k), covers >= 28 ? SHAPE_FILL : SHAPE_VEIL);
}
static const uint8_t ABYSS[3] = {16, 84, 150}, CYAN[3] = {120, 240, 255};
static void rack_of_light(const Front* f, int i, int size, int h) {
    i = wrap_int(i, HOME_LAP / size);
    const int left = (wrap_int(i * size / 4, 6) & 3) == 0;
    static const uint8_t far_off[3] = {12, 52, 92};
    const int near = f->zoom > 2.4f;           // twelve rows of glass, one behind the other: through the far ones nobody could see
    beam(f, 0, 0, size, h, near ? ABYSS : far_off, near ? 16 : 32);
    beam(f, 0, h - 1, size, h, CYAN, 32);
    if (left) beam(f, 0, 0, .6f, h, CYAN, 32); else beam(f, size - .6f, 0, size, h, CYAN, 32);
    if (f->zoom <= 1.7f) return;
    static const uint8_t lights[3][3] = {{150, 255, 200}, {126, 200, 255}, {255, 196, 120}};
    for (int v = 2; v < h - 3; v += 3) {
        const int k = hash3(i, v, 96), period = 90 + (k >> 4 & 127), on = (hash3(i, v, (int)(pic.ms / period)) & 3) != 0;
        if (on && k & 3) beam(f, .9f, v + .4f, 3.1f, v + 1.5f, lights[(k & 3) - 1], 32);
    }
}
static void house_of_light(const Front* f, int i, int size, int h) {
    static const uint8_t body[5][3] = {{16, 92, 150}, {18, 72, 158}, {22, 112, 138}, {40, 70, 160}, {14, 100, 160}},
                         line[5][3] = {{120, 240, 255}, {126, 200, 255}, {140, 255, 226}, {170, 190, 255}, {120, 230, 255}}, warm[3] = {255, 196, 120}, white[3] = {224, 252, 255};
    const float age = place_age[PLACE_CITY];
    const int number = floor_int(i / 9.f), c = wrap_int(i, 9), floors = (h - 9) / 7;
    const uint32_t chance = city_house(number);
    const int style = (chance >> 9) % 5;
    for (int v = 0; v < h; v += 14) beam(f, 0, v, size, v + 14 > h ? h : v + 14, body[style], v ? 13 : 17);
    for (int n = 0; n <= floors; n++) {
        const float v = 10 + n * 7;
        if (v + 4.4f > h - 2) break;
        const int lit = c != 4 && rand01(i, n, number + 92) > .52f && age > .9f + 1.6f * rand01(i, n, 93);
        if (lit) beam(f, 1, v, 3, v + 3.2f, line[style], 28);
    }
    if (c && c < 8 && c != 4) {
        if (age > .7f + .05f * c) beam(f, .3f, 1.4f, 3.7f, 5.4f, warm, 14);
        beam(f, 0, 6.6f, size, 7.6f, warm, 30);
    }
    const float scan = pic.ms * .014f - 70 * floor_int(pic.ms * .014f / 70);
    if (scan < h) beam(f, 0, scan, size, scan + 1.4f, line[style], 12);
    beam(f, 0, h - 1.2f, size, h, line[style], 32);
    beam(f, 0, 0, size, .9f, line[style], 32);
    if (c == 0) beam(f, 0, 0, .7f, h, line[style], 28);
    if (c == 8) beam(f, size - .7f, 0, size, h, line[style], 28);
    if (f->risen > .2f) beam(f, 0, f->risen + 0, size, f->risen, white, 32);
}
// A house is 9 blocks wide: which house, and which block of it.
static void house(const Front* f, int i, int size, int h, float r, float g, float b) {
    static const uint8_t awnings[4][3] = {{196, 58, 48}, {52, 120, 92}, {48, 84, 150}, {217, 119, 87}};
    const float age = place_age[PLACE_CITY];
    const int number = floor_int(i / 9.f), c = wrap_int(i, 9), floors = (h - 9) / 7;
    const uint32_t chance = city_house(number);
    const int style = (chance >> 9) % 5;
    const uint8_t* awning = awnings[(chance >> 13) & 3];
    const float shade = c == 0 || c == 8 ? .70f : .80f;
    for (int v = 9; v < h; v += 14) panel(f, 0, v, size, v + 14 > h ? h : v + 14, r, g, b, shade);
    panel(f, 0, h - 2, size, h, r * 1.3f + 18, g * 1.3f + 18, b * 1.3f + 18, .9f);
    if (c != 4 || (style & 1)) {
        for (int n = 0; n <= floors; n++) {
            const float v = 10 + n * 7;
            if (v + 4.4f > h - 2) break;
            const int lit = rand01(i, n, number + 92) > .52f && age > .9f + 1.6f * rand01(i, n, 93);
            if (style == 1) panel(f, .4f, v + 3.6f, 3.6f, v + 4.5f, r * 1.3f, g * 1.3f, b * 1.3f, .9f);
            if (lit) panel(f, .8f, v, 3.2f, v + 3.6f, 255, 206, 120, 1); else panel(f, .8f, v, 3.2f, v + 3.6f, 46, 56, 78, 1);
            if (style == 0 && c >= 5 && c < 8) panel(f, 0, v - 1.2f, size, v - .5f, 30, 28, 30, 1);     // the fire escape
        }
    }
    if (c == 4) {                      // the door
        panel(f, 0, 0, size, 9, 50, 36, 30, 1);
        panel(f, .7f, 0, 3.3f, 6.4f, 120, 74, 46, 1);
        panel(f, 2.6f, 2.8f, 3.1f, 3.4f, 240, 200, 90, 1);
    } else {                           // a shop window
        panel(f, 0, 0, size, 9, 60, 52, 50, 1);
        if (age > .7f + .05f * c) panel(f, .3f, 1.4f, 3.7f, 6, 255, 226, 164, 1); else panel(f, .3f, 1.4f, 3.7f, 6, 60, 70, 88, 1);
        if (c == 2 || c == 6) panel(f, 1.4f, 1.4f, 2.6f, 3.6f, 150, 96, 70, 1);
    }
    if (c && c < 8) panel(f, 0, 6, size, 8.2f, (i & 1) ? awning[0] : 240, (i & 1) ? awning[1] : 236, (i & 1) ? awning[2] : 226, 1);
}
static void tower(const Front* f, int i, int size, int h, float r, float g, float b) {
    const float age = place_age[PLACE_CITY];
    const int windows = size > 4 ? 2 : 1;
    for (int v = 0; v < h; v += 20) panel(f, 0, v, size, v + 20 > h ? h : v + 20, r, g, b, .62f);
    if (f->zoom * size < 3) return;
    for (int v = 6; v + 3 < h; v += 5) {
        for (int w = 0; w < windows; w++) {
            if (rand01(i * 2 + w, v, 94) > .62f && age > 1.0f + 1.8f * rand01(i + w, v, 95)) {
                const float u = w * size / (float)windows + .3f * size / windows;
                panel(f, u, v, u + .42f * size / windows, v + 2.4f, 255, 214, 140, .85f);
            }
        }
    }
}
static void rack(const Front* f, int i, int size, int h, float r, float g, float b) {
    i = wrap_int(i, HOME_LAP / size);  // their place counts as his lap does
    const int left = (wrap_int(i * size / 4, 6) & 3) == 0;
    panel(f, 0, 0, size, h, r, g, b, .95f);
    if (left) panel(f, 0, 0, .5f, h, 92, 98, 118, 1); else panel(f, size - .5f, 0, size, h, 20, 21, 26, 1);
    panel(f, 0, h - 1.5f, size, h, 217, 119, 87, .95f);
    if (f->zoom <= 1.7f) return;
    for (int v = 2; v < h - 3; v += 3) {       // a server every three cells, its lights busy
        panel(f, left ? .5f : 0, v - .7f, left ? size : size - .5f, v - .1f, 14, 15, 20, 1);
        const int k = hash3(i, v, 96), period = 90 + (k >> 4 & 127), on = (hash3(i, v, (int)(pic.ms / period)) & 3) != 0;
        if (on && (k & 3) == 1) panel(f, .9f, v + .4f, 1.9f, v + 1.5f, 120, 232, 150, 1);
        if (on && (k & 3) == 2) panel(f, .9f, v + .4f, 1.9f, v + 1.5f, 110, 170, 240, 1);
        if (on && (k & 12) < 8) panel(f, 2.3f, v + .4f, 3.3f, v + 1.5f, 255, 180, 80, 1);
    }
}
static void wood(const Front* f, int i, int size, int h, float r, float g, float b) {
    const int w = wrap_int(i, 6);              // a panel is 6 blocks wide
    const float shade = .98f;
    for (int v = 0; v < h; v += 12) panel(f, 0, v, size, v + 12 > h ? h : v + 12, r, g, b, (w == 0 ? .62f : .92f) * shade);
    if (w) {
        panel(f, 0, 5, size, 6, 60, 34, 20, 1);
        panel(f, 0, 16, size, 17, 176, 116, 70, 1);
        panel(f, 0, 6, size, 6.8f, 164, 104, 62, .9f);
        if (w == 1) panel(f, 0, 6, .7f, 15, 64, 36, 22, 1);
        if (w == 5) panel(f, 3.3f, 6, 4, 15, 166, 108, 66, .9f);
        panel(f, 0, 19, size, 19.8f, 164, 104, 62, .9f);
        if (w == 1) panel(f, 0, 19, .7f, 40, 64, 36, 22, 1);
        if (w == 5) panel(f, 3.3f, 19, 4, 40, 166, 108, 66, .9f);
    }
    panel(f, 0, 0, size, 3, 66, 38, 24, 1);
    panel(f, 0, 17, size, 18.2f, 84, 50, 30, 1);
    panel(f, 0, 40, size, 43, 84, 50, 30, 1);
}

int light_block(const Block* b) {
    const int place = stages[b->kind >> 4].place;
    return place == PLACE_HOME ? block_kind(b) == K_RACK && town_since(AGE_OF_LIGHT, RACKS_X) : of_light(place);
}
// Up in the dark of the club, over its curtain and its lamps: a beam, and bricks nobody has cleaned.
static void club_above(const Front* f, int size, int h) {
    if (h <= CURTAIN_H) return;
    panel(f, 0, CURTAIN_H, size, h, BARE[0], BARE[1], BARE[2], .56f);
    panel(f, 0, CURTAIN_H + 9, size, CURTAIN_H + 13, BEAM[0], BEAM[1], BEAM[2], .8f);
}
// i: which block of its row it is, in the world's x.
void front_draw(const Block* b, int i, int size, float x, float zoom, float top, float bottom, float light) {
    const Front front = {x, zoom, top, bottom, b->full - b->h, light}, *f = &front;
    const float r = side_r(b), g = side_g(b), bl = side_b(b);
    const int h = b->full;
    const int light_there = light_block(b);
    i += stages[b->kind >> 4].base / size;     // in its own place
    switch (block_kind(b)) {
    case K_HOUSE:
        if (PLACES[stages[b->kind >> 4].place].inside) {
            RoomPanel p[ROOM_PANELS];
            const int n = room_panels(b, i, p);
            for (int k = 0; k < n; k++) panel(f, p[k].u0 * size, p[k].v0, p[k].u1 * size, p[k].v1, p[k].r, p[k].g, p[k].b, p[k].light);
            break;
        }
        if (light_there) house_of_light(f, i, size, h); else house(f, i, size, h, r, g, bl);
        break;
    case K_TOWER: tower(f, i, size, h, r, g, bl); break;
    case K_RACK:  if (light_there) rack_of_light(f, i, size, h); else rack(f, i, size, h, r, g, bl); break;
    case K_WOOD:  wood(f, i, size, h, r, g, bl); break;
    case K_BOARD:
        if (light_there) {
            beam(f, 0, 0, size, 7.2f, ABYSS, 16);
            beam(f, 0, 7.2f, size, 8, CYAN, 32);
            break;
        }
        panel(f, 0, 0, size, 8, r, g, bl, .95f);
        panel(f, 0, 7.2f, size, 8, 240, 240, 236, .95f);
        panel(f, 0, 0, size, .8f, 20, 20, 24, 1);
        break;
    case K_LED: {                              // its colours run along
        static const uint8_t colors[4][3] = {{217, 119, 87}, {236, 234, 226}, {217, 119, 87}, {106, 155, 204}};
        const uint8_t* c = colors[wrap_int(floor_int((i - pic.ms * .006f) / 5.f), 4)];
        if (light_there) {
            beam(f, 0, 0, size, h - 4, ABYSS, 16);
            beam(f, 0, h - 4, size, h - .8f, c, 32);
            break;
        }
        panel(f, 0, 0, size, h, r, g, bl, .9f);
        panel(f, 0, h - 4, size, h - .8f, c[0], c[1], c[2], 1);
        break;
    }
    case K_CURTAIN: {
        const int h = b->full < CURTAIN_H ? b->full : CURTAIN_H;
        const float swag = fabsf(wrap_int(i, 8) - 3.5f) * .55f;
        panel(f, 0, 0, size, h - 9 + swag, r, g, bl, .92f);
        panel(f, 0, h - 9 + swag, size, h - 1, r * 1.15f, g * 1.15f, bl * 1.15f, 1);
        panel(f, 0, h - 9.8f + swag, size, h - 9 + swag, 240, 190, 90, 1);
        panel(f, 0, h - 1.2f, size, h, 240, 190, 90, .9f);
        club_above(f, size, b->full);
        break;
    }
    case K_BRICK: {
        const int h = b->full < CURTAIN_H ? b->full : CURTAIN_H;
        panel(f, 0, 0, size, h, r, g, bl, .7f);
        if (zoom > 2) {
            for (int v = 0; v < h; v += 3) {
                const int odd = ((v / 3) + i) & 1;
                panel(f, 0, v, size, v + .5f, 46, 26, 24, .8f);
                panel(f, odd ? 0 : 2, v, odd ? .5f : 2.5f, v + 3, 46, 26, 24, .8f);
            }
        }
        club_above(f, size, b->full);
        break;
    }
    case K_PODIUM:
        panel(f, 0, 0, size, h, r, g, bl, .9f);
        panel(f, 0, h - 1, size, h, 240, 190, 90, 1);
        if (i & 1) panel(f, 1, h - 3.4f, 3, h - 1.6f, 255, 222, 150, 1);
        break;
    case K_DECK:                               // of the bridge, dark water under it
        panel(f, 0, h - 1.5f, size, h, r, g, bl, 1);
        panel(f, 0, h - 1.5f, .5f, h, r * .6f, g * .6f, bl * .6f, 1);
        if (h > 1) panel(f, 0, -2, size, h - 1.5f, 24, 48, 66, .8f);
        break;
    }
}
