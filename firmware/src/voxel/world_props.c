// Props: small pixel drawings of our own (tools/voxel/props.py) that stand in
// the world, one cell thick. And the guests of the jazz club.
#include "world_shapes.h"
#include "world_weather.h"

#include <string.h>

enum { GLOWS = 3, SNOWY = 4, SNOWY_SHADE = 8, DRY = 16 };

Prop* props;
int prop_count, prop_stage;
float prop_dye[3] = {1, 1, 1}, prop_built = 1, prop_worn, prop_air;
int prop_floats;
int prop_mirrored, prop_dark, prop_light, prop_lamplit;
struct On prop_on;
const Stage* prop_stood;
const uint8_t *prop_lit, *prop_hole;

// ---- Putting them somewhere

// What stands on a place comes with its wave and leaves as every place does
// (leaves_standing): 0 under the ground, 1 all the way up. x and z are the world's.
float stage_grown(int stage, float x, float z) {
    const float left = stage_standing(stage, x, z);
    if (!stage || left <= 0 || stages[stage].door) return left;
    const Stage* s = &stages[stage];
    const float dx = x - s->from_x, dz = z - s->from_z;
    const float u = ((pic.ms - s->t0) * .001f - sqrtf(dx * dx + dz * dz) / s->speed - .05f) / s->dur;
    return u < .42f ? 0 : left * overshoot((u - .42f) / .58f);
}
// The last that goes on a round glass while the land still lies whole around it, and the first that comes on it then.
float change_lasts(float x, float z) {
    if (!change.wave.tiled) return change_comes(x, z);
    const float dx = x - change.wave_x, dz = (z - LANE_Z) * change.wave.depth, beyond = change.wave_s / change.wave.per_cell - sqrtf(dx * dx + dz * dz);      // so many cells the edge of the land is beyond it
    return ease((beyond - (LASTS - 60)) * (1 / 60.0f));
}
float change_comes(float x, float z) {
    if (!change.on) return 1;
    const float u = change_risen(x, z), g = u < .42f ? 0 : overshoot((u - .42f) / .58f);
    return g <= .02f ? 0 : g;
}
float change_grown(float x, float z) {
    const float g = change.on ? change_comes(x, z) * change_stands(x - change.wave_x) : 1;
    return g <= .02f ? 0 : g;
}
static float grown(int stage, float x, float z) {
    const float g = change_grown(x, z);
    if (g <= 0) return 0;
    return stage_count > 1 ? g * (prop_stood ? stage_standing(stage, x, z) : stage_grown(stage, x, z)) : g;
}
// The light on what stands at x, z of that place.
static void light_there(const Stage* s, float x, float z, float* rgb) {
    for (int i = 0; i < 3; i++) rgb[i] = PLACES[s->place].light[0] > 0 ? 1 : day.tint[i];
    if (s->place == PLACE_HOME && lamp_count) lamp_light_white(x, z, rgb);
    if (PLACES[s->place].by_the_hour) day_light(z, rgb);
    if (PLACES[s->place].flood) flood_light(s->place, z, rgb);
    if (PLACES[s->place].lit) PLACES[s->place].lit(s, x, z, rgb);
}
static void insert(const Prop* p) {       // far to near
    int i = prop_count++;
    for (; i && props[i - 1].z < p->z; i--) props[i] = props[i - 1];
    props[i] = *p;
}
// Nothing is seen of what is between these two on the glass and no higher than that: a house is before it (house_covers).
static int covered(float x0, float x1, float top) {
    const float q = glass.focal / house_covers.z;
    return x0 > screen_x(house_covers.left, q) && x1 < screen_x(house_covers.right, q) && top > screen_y(COVERED_H, q);
}
static void put(int id, float x, float z, float h, float light, float scale, float up) {
    const Stage* s = &stages[prop_stage];
    const float far = z + LANE_Z + s->z - pic.cam_z;
    if (far < (pic.cam_z > 0 ? 5 : 30) || far > 400 || prop_count >= MAX_PROPS) return;
    x -= s->base;
    if (over_the_line(prop_stage, x, z + s->z)) return;
    const float zoom = glass.focal / far, sx = screen_x(x, zoom), half = (id < GUEST ? art_of(id).w : 56) * zoom * scale * .5f + 2;
    if (sx + half < glass.left || sx - half > glass.right) return;
    const float wind = 14 * zoom * scale, highest = id < GUEST ? screen_y(h + art_of(id).h * scale + 2, zoom) : 0;
    const int behind = house_covers.z > 0 && !s->door && far > house_covers.z + 2 && id < GUEST;
    int sides = 1 << (way_in.on && s->door && way_in.z > 1 ? IN_DOOR : ANYWHERE);
    if (way_in.on && !s->door && far > way_in.z + .1f) {  // of what stands behind the house nothing is in its door
        if (way_in.z < 5) return;
        const float q = glass.focal / way_in.z, left = screen_x(way_in.x + way_in.left, q), right = screen_x(way_in.x + way_in.right, q), roof = screen_y(way_in.roof, q);
        if (id == PROP_PUFF0) {
            if (screen_y(h, zoom) > roof && sx + half > left && sx - half < right) return;
        } else if (sx + half + wind > left && sx - half - wind < right) {
            if (id >= GUEST) return;
            sides = (sx - half - wind < left && !(behind && covered(sx - half - wind, left, highest))) << LEFT_OF_DOOR |
                    (sx + half + wind > right && !(behind && covered(right, sx + half + wind, highest))) << RIGHT_OF_DOOR | (highest < roof) << OVER_DOOR;
            if (!sides) return;
        }
    }
    if (behind && sides == 1 << ANYWHERE && covered(sx - half - wind, sx + half + wind, highest)) return;
    const float g = (prop_floats ? prop_floats == FLOATS_LAST ? change_lasts(x, far) : change_grown(x, far) : prop_on.high ? grown(prop_stage, prop_on.x - s->base, prop_on.z + LANE_Z) : grown(prop_stage, x, far)) * up;
    if (g <= 0) return;
    Prop p = {far, x, h, g, light, scale, {1, 1, 1}, id};
    if (s->place == PLACE_HOME && weather.cover > 0 && id < TOWN_PROP && WINTER_BARE[id]) p.bare = winter_leaves(x + s->base, z);
    light_there(s, x + s->base, z, p.tint);
    if (prop_stood) {
        const float u = ease((pic.ms - s->t0) / 700);
        float was[3];
        light_there(prop_stood, x + prop_stood->base, z, was);
        for (int i = 0; i < 3; i++) p.tint[i] = was[i] + (p.tint[i] - was[i]) * u;
    }
    static const float LAMPLIT[3] = {.86f, .88f, .98f};
    if (prop_lamplit) for (int i = 0; i < 3; i++) p.tint[i] = fmaxf(p.tint[i], LAMPLIT[i] * day.night);
    for (int i = 0; i < 3; i++) p.tint[i] *= prop_dye[i];
    p.built = prop_built;
    p.mirrored = prop_mirrored;
    p.dark = prop_dark;
    p.lit = prop_lit;
    p.hole = prop_hole;
    p.worn = prop_worn;
    p.air = prop_air;
    p.on = (int16_t)prop_on.high;
    if ((p.ghost = prop_light)) {      // it doesn't come up: it is written, from the ground
        p.built *= fminf(g, 1);
        p.grown = 1;
    }
    if (prop_worn > 0) {               // dust: paler and duller
        const float grey = (p.tint[0] + p.tint[1] + p.tint[2]) * (1 / 3.0f), k = .42f * prop_worn;
        for (int c = 0; c < 3; c++) p.tint[c] += (grey * (c == 1 ? .88f : .80f) - p.tint[c]) * k;
    }
    if (id >= TOWN_PROP && id < GUEST) for (int c = 0; c < 3; c++) p.tint[c] = fminf(p.tint[c], 1.12f);       // right under a lamp it would be white
    for (p.through = ANYWHERE; p.through <= OVER_DOOR; p.through++) if (sides >> p.through & 1 && prop_count < MAX_PROPS) insert(&p);
}
void prop_put_scaled(int id, float x, float z, float h, float light, float scale) { put(id, x, z, h, light, scale, 1); }
void prop_smoke(float x, float z, float h, float light, float size, float u) {
    const float was = prop_built;
    prop_built = fminf(u * 7, 1) * (1 - u) * (1 - .35f * u);
    put(PROP_PUFF0, x, z, h, light, size * (.55f + .9f * u), 1);
    prop_built = was;
}
void prop_put_part(int id, float x, float z, float h, float scale, float up) { put(id, x, z, h, 1, scale, up); }
void prop_put_grown(int id, float x, float z, float up) { put(id, x, z, 0, 1, 1, up); }
void prop_put_season(int id, int winter, float x, float z, float h, float light) {
    const float white = snow_at(x, z);
    if (white < .5f) put(id, x, z, h, light, 1, 1 - ease(2 * white));
    else if (winter != NO_PROP && !winter_taken(x, z)) put(winter, x, z, h, light, 1, ease(2 * white - 1));
}
void prop_put(int id, float x, float z, float h, float light) { prop_put_scaled(id, x, z, h, light, 1); }

// As much work as so many blocks. What is outside the glass is only read.
int prop_cost(const Prop* p) {
    if (p->id >= GUEST) return 80;
    const Art art = art_of(p->id < TOWN_PROP && p->bare >= 1 && WINTER_BARE[p->id] ? WINTER_BARE[p->id] : p->id);
    const float zoom = glass.focal / p->z, x = screen_x(p->x, zoom), half = art.w * .5f * p->scale * zoom + 1, seen = fminf(x + half, glass.right) - fmaxf(x - half, glass.left);
    return seen <= 0 ? 1 : (int)(art.runs * (.15f + .85f * fminf(seen / (2 * half), 1)));
}

// ---- Reading a drawing (tools/voxel/rows.py)

int next_run(Reading* q) {
    for (;;) {
        while (!q->left) {
            const Art* a = q->a;
            if (++q->row >= a->h) return 0;
            if (q->tops && q->row && a->rows[q->row] == a->rows[q->row - 1]) continue;       // the same as above: nothing of it is open
            q->at = a->bytes + a->rows[q->row];
            q->left = *q->at++;
            q->x = 0;
        }
        const int piece = *q->at++, ink = piece & 15, from = q->x;
        q->left--;
        q->x += (piece >> 4) + 1;
        if (!ink) continue;
        const uint8_t color = ink < 15 ? q->a->inks[ink - 1] : *q->at++;
        while (piece >> 4 == 15 && q->left && (*q->at & 15) == ink && (ink < 15 || q->at[1] == color)) {      // a long one is in several pieces
            q->x += (*q->at >> 4) + 1;
            q->at += ink < 15 ? 1 : 2;
            q->left--;
        }
        q->run = (Run){(uint8_t)q->row, (uint8_t)from, (uint8_t)q->x, color};
        return 1;
    }
}
// The next piece of the row above.
static inline void next_up(Reading* q) {
    if (!q->up_left) {
        q->up_gap = 1;
        q->up_end = 999;
        return;
    }
    const int piece = *q->up++;
    q->up_left--;
    q->up_gap = !(piece & 15);
    if ((piece & 15) == 15) q->up++;
    q->up_end += (piece >> 4) + 1;
}
int next_top(Reading* q) {
    q->tops = 1;
    for (;;) {
        if (q->from >= q->end) {
            const int row = q->row;
            if (!next_run(q)) return 0;
            q->from = q->run.from;
            q->end = q->run.to;
            if (q->row != row) {
                q->up_end = q->up_left = 0;
                if (q->row) {
                    q->up = q->a->bytes + q->a->rows[q->row - 1];
                    q->up_left = *q->up++;
                }
            }
        }
        while (q->up_end <= q->from) next_up(q);
        if (!q->up_gap) {
            q->from = q->up_end;
            continue;
        }
        int to = q->up_end;
        while (to < q->end) {          // as far as there is nothing above it
            next_up(q);
            if (!q->up_gap) break;
            to = q->up_end;
        }
        q->run.from = (uint8_t)q->from;
        q->run.to = (uint8_t)(to < q->end ? to : q->end);
        q->from = q->run.to;
        return 1;
    }
}

// ---- Drawing them

static float fogs[2][3];               // what the air adds to something that far away; each core has its own
#define FOG fogs[THIS_CORE]

static inline uint16_t prop_color(const Art* a, int c, float light, float add, const float* tint) {
    const uint8_t* rgb = a->rgb[c];
    const int glows = a->glow[c] & GLOWS;
    float r = rgb[0] + add, g = rgb[1] + add, b = rgb[2] + add;
    if (glows) {                     // lamps, fire, windows: they do not need the sun
        if (glows == GLOW_ALWAYS || day.night > .99f) return rgb565(r * light, g * light, b * light);
        const float u = day.night;     // by day the windows are glass
        r = (136 * tint[0]) * (1 - u) + r * u;
        g = (176 * tint[1]) * (1 - u) + g * u;
        b = (196 * tint[2]) * (1 - u) + b * u;
        return rgb565(r * light + FOG[0], g * light + FOG[1], b * light + FOG[2]);
    }
    return rgb565(r * light * tint[0] + FOG[0], g * light * tint[1] + FOG[1], b * light * tint[2] + FOG[2]);
}

// The same of something in the town: its lights may be out, and moss comes on what is open to the sky.
static inline uint16_t town_color(const Prop* p, const Art* a, const Run* r, float light, int open) {
    const int glows = a->glow[r->color] & GLOWS, out = glows && p->dark && !(p->lit && r->row >= p->lit[1] && r->row < p->lit[3] && r->from >= p->lit[0] && r->to <= p->lit[2]);
    if (glows && p->dark == 2) {       // goodnight
        const float k = night_window(!out, r->from / (float)a->w);
        return mix565(prop_color(a, r->color, light, 0, p->tint), rgb565(58 * light * p->tint[0] + FOG[0], 66 * light * p->tint[1] + FOG[1], 78 * light * p->tint[2] + FOG[2]), (int)(k * 32));
    }
    if (out) return rgb565(58 * light * p->tint[0] + FOG[0], 66 * light * p->tint[1] + FOG[1], 78 * light * p->tint[2] + FOG[2]);
    const uint16_t c = prop_color(a, r->color, open ? light * 1.1f : light, open ? 13 : 0, p->tint);
    if (!open || p->worn < .3f || glows || rand01(r->from, r->row, 126) > p->worn * 1.25f - .2f) return c;
    return mix565(c, rgb565(96 * light * p->tint[0] + FOG[0], 142 * light * p->tint[1] + FOG[1], 62 * light * p->tint[2] + FOG[2]), 24);
}

static inline uint16_t snow_color(const Prop* p, float light) {
    return rgb565(236 * light * snow_light(p, 0) + FOG[0], 240 * light * snow_light(p, 1) + FOG[1], 250 * light * snow_light(p, 2) + FOG[2]);
}

// Lies flat on the floor.
static void draw_flat(const Prop* p) {
    const int w = PROPS[p->id].w, h = PROPS[p->id].h;
    const float light = p->light * p->grown * .9f, left = p->x - w * .5f;
    const Art art = art_of(p->id);
    for (Reading q = reading(&art); next_run(&q);) {
        const Run* r = &q.run;
        const uint8_t* c = PROP_RGB[r->color];
        const float far = p->z + (h * .5f - r->row), near = far - 1, zoom1 = glass.focal / far, zoom0 = glass.focal / near;
        shape_trapezoid(screen_y(0, zoom1), screen_x(left + r->from, zoom1), screen_x(left + r->to, zoom1),
                        screen_y(0, zoom0), screen_x(left + r->from, zoom0), screen_x(left + r->to, zoom0),
                        rgb565(c[0] * light, c[1] * light, c[2] * light), SHAPE_FILL);
    }
}

// There is one Clawd who lives here, and he is the only one the camera knows.
// But a jazz club without a band is no jazz club: these are the others, on the
// official drawings too and with a body like his. Which drawing and what light:
// guest_put.
static void draw_guest(const Prop* p) {
    const int number = p->id - GUEST;
    Body* b = &guests[number];
    b->q = glass.focal / p->z;
    b->x = screen_x(p->x, b->q);
    b->ground = screen_y(p->h, b->q);
    b->feet = b->ground + (1 - p->grown) * 24 * b->q;
    b->turn = FRAME_SIDE[b->frame] * (b->mirrored ? -.01f : .01f);
    b->solid = 1;
    b->sharp = 1;
    b->moon = 0;
    b->shade = p->grown > .9f && (b->frame < ANIM_FRAMES[ANIM_BOAT] || b->frame >= ANIM_FRAMES[ANIM_BOAT + 1]) ? 18 : 0;        // it floats
    b->colors = CLAWD_565;
    body_read(b);
    body_shadow_behind(b);
    body_draw(b, number + 1);
}

// A prop that stands, on the screen.
typedef struct {
    float x, foot;                     // its left end, and the line it stands on
    float zoom, h;                     // h: rows of the drawing
    float sway;                        // in the wind, at the top
    float ground;                      // nothing of it below here
    float light;
    float left, top, right;            // nothing of it beyond: the glass, or the door it is seen through
    float not_yet;                     // the first of its rows that has been built
} Standing;
static inline float row_y(const Standing* s, float row) { return s->foot - (s->h - row) * s->zoom; }
static inline float row_sway(const Standing* s, float row) { return s->sway * (s->h - row) * (s->h - row) / (s->h * s->h); }
// Something on it that changes, in cells of the drawing.
static void dab(const Standing* s, float x0, float row0, float x1, float row1, float r, float g, float b) {
    if (row0 < s->not_yet) return;
    const float y0 = row_y(s, row0);
    float y1 = row_y(s, row1);
    if (y1 > s->ground) y1 = s->ground;
    if (y1 > y0 + .3f && y0 >= glass.top && y0 >= s->top) {
        const float air = haze(y0), k = s->light * air;
        shape_rect(fmaxf(s->x + x0 * s->zoom, s->left), y0, fminf(s->x + x1 * s->zoom, s->right), y1, rgb565(r * k, g * k, b * k));
    }
}
static void start_lights(const Standing* s) {
    const float t = pic.ms - player.act_ms, step = (t - RACE_LIGHTS_MS) / RACE_LIGHT_STEP_MS;
    const int waiting = player.act == ACT_RACE && !player.seg && t < RACE_GO_MS && step >= 0;
    const int lit = !waiting ? 0 : step > 5 ? 5 : (int)step;
    for (int i = 0; i < 5; i++)
        for (int j = 0; j < 2; j++)
            dab(s, 10 + 8 * i, 12.5f + 5 * j, 14 + 8 * i, 16.5f + 5 * j, i < lit ? 255 : 52, i < lit ? 44 : 40, i < lit ? 36 : 44);
}
// The coloured lamps of Advent: under the eaves of the cottage, on his fence and
// in the tree. One after the other they are lit at dusk, and the light goes round.
static void lamp(const Standing* s, int i, float on, float x, float row, float w, float h) {
    static const uint8_t colors[4][3] = {{236, 110, 78}, {110, 165, 235}, {250, 196, 90}, {120, 190, 103}};
    const uint8_t* c = colors[i & 3];
    if (on <= 0) return;
    const float k = ((i + (int)(pic.ms / 600)) & 3 ? 1.1f : .66f) / fmaxf(s->light, .01f);
    dab(s, x, row, x + w, row + h, fminf(c[0] * k, 255 / s->light), fminf(c[1] * k, 255 / s->light), fminf(c[2] * k, 255 / s->light));
}
static void town_lamps(const Standing* s, const int8_t* from, const int8_t* to) {
    for (int i = 0; i < 9; i++) lamp(s, i, weather.lamps * 9 - i, from[0] + i * (to[0] - from[0]) * .125f, from[1], 1.7f, 1.8f);
}
static void fence_lamps(const Standing* s) {
    for (int i = 0; i < 6; i++) lamp(s, i, weather.lamps * 9 - i, 3 + i * 4, 3.6f + (i & 1), 1.6f, 1.6f);
}
static void tree_lamps(const Standing* s, const Prop* p) {
    static const uint8_t at[14][2] = {{9, 8}, {11, 11}, {7, 13}, {13, 15}, {9, 16}, {5, 19}, {11, 19}, {15, 21}, {8, 23}, {4, 25}, {12, 25}, {17, 27}, {7, 28}, {14, 28}};
    static const uint8_t balls[3][3] = {{206, 70, 56}, {250, 196, 90}, {240, 236, 226}};
    const float sway = s->sway;
    for (int i = 0; i < 14; i++) {
        const float x = at[i][0], row = at[i][1];
        Standing here = *s;
        here.x += sway * (s->h - row) * (s->h - row) / (s->h * s->h);
        const float on = weather.lamps * 14 - i;
        if (on > 0) lamp(&here, i, on, x, row, 1.7f, 1.7f);
        else dab(&here, x, row, x + 1.7f, row + 1.7f, balls[i % 3][0] * p->tint[0], balls[i % 3][1] * p->tint[1], balls[i % 3][2] * p->tint[2]);
    }
}

// Snow on the roof of something in the town: so many rows of it, ragged while there is little.
static int snow_so_far(int rows, int id, const Run* r) {
    const float edge = rows * clampf(weather.cover * 1.5f - .25f, 0, 1) - r->row;
    if (edge <= 0 || (edge < 1.5f && edge <= 1.5f * rand01(r->from / 3, id, 78))) return 0;
    return (r->from / 2 + r->row) & 3 ? 1 : 2;
}
// How much of a piece of the crown is still there while a tree loses its
// leaves: they go one by one, each to its own middle.
static inline float leaf(const Run* r, float gone) { return 1 - clampf((gone * 1.3f - rand01(r->from, r->row, 80)) * 3.3f, 0, 1); }
// What a drawing is made of: few colours, and hardly ever another light from one row to the next.
typedef struct {
    float light;
    int turn;                          // of the colours known, 1 to 255: another light, and none of them is
    uint16_t color[256], snow[5];
    uint8_t known[256], snows;
} Mixed;
static Mixed mixed[2];                 // each core has its own
static inline void mixed_for(Mixed* m, float light) {
    if (light == m->light) return;
    m->light = light;
    m->snows = 0;
    if (++m->turn > 255) {
        memset(m->known, 0, sizeof(m->known));
        m->turn = 1;
    }
}
static inline void mixed_new(Mixed* m) { m->light = -1; }
// What a thing of light has of its colour: how bright it is, and a little of it.
void color_of_light(const uint8_t* c, float light, float* rgb) {
    const float u = sqrtf((c[0] * .30f + c[1] * .59f + c[2] * .11f) * (1 / 255.0f));
    rgb[0] = (8 + 86 * u + .25f * c[0]) * light;
    rgb[1] = (62 + 140 * u + .20f * c[1]) * light;
    rgb[2] = (128 + 105 * u + .12f * c[2]) * light;
}
static uint16_t light_color(const uint8_t* c, float light) {
    float rgb[3];
    color_of_light(c, light, rgb);
    return rgb565(rgb[0], rgb[1], rgb[2]);
}
// open: seen from above
static inline uint16_t mixed_color(Mixed* m, const Prop* p, const Art* a, const Run* r, int ours, int open) {
    if (!ours && ((p->lit && a->glow[r->color] & GLOWS) || (open && p->worn >= .3f))) return town_color(p, a, r, m->light, open);      // here it matters where it is
    if (m->known[r->color] != m->turn) {
        m->known[r->color] = m->turn;
        m->color[r->color] = p->ghost ? light_color(a->rgb[r->color], m->light) : !ours ? town_color(p, a, r, m->light, open) : prop_color(a, r->color, open ? m->light * 1.1f : m->light, open ? 13 : 0, p->tint);
    }
    return m->color[r->color];
}
static const float SNOW_LIGHT[5] = {1.02f, .93f, .95f, .84f, 1.04f};
static inline uint16_t mixed_snow(Mixed* m, const Prop* p, int which) {
    if (!(m->snows >> which & 1)) {
        m->snows |= 1 << which;
        m->snow[which] = snow_color(p, m->light * SNOW_LIGHT[which]);
    }
    return m->snow[which];
}

// Snow on an open top, twice as thick as the top. 0: none yet.
static inline int snow_top(Mixed* m, const Prop* p, const Art* a, const Run* r, float y, float x0, float x1, float lean, float zoom, float ends) {
    const float snow = a->glow[r->color] & (GLOWS | DRY) ? 0 : snow_cap(r);
    if (snow <= 0) return 0;
    uint16_t color = mixed_snow(m, p, 4);
    if (snow < 1) color = mix565(prop_color(a, r->color, m->light * 1.1f, 13, p->tint), color, (int)(snow * 32));
    shape_trapezoid(fmaxf(y - (.42f + .53f * snow) * zoom, ends), x0 + lean, x1 + lean, y, x0, x1, color, SHAPE_FILL);
    return 1;
}
// A drawing on what stands there. gone: of its leaves.
#define FADE_ROWS 4
// Of the front of a house one walks up to. So near its rows are large, and high up they would go dark one by one.
// white: how much of it is under snow, and which of its colours that has there.
static uint16_t wall_color(const Prop* p, const Art* a, const Run* r, float light, float white, int which) {
    const uint16_t snow = white > 0 ? snow_color(p, light * SNOW_LIGHT[which]) : 0;
    if (white >= 1) return snow;
    const uint16_t c = town_color(p, a, r, light, 0);
    return white > 0 ? mix565(c, snow, (int)(white * 32)) : c;
}
static void wall(const Prop* p, const Art* a, const Run* r, const Standing* s, float x0, float y0, float x1, float y1, float white, int which) {
    const float even = glass.quiet_from + 1 / glass.quiet_step;
    for (; y0 < even && y0 < y1; y0 += FADE_ROWS) {
        const float air = haze(y0);
        shape_rect(x0, y0, x1, fminf(y0 + FADE_ROWS, y1), wall_color(p, a, r, s->light * air, white, which));
    }
    if (y0 < y1) shape_rect(x0, y0, x1, y1, wall_color(p, a, r, s->light, white, which));
}
static void draw_drawing(const Prop* p, int id, const Standing* s, float gone) {
    const Art art = art_of(id);
    const uint8_t* const hole = p->hole;
    const int behind = p->z >= pic.z && !change.on;       // him
    const int ours = id < TOWN_PROP, snowed = weather.cover <= 0 || p->ghost ? 0 : ours ? SNOW_ON_PROP[id] : TOWN_ART[id - TOWN_PROP].snow, roofs = snowed > 1 || (snowed && ours && SNOW_WHERE_LIT[id]);
    const int not_yet = p->built >= 1 ? 0 : (int)(art.h * (1 - p->built) + .5f);      // rows
    Mixed* const m = &mixed[THIS_CORE];
    const float ends = glass.top;
    // What is the same for all of a row.
    int row = -1, seen = 0;
    float y0 = 0, y1 = 0, air = 1, sway = 0;
    mixed_new(m);
    if (!p->ghost) for (Reading q = reading(&art); next_top(&q);) {             // its open tops, leaning to the middle
        const Run* r = &q.run;
        if (r->row != row) {
            row = r->row;
            y0 = row_y(s, row);
            if ((seen = row >= not_yet && !(y0 > s->ground || y0 < ends || y0 < s->top))) {
                air = haze(y0);
                sway = row_sway(s, row);
                mixed_for(m, s->light * air);
            }
        }
        if (!seen || (hole && r->row >= hole[2] && r->row < hole[3] && r->to > hole[0] && r->from < hole[1])) continue;
        float x0 = s->x + (p->mirrored ? art.w - r->to : r->from) * s->zoom + sway, x1 = s->x + (p->mirrored ? art.w - r->from : r->to) * s->zoom + sway;
        if (gone > 0) {
            if (is_bark(r->color)) continue;
            const float in = (x1 - x0) * .5f * (1 - leaf(r, gone));
            x0 += in;
            x1 -= in;
            if (x1 - x0 < .5f) continue;
        }
        if (x1 <= s->left || x0 >= s->right || (behind && x0 >= him->hides[0] + s->zoom && x1 <= him->hides[2] - s->zoom && y0 - s->zoom >= him->hides[1] && y0 <= him->hides[3])) continue;
        x0 = fmaxf(x0, s->left);
        x1 = fminf(x1, s->right);
        const float lean = (x0 < CENTER ? .4f : -.4f) * s->zoom;
        if (snowed && (!ours || snow_stays(id, r)) && snow_top(m, p, &art, r, y0, x0, x1, lean, s->zoom, ends)) continue;
        shape_trapezoid(fmaxf(y0 - .42f * s->zoom, ends), x0 + lean, x1 + lean, y0, x0, x1, mixed_color(m, p, &art, r, ours, 1), SHAPE_FILL);
    }
    row = -1;
    mixed_new(m);
    // A wall is the same row again and again: in one piece, unless something makes each of them another.
    const int in_one = !snowed && !hole && !p->lit && gone <= 0 && s->sway == 0 && !not_yet;
    for (Reading q = reading(&art); next_run(&q);) {             // and its front
        const Run* r = &q.run;
        if (r->row != row) {
            row = r->row;
            y0 = row_y(s, row);
            y1 = row_y(s, row + 1);
            if (hole && y1 > ends) y0 = fmaxf(y0, ends);
            if ((seen = row >= not_yet && !(y0 >= s->ground || y1 <= ends || fminf(y1, s->ground) <= s->top))) {
                y1 = fminf(y1, s->ground);
                y0 = fmaxf(y0, s->top);
                air = haze(y0);
                sway = row_sway(s, row);
                mixed_for(m, s->light * air);
                if (in_one && air == 1 && row + 1 < art.h && art.rows[row + 1] == art.rows[row]) {
                    while (row + 1 < art.h && art.rows[row + 1] == art.rows[row]) row++;
                    q.row = row;
                    y1 = fminf(row_y(s, row + 1), s->ground);
                }
            }
        }
        if (!seen) continue;
        // as the piece beside it has it, or there is a crack between the two
        float x0 = s->x + (p->mirrored ? art.w - r->to : r->from) * s->zoom + sway, x1 = s->x + (p->mirrored ? art.w - r->from : r->to) * s->zoom + sway;
        if (gone > 0) {
            if (is_bark(r->color)) continue;
            const float in = (x1 - x0) * .5f * (1 - leaf(r, gone));
            x0 += in;
            x1 -= in;
            if (x1 - x0 < .5f) continue;
        }
        if (x1 <= s->left || x0 >= s->right || (behind && x0 >= him->hides[0] && x1 <= him->hides[2] && y0 >= him->hides[1] && y1 <= him->hides[3])) continue;
        x0 = fmaxf(x0, s->left);
        x1 = fminf(x1, s->right);
        if (hole && r->row >= hole[2] && r->row < hole[3] && r->to > hole[0] && r->from < hole[1]) {       // to the left and the right of it is wall
            const float left = s->x + hole[0] * s->zoom, right = s->x + hole[1] * s->zoom;
            if (x0 < left) wall(p, &art, r, s, x0, y0, left, y1, 0, 0);
            if (x1 > right) wall(p, &art, r, s, right, y0, x1, y1, 0, 0);
            continue;
        }
        const int lies = snowed && !ours ? art.glow[r->color] & (SNOWY | SNOWY_SHADE) : 0;       // the drawing says where
        // from the ridge down
        const float white_so_far = !lies ? 0 : weather.cover >= 1 ? 1 : clampf((weather.cover * 1.32f - .15f - .4f * rand01(r->from, r->row, 81) - .6f * fminf(r->row * 1.6f / art.h, 1)) * 50, 0, 1);
        const int which = lies & SNOWY_SHADE ? 3 : (r->from / 2 + r->row) & 3 ? 0 : 2;
        const int white = !roofs || lies ? 0 : ours ? snow_roof(id, r) : art.glow[r->color] ? 0 : snow_so_far(snowed, id, r);
        if (hole && y1 - y0 > FADE_ROWS) {
            wall(p, &art, r, s, x0, y0, x1, y1, white ? 1 : white_so_far, white ? white > 1 : which);
            continue;
        }
        if (white_so_far > 0) {
            const uint16_t snow = mixed_snow(m, p, which);
            shape_rect(x0, y0, x1, y1, white_so_far >= 1 ? snow : mix565(mixed_color(m, p, &art, r, ours, 0), snow, (int)(white_so_far * 32)));
            continue;
        }
        if (p->ghost) {
            shape_add((int)(y0 + .5f), (int)(y1 + .5f), x0, x1, 0, 0, r->row == not_yet && not_yet ? rgb565(214, 255, 255) : mixed_color(m, p, &art, r, ours, 0), art.rgb[r->color][1] > 200 ? SHAPE_FILL : SHAPE_VEIL);
            continue;
        }
        shape_rect(x0, y0, x1, y1, white ? mixed_snow(m, p, white > 1) : mixed_color(m, p, &art, r, ours, 0));
    }
}


// What is written on the sign beside his house (town_sign), as large as it can be.
static int glyph(char c) {             // 3 x 5, a bit each, the top left one the highest
    static const uint16_t digits[10] = {075557, 026227, 071747, 071717, 055711, 074717, 074757, 071222, 075757, 075717};
    if (c >= '0' && c <= '9') return digits[c - '0'];
    switch (c) {
    case 'r': return 065655;
    case 'e': return 074647;
    case 's': return 034216;
    case 't': return 072222;
    case '%': return 051245;
    }
    return 0;
}
static void sign_figures(const Standing* s, const Prop* p, const TownInk* ink, const int8_t* at, float edge) {
    char says[SIGN_ROOM];
    const int n = town_sign(says, &told);
    if (!n) return;                    // nobody knows: it is empty
    const float wide = n * 4 - 1, big = fminf(SIGN_DOT, (SIGN_W - 4) / wide), dot = ink->dots ? .80f * big : 1, worn = 1 - town.care;
    float x = at[0] + (SIGN_W - wide * big) * .5f, light = ink->glows ? 1 : 1 - .3f * worn;
    if (ink->glows && rand01((int)(pic.ms / 110), 1, 121) < worn * .24f) light = .45f;         // a loose contact
    if (told.stale & 1) light *= .7f;
    const float top = at[1] + (SIGN_H - 5 * big) * .5f;
    float r = ink->rgb[0] * light, g = ink->rgb[1] * light, b = ink->rgb[2] * light;
    if (!ink->glows) r *= p->tint[0], g *= p->tint[1], b *= p->tint[2];
    r = fminf(r, 255), g = fminf(g, 255), b = fminf(b, 255);
    for (const char* c = says; *c; c++, x += 4 * big) {
        const int bits = glyph(*c), dots = ink->dots ? (int)big : 1;
        for (int row = 0; row < 5; row++)
            for (int k = 0; k < 3; k++) {
                if (!(bits >> (14 - row * 3 - k) & 1)) continue;
                const int from = k;
                if (!ink->dots) while (k < 2 && bits >> (13 - row * 3 - k) & 1) k++;
                Standing here = *s;
                here.x += row_sway(s, top + row * big);
                for (int j = 0; j < dots; j++)
                    for (int i = 0; i < dots; i++) {
                        const float x0 = x + from * big + i, y0 = top + row * big + j;
                        dab(&here, x0 - edge, y0 - edge, x0 + (ink->dots ? dot : (k - from + 1) * big) + edge, y0 + (ink->dots ? dot : big) + edge, r, g, b);
                    }
            }
    }
}
static void sign_written(const Standing* s, const Prop* p, const TownInk* ink, const int8_t* at) {
    static const TownInk deep = {{18, 62, 104}, 1, 0};       // light in the air can be read by day and before snow with it
    if (ink == &TOWN_INK[TOWN_AGES - 1]) sign_figures(s, p, &deep, at, .8f);
    sign_figures(s, p, ink, at, 0);
}

// One can see through it, the more the older it is: built says how much of it is left.
static void draw_smoke(const Prop* p) {
    const int covers = (int)(p->built * 17 + .5f);
    if (!covers) return;
    const float zoom = glass.focal / p->z, size = 3 * p->scale * zoom, x = screen_x(p->x, zoom), y = screen_y(p->h, zoom), light = 214 * p->light * distance_light(p->z);
    const uint16_t c = rgb565(fminf(light * p->tint[0], 255), fminf(light * p->tint[1], 255), fminf(light * 1.03f * p->tint[2], 255));
    static const float rows[3][3] = {{1, .74f, .30f}, {.74f, .26f, .50f}, {.26f, 0, .32f}};         // round, in three: from, to, half as wide
    for (int i = 0; i < 3; i++) shape_add((int)(y - rows[i][0] * size + .5f), (int)(y - rows[i][1] * size + .5f), x - rows[i][2] * size, x + rows[i][2] * size, 0, 0, c, SHAPE_SMOKE + covers);
}

// Where it can be seen: all over the glass, or only through a door or beside it (Prop.through).
typedef struct { float left, top, right, foot; } Seen;
static Seen seen_in(const Prop* p) {
    Seen s = {glass.left, -1e9f, glass.right, 1e9f};
    if (!p->through) return s;
    const float q = glass.focal / way_in.z, left = screen_x(way_in.x + way_in.left, q), right = screen_x(way_in.x + way_in.right, q), over = screen_y(way_in.foot + way_in.top, q);
    if (p->through == LEFT_OF_DOOR) s.right = fminf(s.right, left);
    else if (p->through == RIGHT_OF_DOOR) s.left = fmaxf(s.left, right);
    else {
        s.left = fmaxf(s.left, left);
        s.right = fminf(s.right, right);
        if (p->through == OVER_DOOR) s.foot = over;
        else s.top = over;
    }
    return s;
}
void prop_draw(const Prop* p) {
    const int id = p->id, monument = id == PROP_STONE;
    const Seen seen = seen_in(p);
    if (id >= GUEST || id == PROP_PUFF0 || id == PROP_CHALK) {         // these have no Standing, which keeps the others there
        if (p->through) shapes_within(seen.left, seen.top, seen.right, seen.foot);
        if (id >= GUEST) draw_guest(p);
        else if (id == PROP_PUFF0) draw_smoke(p);
        else draw_flat(p);
        if (p->through) shapes_anywhere();
        return;
    }
    const float zoom = glass.focal / p->z;
    Standing s;
    s.zoom = zoom * p->scale;
    const Art art = art_of(id);
    const TownArt* of_town = id >= TOWN_PROP ? &TOWN_ART[id - TOWN_PROP] : 0;
    s.h = art.h;
    Prop stone;
    if (monument) {                    // warm lamps and a blue night make grey granite purple
        const float grey = (p->tint[0] + p->tint[1] + p->tint[2]) * (1 / 3.0f), k = .85f * day.night;
        stone = *p;
        for (int i = 0; i < 3; i++) stone.tint[i] += (grey * (.96f + .04f * i) - stone.tint[i]) * k;
        p = &stone;
    }
    s.x = screen_x(p->x, zoom) - art.w * .5f * s.zoom;
    // How far it has to come up. What hangs on a wall comes up with the wall.
    const int on_wall = id == PROP_TAPE;
    const float way = on_wall ? 50 : p->on ? p->on + 3 : p->h > 0 ? p->h + s.h * p->scale + 6 : s.h * p->scale + 3;
    s.foot = screen_y(p->h - (1 - p->grown) * way, zoom);
    s.sway = (of_town ? of_town->sway : PROP_SWAY[id]) * .1f;
    // The wind has whole waves in 4096 cells, by which all x go back now and then (world.c tick).
    if (s.sway > 0) s.sway = (s.sway * (sine(pic.ms / 3100 + p->x * (45 / 4096.0f)) + .4f * sine(pic.ms / 1300 + p->x * (123 / 4096.0f))) + ground_nod(p->x, p->z)) * s.zoom;
    const int sign = of_town && TOWN_MARKS[of_town->marks][MARK_TEXT][0] != NO_MARK ? town_is(id, TOWN_SIGN) : -1;
    if (sign >= 0) s.sway = clampf(.72f - town.care, 0, .6f) * 9 * s.zoom;         // it leans
    const float aside = 14 * s.zoom;   // what the wind does with it, and snow and light on it
    if (s.x - aside > glass.right || s.x + art.w * s.zoom + aside < glass.left) return;
    s.left = seen.left;
    s.top = seen.top;
    s.not_yet = p->built >= 1 ? 0 : s.h * (1 - p->built);
    s.right = seen.right;
    s.ground = fminf(stage_top()->place == PLACE_SKY ? glass.bottom : screen_y(p->h < 0 ? p->h : 0, zoom), seen.foot);
    s.light = distance_light(p->z) * (1 - p->air);
    const float air = (1 - s.light) * pic.sky;
    for (int k = 0; k < 3; k++) FOG[k] = day.fog[k] * air;
    s.light *= p->light;

    if (p->hole) door_leaf(p);
    if (p->bare > 0) draw_drawing(p, WINTER_BARE[id], &s, 0);
    if (p->bare < 1) draw_drawing(p, id, &s, p->bare);
    if (weather.lamps > 0 && town_is(id, TOWN_FENCE) >= 0) fence_lamps(&s);
    if (of_town && TOWN_MARKS[of_town->marks][MARK_BLINK][0] != NO_MARK && (int)(turns_of(1800) * 2) & 1) dab(&s, TOWN_MARKS[of_town->marks][MARK_BLINK][0], TOWN_MARKS[of_town->marks][MARK_BLINK][1], TOWN_MARKS[of_town->marks][MARK_BLINK][0] + 1, TOWN_MARKS[of_town->marks][MARK_BLINK][1] + 1, 255, 70, 50);
    if (id == PROP_FIR) tree_lamps(&s, p);
    if (sign >= 0) sign_written(&s, p, &TOWN_INK[sign], TOWN_MARKS[of_town->marks][MARK_TEXT]);
    if (of_town && weather.lamps > 0 && TOWN_MARKS[of_town->marks][MARK_EAVES][0] != NO_MARK) town_lamps(&s, TOWN_MARKS[of_town->marks][MARK_EAVES], TOWN_MARKS[of_town->marks][MARK_EAVES_END]);
    if (id == PROP_GANTRY) start_lights(&s);
}