// The two bars, 0 the session and 1 the week: a track, a fill, Fable's part of
// the week inside it, and the line where an even pace would be. The same as on
// the other screens (ui.cpp make_bar, pace.h, fable.h), only that here the
// values walk to where they belong. On a round panel they are bent round the
// edge, on any other they lie under the world. They are painted onto the
// background, a hundredth at a time, and only where something has changed.
//
// The meters of a round panel have the same two rings (world_dial.h, ui_round.cpp),
// painted a row at a time: vg_rings_row. Everything here works on either's.
#include "world_internal.h"
#include "world_dial.h"
#include <stdlib.h>
#include <string.h>

#define END_R 6.0f                     // how round the ends are, unless the bar is a small one
#define SWEEP_DONE 104                 // VgBar.sweep once the new colour is everywhere
#define ALL_ROUND 6.2831853f
#define STEP .0628318531f              // a hundredth of the way round
#define CLOSED .0144f                  // rings with nothing in their opening: 3 pixels to either side of the top

enum { TRACK, FABLE = 4, PACE = 5 };   // in the palette; 1 to 3 are the levels
enum { P_TRACK, P_FILL, P_FILL_BEFORE, P_FABLE };      // in the plain colours
#define THEME {{31, 31, 30}, {120, 140, 93}, {217, 119, 87}, {192, 57, 43}, {151, 117, 199}, {250, 249, 245}}   // the default one

static VgRings* own;                   // the world's

Piece* pieces;
int piece_count;

void piece_add(int x0, int y0, int x1, int y1) {
    if (piece_count >= MAX_PIECES) return;
    x0 = x0 < 0 ? 0 : x0 & ~1;         // the panels take only even pixels
    y0 = y0 < 0 ? 0 : y0 & ~1;
    x1 = (x1 + 1) & ~1;
    y1 = (y1 + 1) & ~1;
    if (x1 > glass.w) x1 = glass.w;
    if (y1 > glass.h) y1 = glass.h;
    if (x1 <= x0 || y1 <= y0) return;
    const Piece p = {(int16_t)x0, (int16_t)y0, (int16_t)(x1 - x0), (int16_t)(y1 - y0)};
    pieces[piece_count++] = p;
}
int vg_dirty(int* x, int* y, int* w, int* h) {
    if (change.whole) piece_count = 0;                 // nobody sees them yet, and then all of the background is new
    if (!piece_count) return 0;
    const Piece* p = &pieces[--piece_count];
    *x = p->x;
    *y = p->y;
    *w = p->w;
    *h = p->h;
    sent_over(p->x, p->y, p->w, p->h);
    return 1;
}
void bars_open(VgRings* room) {
    static const uint8_t theme[6][3] = THEME;
    own = room;
    if (!own) return;
    own->opens = layout.open * (ALL_ROUND / 360);
    for (int r = 0; r < 2; r++) {
        memcpy(own->palette[r], theme, sizeof(theme));
        memset(own->palette[r][TRACK], layout.round ? 31 : 42, 3);
    }
}
void vg_rings_colours(VgRings* g, int r, const uint32_t rgb[6]) {
    uint8_t now[6][3];
    for (int i = 0; i < 6; i++) {
        now[i][0] = rgb[i] >> 16;
        now[i][1] = rgb[i] >> 8;
        now[i][2] = rgb[i];
    }
    if (!memcmp(now, g->palette[r], sizeof(now))) return;
    memcpy(g->palette[r], now, sizeof(now));
    memset(g->changed[r], 1, sizeof(g->changed[r]));
}
void vg_colours(const uint32_t rgb[6]) { for (int r = 0; r < 2; r++) vg_rings_colours(own, r, rgb); }

// ---- The values walk

static void changed_between(VgRings* g, int r, float a, float b) {
    int first = (int)(fminf(a, b) - 1.4f), last = (int)(fmaxf(a, b) + 1.4f);
    if (first < 0) first = 0;
    if (last > 99) last = 99;
    for (int i = first; i <= last; i++) g->changed[r][i] = 1;
}
static void walk(VgRings* g, int r, float* v, float to) {
    if (*v == to) return;
    const float from = *v, d = to - from, step = clampf(fabsf(d) * .11f, .12f, 2.4f);
    *v = fabsf(d) <= step ? to : from + (d > 0 ? step : -step);
    changed_between(g, r, from, *v);
}
// They are open for the clock. When there is none (it is switched off, or nobody
// has said yet what time it is) they close.
static inline float opening(const VgRings* g, const VgNow* n) { return n->clock[0] || !g->opens ? g->opens : CLOSED; }
static void open_so_far(VgRings* g, float open) {
    if (g->open == open) return;
    g->open = open;
    g->all = 1;
    if (g == own) glass_opens(open);
}
static inline float turn_at(const VgRings* g, float at) { return g->open + at * .01f * (ALL_ROUND - 2 * g->open); }        // from the top, so many hundredths along
// Where they belong.
static VgBar target(const VgNow* n, int r) {
    VgBar b = {0};
    b.fill = (int)clampf(n->used[r], 0, 100);
    b.pace = n->pace[r] < 0 ? -9 : (int)(clampf(n->pace[r], 0, 100) * 2 + .5f) * .5f;
    b.level = n->level[r] < 1 ? 1 : n->level[r];
    if (r && n->fable > 0) {           // Fable's own limit is half of the week's
        const float share = (n->fable > 100 ? 100 : n->fable) * .5f;
        b.fable = b.fill - share <= 1.5f || share > b.fill ? b.fill : (int)(share + .5f);
    }
    return b;
}
void vg_rings_set(VgRings* g, const VgNow* n) {
    open_so_far(g, opening(g, n));
    memset(g->changed, 1, sizeof(g->changed));
    for (int r = 0; r < 2; r++) {
        g->bar[r] = target(n, r);
        g->bar[r].level_before = g->bar[r].level;
        g->bar[r].sweep = SWEEP_DONE;
    }
}
void bars_window(void) { glass_opens(own->open); }
void bars_reset(void) { vg_rings_set(own, &told); }
// Nobody sees them just now: they don't walk, they are there.
void bars_catch_up(void) {
    open_so_far(own, opening(own, &told));
    for (int r = 0; r < 2; r++) {
        VgBar *b = &own->bar[r], to = target(&told, r);
        to.level_before = to.level;
        to.sweep = SWEEP_DONE;
        if (to.fill != b->fill) changed_between(own, r, to.fill, b->fill);
        if (to.fable != b->fable) changed_between(own, r, to.fable, b->fable);
        if (to.pace != b->pace) changed_between(own, r, to.pace, b->pace);
        if (to.level != b->level || b->sweep < SWEEP_DONE) memset(own->changed[r], 1, sizeof(own->changed[r]));
        *b = to;
    }
}
void bars_tick(void) { vg_rings_tick(own, &told); }
void vg_rings_tick(VgRings* g, const VgNow* n) {
    const float still = opening(g, n) - g->open, far = clampf(fabsf(still) * .11f, .006f, 1);
    open_so_far(g, fabsf(still) <= far ? g->open + still : g->open + (still > 0 ? far : -far));
    for (int r = 0; r < 2; r++) {
        VgBar* b = &g->bar[r];
        const VgBar to = target(n, r);
        const int all_fable = b->fable == b->fill;
        walk(g, r, &b->fill, to.fill);
        if (all_fable && to.fable == to.fill) b->fable = b->fill; else walk(g, r, &b->fable, to.fable);
        if (b->fable > b->fill) b->fable = b->fill;

        const float pace = to.pace;
        if (pace >= 0 && b->pace >= 0 && fabsf(pace - b->pace) > 1.5f) walk(g, r, &b->pace, pace);
        else if (pace != b->pace) {
            changed_between(g, r, pace, b->pace);
            b->pace = pace;
        }

        if (to.level != b->level && b->sweep >= SWEEP_DONE) {
            b->level_before = b->level;
            b->level = to.level;
            b->sweep = -4;
        }
        if (b->sweep < SWEEP_DONE) {
            const float from = b->sweep - 4;
            b->sweep += 2;
            if (from < b->fill + 1) changed_between(g, r, from, b->sweep + 4); else b->sweep = SWEEP_DONE;
        }
    }
}

// ---- Painting

// How far inside a bar with round ends: a and b to its ends, d to the nearer
// side.
static inline float inside(float end_r, float a, float b, float d) {
    const float r = fminf(end_r, (a + b) * .5f), e = fminf(a, b);
    return e < r && d < r ? r - sqrtf((r - e) * (r - e) + (r - d) * (r - d)) : fminf(e, d);
}
// k of a colour over c. Squared, so that the light is mixed and not the
// numbers.
static inline void over(float c[3], const uint8_t rgb[3], float k) {
    if (k <= 0) return;
    for (int j = 0; j < 3; j++) c[j] += (rgb[j] * (float)rgb[j] - c[j]) * k;
}
static inline float dimmed(const VgRings* g) { return g->stale ? .45f : 1; }
static inline uint16_t stale565(const VgRings* g, float red, float green, float blue) {
    const float k = dimmed(g), rest = 1 - k;
    return rgb565(red * k + g->ground[0] * rest + 4, green * k + g->ground[1] * rest + 2, blue * k + g->ground[2] * rest + 4);
}
// A point of bar r: a along it, d from its nearer side; len: how long it is
// there. Which of the plain colours it has, or MIXED: then it has the light c,
// and covers so much of its pixel.
enum { MIXED = -1, NOTHING = -2 };
static int bar_point(const VgRings* g, int r, float a, float len, float d, float c[3], float* cover) {
    if (g->none >> r & 1) return NOTHING;
    const VgBar* b = &g->bar[r];
    const uint8_t (*palette)[3] = g->palette[r];
    const float end_r = g->end_r, one = len * .01f, fill = b->fill * one;
    if (d >= .5f && a > end_r && len - a > end_r) {        // most of it is plain
        const float pace = b->pace < 0 ? -99 : clampf(b->pace * one, 4.5f, len - 4.5f);
        if (fabsf(a - pace) > 2 && fabsf(a - fill) > end_r + .5f) {
            if (a > fill) return P_TRACK;
            if (b->fable > 0 && a < b->fable * one - .5f) return P_FABLE;
            if (b->sweep >= SWEEP_DONE && (b->fable <= 0 || a > b->fable * one + .5f)) return P_FILL;
        }
    }
    *cover = clampf(inside(end_r, a, len - a, d) + .5f, 0, 1);         // straight or bent, both of its ends are round
    if (*cover <= 0) return NOTHING;
    c[0] = c[1] = c[2] = 0;
    over(c, palette[TRACK], 1);
    if (fill > .5f) {
        const float k = clampf(inside(end_r, a, fill - a, d) + .5f, 0, 1);
        if (k > 0) {
            const float track[3] = {c[0], c[1], c[2]};
            over(c, palette[b->level_before], 1);
            over(c, palette[b->level], clampf((b->sweep - a / one) * .25f, 0, 1));
            if (r && b->fable > 0) over(c, palette[FABLE], clampf(b->fable >= b->fill ? 1 : b->fable * one - a + .5f, 0, 1));
            for (int j = 0; j < 3; j++) c[j] = track[j] + (c[j] - track[j]) * k;
        }
    }
    if (b->pace >= 0) over(c, palette[PACE], clampf(2 - fabsf(a - clampf(b->pace * one, 4.5f, len - 4.5f)), 0, 1));
    return MIXED;
}
// The same on black.
static uint16_t bar_pixel(const VgRings* g, int r, float a, float len, float d) {
    float c[3], cover;
    const int plain = bar_point(g, r, a, len, d, c, &cover);
    if (plain != MIXED) return plain == NOTHING ? 0 : g->plain[r][plain];
    const float dim = dimmed(g);
    return rgb565(sqrtf(c[0] * cover) * dim + 4, sqrtf(c[1] * cover) * dim + 2, sqrtf(c[2] * cover) * dim + 4);
}

// ---- A hundredth of a bar

static void piece_straight(int r, int i) {
    const int n = glass.w, y0 = layout.bar_y[bar_place(r)], y1 = y0 + layout.bar_h;
    const float len = n;
    const int x0 = (int)(i * len / 100) & ~1;
    int x1 = ((int)((i + 1) * len / 100) + 2) & ~1;
    if (x1 > n) x1 = n;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) background[y * n + x] = bar_pixel(own, r, x + .5f, len, fminf(y - y0 + .5f, y1 - y - .5f));
    piece_add(x0, y0, x1, y1);
}
// The box one of ring r is in, in even pixels: left, top, right, bottom.
static void bent_box(const VgRings* g, int r, int i, int box[4]) {
    const int n = g->size, middle = n / 2, r0 = g->rings[r][0], r1 = g->rings[r][1];
    float left = 1e9f, right = -1e9f, top = 1e9f, bottom = -1e9f;
    const int ox = g == own ? glass.ox : 0, oy = g == own ? glass.oy : 0;
    for (int k = 0; k < 4; k++) {              // its corners
        const float a = turn_at(g, i + (k & 1)), rr = k & 2 ? r1 + 1 : r0 - 1, x = middle + ox + rr * sinf(a), y = middle + oy - rr * cosf(a);
        left = fminf(left, x);
        right = fmaxf(right, x);
        top = fminf(top, y);
        bottom = fmaxf(bottom, y);
    }
    const int b[4] = {((int)left - 1) & ~1, ((int)top - 1) & ~1, ((int)right + 3) & ~1, ((int)bottom + 3) & ~1};
    for (int k = 0; k < 4; k++) box[k] = b[k] < 0 ? 0 : b[k] > n ? n : b[k];
}
int bars_due(void) {
    int n = own->all;
    for (int r = 0; r < 2; r++) for (int i = 0; i < 100; i++) n += own->changed[r][i];
    return n;
}
float bars_turn(float at) { return turn_at(own, at); }
int bars_open_enough(void) { return vg_rings_open(own); }
void bars_look(int r, float* fill, float* fable, float* pace, uint32_t c[4]) {
    const VgBar* b = &own->bar[r];
    const int look[4] = {TRACK, b->sweep >= SWEEP_DONE ? b->level : b->level_before, FABLE, PACE};
    const uint8_t (*palette)[3] = own->palette[r];
    const float dim = told.stale ? .45f : 1;
    const int unknown = told.used[r] < 0;
    *fill = b->fill;
    *fable = r ? b->fable : 0;
    *pace = b->pace;
    for (int i = 0; i < 4; i++) c[i] = unknown && !i ? 0 : (uint32_t)(palette[look[i]][0] * dim) << 16 | (uint32_t)(palette[look[i]][1] * dim) << 8 | (uint32_t)(palette[look[i]][2] * dim);
}
// An empty track is 0 %. Where nobody knows how much is used the world has no
// bar: no number is there to say it. The meters have a stroke in its place.
static int not_there(const VgRings* g, const VgNow* n) { return n->none | (g != own ? 0 : (n->used[0] < 0) | (n->used[1] < 0) << 1); }
static void plain_colours(VgRings* g, const VgNow* n) {
    const int none = not_there(g, n);
    if (g->none != none || g->stale != n->stale) {
        g->none = none;
        g->stale = n->stale;
        memset(g->changed, 1, sizeof(g->changed));
    }
    for (int r = 0; r < 2; r++) {
        const uint8_t (*palette)[3] = g->palette[r];
        const uint8_t* colors[4] = {palette[TRACK], palette[g->bar[r].level], palette[g->bar[r].level_before], palette[FABLE]};
        for (int j = 0; j < 4; j++) g->plain[r][j] = stale565(g, colors[j][0], colors[j][1], colors[j][2]);
    }
}
// ---- The rings, a row at a time: on black for the world, on any colour for the
// meters. One function for both: two would round a pixel here and there differently.

void vg_rings_init(VgRings* g, const VgDial* d) {
    static const uint8_t theme[6][3] = THEME;
    memset(g, 0, sizeof(*g));
    g->size = d->size;
    memcpy(g->rings, d->rings, sizeof(g->rings));
    g->bent = 1;
    g->end_r = END_R;
    g->opens = d->open;
    g->open = CLOSED;
    for (int r = 0; r < 2; r++) memcpy(g->palette[r], theme, sizeof(theme));
}
int vg_rings_piece(VgRings* g, int* x, int* y, int* w, int* h) {
    if (g->all) {
        g->all = 0;
        memset(g->changed, 0, sizeof(g->changed));
        *x = *y = 0;
        *w = *h = g->size;
        return 1;
    }
    for (int r = 0; r < 2; r++) {
        for (int i = 0; i < 100; i++) {
            if (!g->changed[r][i]) continue;
            g->changed[r][i] = 0;
            int box[4];
            bent_box(g, r, i, box);
            *x = box[0];
            *y = box[1];
            *w = box[2] - box[0];
            *h = box[3] - box[1];
            return 1;
        }
    }
    return 0;
}

// A few of these chips have to do without fractions, and nearly all of a ring is
// plain: there whole numbers tell where a pixel is, and everything else is worked
// out as above. A mark is where the colour may change, as an arrow from the
// middle; all lengths are in half pixels, so that the middles of pixels are whole.
#define ARROW 4096
#define MARGIN (12 * 2 * ARROW)        // so near to a mark a pixel is worked out: the round ends of the ring and of the fill, and the pace line
static float (*way)[2];                // sine and cosine of the middle of each hundredth. Where no memory is left for them they are worked out every time
static inline void way_of(int i, float* s, float* c) {
    if (way) { *s = way[i][0]; *c = way[i][1]; return; }
    *s = sinf((i + .5f) * STEP);
    *c = cosf((i + .5f) * STEP);
}
void vg_rings_ready(VgRings* g, const VgNow* n) {
    plain_colours(g, n);
    if (g->bent && !way && (way = malloc(100 * sizeof(*way)))) for (int i = 0; i < 100; i++) {
        way[i][0] = sinf((i + .5f) * STEP);
        way[i][1] = cosf((i + .5f) * STEP);
    }
    for (int r = 0; r < 2; r++) {
        const float at[N_MARKS] = {[MARK_FILL] = g->bar[r].fill, [MARK_FABLE] = g->bar[r].fable, [MARK_PACE] = g->bar[r].pace < 0 ? 0 : g->bar[r].pace, [MARK_END] = 100};
        for (int k = 0; k < N_MARKS; k++) {
            g->mark[r][k][0] = (int16_t)floor_int(ARROW * sinf(turn_at(g, at[k])) + .5f);
            g->mark[r][k][1] = (int16_t)floor_int(-ARROW * cosf(turn_at(g, at[k])) + .5f);
        }
    }
}
// Whether it lies further round than so many hundredths, which this mark is at.
static inline int beyond_mark(const int16_t mark[2], float at, int x, int y) {
    if (at <= 0) return 1;
    if (at >= 100) return 0;
    const int left = x < 0, mark_left = at > 50;
    return left != mark_left ? left : mark[0] * y - mark[1] * x > 0;
}
static inline int near_mark(const int16_t mark[2], int x, int y) {
    const int across = mark[0] * y - mark[1] * x;
    return across < MARGIN && across > -MARGIN && mark[0] * x + mark[1] * y > 0;
}
static int plain_at(const VgRings* g, int r, int x, int y) {
    const VgBar* b = &g->bar[r];
    for (int k = 0; k < N_MARKS; k++) if (near_mark(g->mark[r][k], x, y)) return MIXED;
    if (beyond_mark(g->mark[r][MARK_FILL], b->fill, x, y)) return P_TRACK;
    if (b->fable > 0 && !beyond_mark(g->mark[r][MARK_FABLE], b->fable, x, y)) return P_FABLE;
    return b->sweep >= SWEEP_DONE ? P_FILL : MIXED;
}
static inline uint16_t swapped(uint16_t c) { return (uint16_t)(c << 8 | c >> 8); }
static inline void put(const VgRings* g, uint16_t* p, uint16_t c) { *p = g->raw ? c : swapped(c); }
// The light c, that covers so much of the pixel, over what is there.
static void put_light(const VgRings* g, uint16_t* p, float c[3], float cover) {
    if (cover < 1 && *p) {                     // something is under it
        const uint16_t u = g->raw ? swapped(*p) : *p;
        const float under[3] = {(u >> 11) * (255 / 31.0f), (u >> 5 & 63) * (255 / 63.0f), (u & 31) * (255 / 31.0f)};
        const float dim = dimmed(g);
        for (int j = 0; j < 3; j++) {
            if (g->stale) {
                const float lit = sqrtf(c[j]) * dim + g->ground[j] * (1 - dim);
                c[j] = lit * lit;
            }
            c[j] = c[j] * cover + under[j] * under[j] * (1 - cover);
        }
        put(g, p, rgb565(sqrtf(c[0]) + 4, sqrtf(c[1]) + 2, sqrtf(c[2]) + 4));
    } else put(g, p, stale565(g, sqrtf(c[0] * cover), sqrtf(c[1] * cover), sqrtf(c[2] * cover)));
}
#define STRIDE 16                      // a mark's surroundings are wider than this, so what is the same at both ends of it is the same all along
// kept: the same row on black, or 0. What the ring covers all of is the same on
// any colour.
static void ring_run(const VgRings* g, int r, int y, int x0, int x1, uint16_t* to, const uint16_t* kept) {
    const uint8_t (*palette)[3] = g->palette[r];
    const uint8_t* const colors[4] = {palette[TRACK], palette[g->bar[r].level], palette[g->bar[r].level_before], palette[FABLE]};
    const int middle = g->size / 2, r0 = g->rings[r][0], r1 = g->rings[r][1], ny = 2 * (y - middle) + 1;
    const int16_t* const begins = g->mark[r][MARK_BEGIN];
    const int from = 4 * (r0 - 1) * (r0 - 1), until = 4 * (r1 + 1) * (r1 + 1), solid0 = (2 * r0 + 1) * (2 * r0 + 1), solid1 = (2 * r1 - 1) * (2 * r1 - 1);
    for (int x = x0; x < x1; x++) {
        const int nx = 2 * (x - middle) + 1, n2 = nx * nx + ny * ny;
        if (n2 < from || n2 > until) continue;
        if (ny < 0 && begins[0] * ny - begins[1] * abs(nx) < -2 * ARROW) continue;        // between the two ends, a pixel or more from either: they lie the same way from the top
        uint16_t* const p = &to[x];
        const int plain_there = plain_at(g, r, nx, ny);
        if (plain_there != MIXED) {
            const uint16_t color = g->plain[r][plain_there];
            if (n2 > solid0 && n2 < solid1) {
                put(g, p, color);
                const int fx = nx + 2 * STRIDE, f2 = fx * fx + ny * ny;        // nearest to the middle it is in between, if it goes past that
                if (x + STRIDE < x1 && (nx > 0 || fx < 0) && f2 > solid0 && f2 < solid1 && plain_at(g, r, fx, ny) == plain_there) {
                    for (int k = 1; k <= STRIDE; k++) put(g, p + k, color);
                    x += STRIDE;
                }
                continue;
            }
            const float d = sqrtf(n2 * .25f), in = fminf(d - r0, r1 - d), cover = clampf(in + .5f, 0, 1);
            if (cover <= 0) continue;
            if (in >= .5f) { put(g, p, color); continue; }
            float c[3];                        // the fill has the same edge as the track under it
            for (int j = 0; j < 3; j++) {
                const float track = colors[0][j] * (float)colors[0][j], own_light = colors[plain_there][j] * (float)colors[plain_there][j];
                c[j] = plain_there == P_TRACK ? track : track + (own_light - track) * cover;
            }
            put_light(g, p, c, cover);
            continue;
        }
        if (kept && n2 > solid0 && n2 < solid1 && !near_mark(begins, nx, ny) && !near_mark(g->mark[r][MARK_END], nx, ny)) {
            *p = kept[x];
            continue;
        }
        const float dx = nx * .5f, dy = ny * .5f, d2 = dx * dx + dy * dy, d = sqrtf(d2);
        float turn = atan2f(dx, -dy), z = 1;
        if (turn < 0) turn += ALL_ROUND;
        int i = (int)(turn / STEP) + 1;        // two of them share the pixels between them, and the later one has the last word
        for (;; i--) {
            if (i > 99) continue;
            float s, c_;
            way_of(i, &s, &c_);
            const float v = dx * s - dy * c_;
            z = (dx * c_ + dy * s) / v;
            if ((v > 0 && fabsf(z) <= .0330f) || i <= 0) break;
        }
        const float a = (i + .5f) * STEP + z - z * z * z * (1 / 3.0f);
        float c[3], cover;
        const int plain = bar_point(g, r, (a - g->open) * d, (ALL_ROUND - 2 * g->open) * d, fminf(d - r0, r1 - d), c, &cover);
        if (plain == NOTHING) continue;
        if (plain != MIXED) put(g, p, g->plain[r][plain]);
        else put_light(g, p, c, cover);
    }
}
static void rings_row(const VgRings* g, int y, int x0, int x1, uint16_t* to, const uint16_t* kept) {
    const int middle = g->size / 2;
    const float dy = y + .5f - middle;
    for (int r = 0; r < 2; r++) {
        if (g->none >> r & 1) continue;
        const float r0 = g->rings[r][0] - 1, r1 = g->rings[r][1] + 1;
        if (fabsf(dy) >= r1) continue;
        // Which columns it can be in, left and right.
        const int far = (int)sqrtf(r1 * r1 - dy * dy) + 1, near = fabsf(dy) >= r0 ? 0 : (int)sqrtf(r0 * r0 - dy * dy) - 1;
        const int runs[2][2] = {{middle - far, middle - near}, {middle + near, middle + far}};
        for (int k = 0; k < 2; k++) {
            const int a = runs[k][0] < x0 ? x0 : runs[k][0], b = runs[k][1] > x1 ? x1 : runs[k][1];
            if (a < b) ring_run(g, r, y, a, b, to - x0, kept);
        }
    }
}
void vg_rings_row(const VgRings* g, int y, int x0, int x1, uint16_t* to) { rings_row(g, y, x0, x1, to, 0); }

// ---- The world's, in the background

// They are in the middle of what wanders.
static void own_row(int y, int x0, int x1, uint16_t* to, const uint16_t* kept) { rings_row(own, y - glass.oy, x0 - glass.ox, x1 - glass.ox, to, kept ? kept + glass.ox : 0); }

// The clock is between their ends. What of its place is over the window is sent
// with them, in the window it is painted anew in every picture.
static void clock_goes(const int b[4]) { for (int y = b[1]; y < b[3]; y++) memset(background + y * glass.w + b[0], 0, (b[2] - b[0]) * 2); }
static void clock_comes(const int b[4]) { for (int y = b[1]; y < b[3]; y++) clock_row(y, b[0], b[2], background + y * glass.w + b[0]); }
static void clock_over(const int b[4]) { if (glass.top + glass.dy > b[1]) piece_add(b[0], b[1], b[2], glass.top + glass.dy); }
static void clock_draw(void) {
    int b[4];
    const int had = clock_box(b);
    if (!clock_ready()) return;
    if (had) {
        clock_goes(b);
        clock_over(b);
    }
    if (!clock_box(b)) return;
    clock_comes(b);
    clock_over(b);
}
// Both rings, as nothing else is in the box and the other one may reach into it.
static void piece_bent(int r, int i) {
    int box[4];
    bent_box(own, r, i, box);
    for (int y = box[1]; y < box[3]; y++) {
        uint16_t* const row = background + y * glass.w + box[0];
        memset(row, 0, (box[2] - box[0]) * 2);
        own_row(y, box[0], box[2], row, 0);
        if (layout.open) clock_row(y, box[0], box[2], row);
    }
    piece_add(box[0], box[1], box[2], box[3]);
}
// All of both at once, a row at a time: a third of the work of their 200 pieces.
static void whole_rings(void) {
    int clock[4];
    const int there = clock_box(clock);
    if (there) clock_goes(clock);
    const int middle = glass.w / 2 + glass.ox, r0 = layout.rings[0][0] - 2, r1 = layout.rings[1][1] + 2;
    for (int y = 0; y < glass.h; y++) {
        const int dy = 2 * (y - glass.w / 2 - glass.oy) + 1, far = 4 * r1 * r1 - dy * dy, near = 4 * r0 * r0 - dy * dy;
        if (far <= 0) continue;
        const int out = (int)(sqrtf(far) * .5f) + 1, in = near > 0 ? (int)(sqrtf(near) * .5f) - 1 : 0;
        const int runs[2][2] = {{middle - out < 0 ? 0 : middle - out, middle - in}, {middle + in, middle + out > glass.w ? glass.w : middle + out}};
        for (int k = 0; k < 2; k++) {
            uint16_t* const row = background + y * glass.w + runs[k][0];
            memset(row, 0, (runs[k][1] - runs[k][0]) * 2);
            own_row(y, runs[k][0], runs[k][1], row, 0);
        }
    }
    if (there) clock_comes(clock);
    memset(own->changed, 0, sizeof(own->changed));
    own->all = 0;
    piece_add(0, 0, glass.w, glass.h);
}
void bars_draw(int most) {
    memset(own->ground, 0, sizeof(own->ground));
    own->raw = 1;
    own->bent = layout.round;
    own->end_r = layout.round ? END_R : fminf(END_R, layout.bar_h / 3.0f);
    own->size = glass.w;
    memcpy(own->rings, layout.rings, sizeof(own->rings));
    vg_rings_ready(own, &told);
    if (layout.open) clock_draw();
    if (layout.round && (own->all || (most >= MAX_PIECES && bars_due() > 60))) {
        whole_rings();
        return;
    }
    for (int i = 0; i < 100; i++) {
        for (int r = 0; r < 2; r++) {
            if (!own->changed[r][i]) continue;
            if (--most < 0) return;
            if (layout.round) piece_bent(r, i); else piece_straight(r, i);
            own->changed[r][i] = 0;
        }
    }
}
void bars_again(void) {
    memset(own->changed, 1, sizeof(own->changed));
    own->all = layout.round;
    bars_draw(1000);
}
int vg_keep_up(int most) {
    wander_through();
    bars_catch_up();
    bars_draw(most);
    piece_count = 0;                   // the panel isn't the world's, and gets all of the glass when it is
    return bars_due();
}
// Over what is there, on this colour.
void bars_on(uint32_t rgb) {
    for (int i = 0; i < 3; i++) own->ground[i] = rgb >> (16 - 8 * i);
    vg_rings_ready(own, &told);
}
void bars_row(int y, int x0, int x1, uint16_t* to) { own_row(y, x0, x1, to, own->stale ? 0 : background + y * glass.w); }
