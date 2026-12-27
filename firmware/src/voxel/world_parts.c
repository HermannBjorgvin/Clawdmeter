// Things that can stand anywhere on the glass at any size, for the change
// between the meters and the world (world_change.c): rounded boxes, lettering,
// bars, the battery, and Clawd flat as in his corner.
//
// At rest a box and a text are what LVGL draws, to the pixel: its arithmetic
// (lv_draw_sw_mask.c, lv_draw_sw_blend) is repeated here. On the way they are
// smooth instead. Coordinates are the panel's.
#include "world_parts.h"
#include <string.h>

Parts* parts;
Parts* own_parts;

// LVGL's 0 to 255 in the 32 steps in which it mixes.
static inline int steps_of(int opa) { return opa >= 255 ? 32 : (opa + 4) >> 3; }
// Two of them together, and what a widget's opacity becomes on the way to its drawing.
static inline int both_of(int a, int b) { return b >= 255 ? a : a * b >> 8; }
static inline int opa_of(float alpha) { return both_of(255, both_of(255, (int)(alpha * 255 + .5f))); }
static inline int is_whole(float v) { return fabsf(v - floorf(v + .5f)) < .004f; }
static inline int whole(float v) { return floor_int(v + .5f); }

// ---- The list of this picture

void parts_clear(void) {
    parts->count = parts->letter_count = parts->bar_count = 0;
    parts->behind = 0;
}
static inline int16_t place_of(float v) { return (int16_t)floor_int(clampf(v, -2000, 2000)); }
static Part* part_new(int kind, float x0, float x1, float y0, float y1) {
    if (parts->count >= MAX_PARTS) return 0;
    Part* p = &parts->list[parts->count++];
    p->kind = kind;
    p->behind = parts->behind;
    p->x0 = place_of(x0);
    p->x1 = place_of(x1) + 1;
    p->y0 = place_of(y0);
    p->y1 = place_of(y1) + 1;
    return p;
}
void parts_extent(int box[4]) {
    for (int i = 0; i < parts->count; i++) {
        const Part* p = &parts->list[i];
        if (p->x1 <= 0 || p->y1 <= 0 || p->x0 >= glass.w || p->y0 >= glass.h) continue;
        if (p->x0 < box[0]) box[0] = p->x0;
        if (p->y0 < box[1]) box[1] = p->y0;
        if (p->x1 > box[2]) box[2] = p->x1;
        if (p->y1 > box[3]) box[3] = p->y1;
    }
}

// ---- Boxes

// A quarter of a circle as LVGL smooths it (circ_calc_aa4): for each row the
// first pixel that isn't empty, and how much of it and the next ones there is.
static const Quarter* quarter(int r) {
    if (r <= 0 || r > QUARTER_R) return 0;
    for (int i = 0; i < parts->quarter_count; i++) if (parts->quarters[i].r == r) return &parts->quarters[i];
    if (parts->quarter_count == N_QUARTERS) return 0;
    Quarter* q = &parts->quarters[parts->quarter_count++];
    q->r = r;
    if (r == 1) {
        q->opa[0] = 180;
        q->from[0] = 0;
        q->from[1] = 1;
        q->x[0] = 0;
        return q;
    }
    int cx[4 * QUARTER_R], cy[4 * QUARTER_R], n = 0, i, y8 = 0, x = r * 4, y = 0, err = 1 - r * 4, xi[4] = {x >> 2}, xf[4] = {0};
    while (y <= x) {
        for (i = 0; i < 4; i++) {
            if (err <= 0) err += 2 * y + 3;
            else {
                err += 2 * (y - x) + 5;
                x--;
            }
            y++;
            if (y > x) break;
            xi[i] = x >> 2;
            xf[i] = x & 3;
        }
        if (i != 4) break;
        const int same = xi[0] == xi[3] ? 4 : xi[0] != xi[1] ? 1 : xi[0] != xi[2] ? 2 : 3;
        int a = 0, b = 0;
        for (int k = 0; k < same; k++) a += xf[k];
        for (int k = same; k < 4; k++) b += xf[k];
        cx[n] = xi[0];
        cy[n] = y8;
        q->opa[n++] = a * 16;
        if (same < 4) {
            cx[n] = xi[0] - 1;
            cy[n] = y8;
            q->opa[n++] = (same * 4 + b) * 16;
        }
        y8++;
    }
    const int middle = r * 723, m = middle >> 10;  // where it meets its own mirror image
    if (cx[n - 1] != m || cy[n - 1] != m) {
        int t = middle - (m << 10);
        if (t <= 512) t = t * t * 2 >> 16;
        else {
            t = 1024 - t;
            t = 15 - (t * t * 2 >> 16);
        }
        cx[n] = cy[n] = m;
        q->opa[n++] = t * 16;
    }
    for (i = n - 2; i >= 0; i--, n++) {
        cx[n] = cy[i];
        cy[n] = cx[i];
        q->opa[n] = q->opa[i];
    }
    q->from[0] = 0;
    for (y = 0, i = 0; i < n && y < r; y++) {
        q->from[y] = i;
        q->x[y] = cx[i];
        for (; i < n && cy[i] <= y; i++) if (cx[i] < q->x[y]) q->x[y] = cx[i];
        q->from[y + 1] = i;
    }
    return q;
}
// cut: nothing of it from this column on.
static Part* box_new(float x, float y, float w, float h, float r, uint32_t rgb, float alpha, float cut) {
    if (w <= .01f || h <= .01f || alpha <= .004f) return 0;
    Part* p = part_new(PART_BOX, x - 1, x + w + 1, y - 1, y + h + 1);
    if (!p) return 0;
    r = fminf(r, fminf(w, h) * .5f);
    p->c = color_of(rgb);
    p->box.opa = (int16_t)opa_of(alpha);
    p->box.cut = (int16_t)fminf(cut, 2000);
    p->box.x = x;
    p->box.y = y;
    p->box.w = w;
    p->box.h = h;
    p->box.r = r;
    p->box.quarter = p->box.within = 0;
    p->box.exact = is_whole(x) && is_whole(y) && is_whole(w) && is_whole(h) && (is_whole(r) || is_whole(r * 2));
    if (!p->box.exact) return p;
    const int half = (whole(w) < whole(h) ? whole(w) : whole(h)) / 2, rr = (int)(r + .004f);
    p->box.r = rr < half ? rr : half;
    if (p->box.r >= 1 && !(p->box.quarter = quarter((int)p->box.r))) p->box.exact = 0;
    return p;
}
void part_box(float x, float y, float w, float h, float r, uint32_t rgb, float alpha, float cut) { box_new(x, y, w, h, r, rgb, alpha, cut); }
static inline void dot(uint16_t* line, int x, int from, int to, uint16_t c, int k) {
    if (x >= from && x < to && k > 0) line[x] = k >= 32 ? c : mix565(line[x], c, k);
}
static inline void run(uint16_t* line, int a, int b, int from, int to, uint16_t c, int k) {
    if (a < from) a = from;
    if (b > to) b = to;
    if (k >= 32) fill_pixels(line + a, b - a, c);
    else if (k > 0) for (int x = a; x < b; x++) line[x] = mix565(line[x], c, k);
}
// How much of the pixel `in` from the side and `row` from the top or bottom is in the corner q.
static int corner_opa(const Quarter* q, int in, int row) {
    if (!q || row >= q->r || in >= q->r) return 255;
    row = q->r - 1 - row;
    const int out = q->r - 1 - in - q->x[row], n = q->from[row + 1] - q->from[row];
    return out < 0 ? 255 : out < n ? q->opa[q->from[row + 1] - 1 - out] : 0;
}
static void box_row_exact(const Part* p, int y, uint16_t* line, int from, int to) {
    const int x0 = whole(p->box.x), w = whole(p->box.w), h = whole(p->box.h), r = (int)p->box.r, j = y - whole(p->box.y);
    if (j < 0 || j >= h) return;
    const Quarter* q = p->box.quarter;
    if (p->box.within) {
        const int row = j < h - 1 - j ? j : h - 1 - j;
        for (int i = 0; i < w; i++) {
            const int own = corner_opa(q, i < w - 1 - i ? i : w - 1 - i, row), all = both_of(own, corner_opa(p->box.within, i, row));
            dot(line, x0 + i, from, to, p->c, steps_of(both_of(all, p->box.opa)));
        }
        return;
    }
    if (!q || (j >= r && j < h - r)) {
        run(line, x0, x0 + w, from, to, p->c, steps_of(p->box.opa));
        return;
    }
    const int row = j < r ? r - j - 1 : j - (h - r), first = q->from[row], n = q->from[row + 1] - first;
    const int right = x0 + w - r + q->x[row], left = x0 + r - q->x[row] - 1;
    run(line, left + 1, right, from, to, p->c, steps_of(p->box.opa));
    for (int i = 0; i < n; i++) {
        const int k = steps_of(both_of(q->opa[first + n - i - 1], p->box.opa));
        dot(line, right + i, from, to, p->c, k);
        dot(line, left - i, from, to, p->c, k);
    }
}
static void box_row(const Part* p, int y, uint16_t* line, int from, int to) {
    if (to > p->box.cut) to = p->box.cut;
    if (p->box.exact) {
        box_row_exact(p, y, line, from, to);
        return;
    }
    const float x = p->box.x, w = p->box.w, h = p->box.h, r = p->box.r, share = fminf(y + 1, p->box.y + h) - fmaxf(y, p->box.y);
    if (share <= 0) return;
    // Where the round corners leave the sides on this row.
    const float d = r - fminf(y + .5f - p->box.y, p->box.y + h - y - .5f), in = d <= 0 ? 0 : r - sqrtf(fmaxf(r * r - d * d, 0));
    const float a = x + in, b = x + w - in, alpha = p->box.opa * (32 / 255.0f) * fminf(share, 1);
    if (b <= a) return;
    const int first = floor_int(a), last = floor_int(b);
    if (first == last) {
        dot(line, first, from, to, p->c, (int)(alpha * (b - a) + .5f));
        return;
    }
    dot(line, first, from, to, p->c, (int)(alpha * (first + 1 - a) + .5f));
    run(line, first + 1, last, from, to, p->c, (int)(alpha + .5f));
    dot(line, last, from, to, p->c, (int)(alpha * (b - last) + .5f));
}

// ---- Lettering

float text_cap(int face) {
    VgGlyph g;
    return glyph_of(face, '0', &g) || glyph_of(face, 'H', &g) ? g.h : 20;
}
// From where the letter before it ends to where this one does, at the font's own size; before: the part of it that comes
// before the letter. lay 0: in LVGL's whole pixels, 1: as the world has it.
static float pen(const Text* t, uint32_t last, uint32_t ch, uint32_t next, const VgGlyph* g, float* before) {
    const float kern = last ? vg_kern(t->face, last, ch) : 0;
    if (t->lay >= 1 || t->face <= VG_CLK) {
        *before = kern;
        return g->adv;
    }
    const float w = vg_advance(t->face, ch, next);
    *before = kern * t->lay;
    return w + (g->adv - w) * t->lay;
}
static float walk(const Text* t, const char* end, Letter2* to, int room, int* count) {
    const char* s = t->s;
    const float scale = t->size > 0 ? t->size / text_cap(t->face) : 1, sx = scale * t->sx, sy = scale * t->sy;
    float x = 0, before;
    uint32_t last = 0;
    VgGlyph g;
    while (s < end && *s) {
        const uint32_t ch = next_char(&s);
        const char* q = s;
        const uint32_t next = *q ? next_char(&q) : 0;
        if (!glyph_of(t->face, ch, &g)) continue;
        const float advance = pen(t, last, ch, next, &g, &before);
        x += before * sx;
        last = ch;
        if (to && g.w && *count < room) {
            Letter2* l = &to[(*count)++];
            l->bits = g.bits;
            l->w = g.w;
            l->h = g.h;
            l->x = x + g.dx * sx;
            l->y = g.dy * sy;
            l->sx = sx;
            l->sy = sy;
            l->across = 1 / sx;
            l->down = 1 / sy;
        }
        x += advance * sx;
    }
    return x;
}
float text_width(const Text* t) { return walk(t, t->s + strlen(t->s), 0, 0, 0); }
float text_width_to(const Text* t, int bytes) { return walk(t, t->s + bytes, 0, 0, 0); }
void part_text(const Text* t) {
    if (t->alpha <= .015f || !t->s[0] || t->sx * t->sy <= .001f) return;
    const float cap = text_cap(t->face), scale = t->size > 0 ? t->size / cap : 1;
    const int still = t->snap && fabsf(scale * t->sx - 1) < 1e-4f && fabsf(scale * t->sy - 1) < 1e-4f, first = parts->letter_count;
    const float x = t->x - t->at * text_width(t);
    walk(t, t->s + strlen(t->s), parts->letters, MAX_PART_LETTERS, &parts->letter_count);
    float top = 1e9f, bottom = -1e9f, left = 1e9f, right = -1e9f;
    for (int i = first; i < parts->letter_count; i++) {
        Letter2* l = &parts->letters[i];
        l->x += x;
        l->y += t->y;
        if (still) {                   // whole pixels, letter for letter
            l->x = floor_int(x + (l->x - x) + .5f);
            l->y = floor_int(l->y + .5f);
        }
        left = fminf(left, l->x);
        right = fmaxf(right, l->x + l->w * l->sx);
        top = fminf(top, l->y);
        bottom = fmaxf(bottom, l->y + l->h * l->sy);
    }
    Part* p = first < parts->letter_count ? part_new(PART_TEXT, left - 1, right + 1, top - 1, bottom + 1) : 0;
    if (!p) return;
    p->c = color_of(t->ink);
    p->text.first = first;
    p->text.end = parts->letter_count;
    p->text.how = !still ? TEXT_SCALED : t->lay >= 1 ? TEXT_WORLD : TEXT_LVGL;
    p->text.alpha = p->text.how == TEXT_LVGL ? opa_of(t->alpha) : (int)(t->alpha * 32 + .5f);
}
void part_small(const uint8_t* bits, int w, int h, float x, float y, float size, uint32_t rgb) {
    if (parts->letter_count >= MAX_PART_LETTERS || size <= .001f) return;
    Part* p = part_new(PART_TEXT, x - 1, x + w * size + 1, y - 1, y + h * size + 1);
    if (!p) return;
    const Letter2 l = {.bits = bits, .w = w, .h = h, .x = x, .y = y, .sx = size, .sy = size, .across = 1 / size, .down = 1 / size};
    p->c = color_of(rgb);
    p->text.first = parts->letter_count;
    parts->letters[parts->letter_count++] = l;
    p->text.end = parts->letter_count;
    p->text.how = TEXT_SCALED;
    p->text.alpha = 32;
}
static inline int bit_of(const Letter2* l, int n) { return !l->bits ? 15 : n & 1 ? l->bits[n >> 1] & 15 : l->bits[n >> 1] >> 4; }
static void letter_row(const Letter2* l, int how, int alpha, uint16_t c, int y, uint16_t* line, int from, int to) {
    if (how != TEXT_SCALED) {
        const int row = y - (int)l->y;
        if (row < 0 || row >= l->h) return;
        for (int i = 0, n = row * l->w, x = (int)l->x; i < l->w; i++, n++, x++) {
            const int v = bit_of(l, n);
            if (!v) continue;
            const int k = how == TEXT_LVGL ? steps_of(both_of(v * 17, alpha)) : (v * alpha * 17) >> 8;
            dot(line, x, from, to, c, how == TEXT_WORLD && k >= 31 ? 32 : k);
        }
        return;
    }
    // What of the drawing falls on this row of pixels, then on each pixel of it.
    if (y + 1 <= l->y) return;
    const float down = l->down, v0 = fmaxf((y - l->y) * down, 0), v1 = fminf((y + 1 - l->y) * down, l->h);
    if (v1 <= v0) return;
    int sum[96];                       // before each column, all that is to its left
    const int w = l->w < 94 ? l->w : 94, row0 = (int)v0, rows = (int)ceilf(v1) - row0;
    sum[0] = 0;
    if (l->bits && rows <= 2) {        // as nearly always: at about its own size
        const int a = (int)(256 * (fminf(row0 + 1, v1) - v0)), b = rows == 2 ? (int)(256 * (v1 - (row0 + 1))) : 0;
        int all = 0, n = row0 * l->w, m = rows == 2 ? n + l->w : n;
        for (int i = 0; i < w; i++, n++, m++) {
            all += (l->bits[n >> 1] >> (~n & 1) * 4 & 15) * a + (l->bits[m >> 1] >> (~m & 1) * 4 & 15) * b;
            sum[i + 1] = all;
        }
    } else {
        memset(sum + 1, 0, w * sizeof(int));
        for (int row = row0; row < row0 + rows; row++) {
            const int share = (int)(256 * (fminf(row + 1, v1) - fmaxf(row, v0)));
            for (int i = 0, n = row * l->w; i < w; i++, n++) sum[i + 1] += bit_of(l, n) * share;
        }
        for (int i = 0; i < w; i++) sum[i + 1] += sum[i];
    }
    if (!sum[w]) return;
    // The edges of the pixels, in the drawing, in 65536ths of its columns.
    const int k = (int)(l->sx * l->sy * alpha * (65536 / (15 * 256.0f)));
    int x = floor_int(l->x), end = floor_int(l->x + w * l->sx) + 1;
    if (x < from) x = from;
    if (end > to) end = to;
    const int step = (int)(l->across * 65536), last = w << 16;
    int u = (int)((x - l->x) * l->across * 65536), left = 0;
#define UP_TO(u) (sum[(u) >> 16] + (((u) >> 8 & 255) * (sum[((u) >> 16) + 1] - sum[(u) >> 16]) >> 8))
    if (u > 0) left = u >= last ? sum[w] : UP_TO(u);
    for (; x < end; x++) {             // the pixel that it begins in ends within it
        u += step;
        const int right = u < last ? UP_TO(u) : sum[w], ink = right - left;
        left = right;
        if (!ink) continue;
        const int q = (ink * k + 32768) >> 16;
        if (q > 0) line[x] = q >= 32 ? c : mix565(line[x], c, q);
    }
#undef UP_TO
}

// ---- Bars

// One of its colours on the bare panel, where it covers so much of a pixel.
// The numbers are mixed as LVGL does, or the light as the world does.
static uint16_t edge_color(const Bar* b, uint32_t color, float cover) {
    const uint16_t u = (uint16_t)(change.bg << 8 | change.bg >> 8);
    const float back[3] = {(u >> 11) * 8.2258f, (u >> 5 & 63) * 4.0476f, (u & 31) * 8.2258f};
    float out[3];
    for (int j = 0; j < 3; j++) {
        const float c = color >> (16 - 8 * j) & 255, numbers = back[j] + (c - back[j]) * cover;
        out[j] = b->lin <= 0 ? numbers : numbers * (1 - b->lin) + b->lin * sqrtf(back[j] * back[j] + (c * c - back[j] * back[j]) * cover);
    }
    return rgb565(out[0] + 4, out[1] + 2, out[2] + 4);
}

void part_bar(const Bar* b) {
    if (b->len < .5f || b->th < .5f || b->alpha <= .01f) return;
    const float half = b->th * .5f, start = b->x - b->at * b->len;
    if (b->whole >= 1 && b->flat == 0 && b->lin == 0 && b->from == 0 && is_whole(start) && is_whole(b->y - half) && is_whole(b->len) && is_whole(b->th)) {
        // As ui.cpp and lv_bar have it.
        const float y = b->y - half, fill = floorf(b->len * b->fill * .01f + .001f);
        part_box(start, y, b->len, b->th, b->r, b->c[0], b->alpha, 2000);
        const float less = b->alpha < 1 ? b->alpha - 1 / 255.0f : 1;       // lv_bar draws its fill by way of a mask, which costs it one more step
        Part* in[2] = {box_new(start, y, fill, b->th, b->r, b->c[1], less, 2000), 0};
        if (b->strip > 0) in[1] = box_new(start, y, fill, b->th, b->r, b->c[2], b->alpha, start + floorf(b->len * b->strip * .01f + .5f));
        // Too short for the track's corners it is cut along them.
        for (int i = 0; i < 2; i++) if (in[i] && in[i]->box.exact && fill < 2 * b->r) in[i]->box.within = quarter((int)b->r);
        const float tall = b->stand >= 1 ? b->th : floorf(b->th * b->stand + .5f);
        if (b->pace >= 0 && tall > 0) {
            float x = floorf(b->pace * b->len * .01f + .5f) - (int)b->pace_w / 2;
            x = clampf(x, (int)b->r / 2, b->len - (int)b->r / 2 - (int)b->pace_w);
            part_box(start + x, y + floorf((b->th - tall) * .5f), (int)b->pace_w, tall, 1, b->c[3], b->alpha, 2000);
        }
        return;
    }
    Part* p = part_new(PART_BAR, place_of(start - half - 2), place_of(start + b->len + half + 2) + 1, place_of(b->y - half - 2), place_of(b->y + half + 2) + 1);
    if (!p || parts->bar_count >= MAX_BARS) return;
    BarLook* e = &parts->bars[p->bar = parts->bar_count++];
    e->b = *b;
    e->start = start;
    for (int i = 0; i < 4; i++) {
        const uint32_t c = b->c[i];
        e->plain[i] = rgb565((c >> 16 & 255) + 4 * b->lin, (c >> 8 & 255) + 2 * b->lin, (c & 255) + 4 * b->lin);
    }
    const float marks[7] = {0, 100, b->from, b->from + b->fill, b->strip_from, b->strip_from + b->strip, b->stand > .01f && b->pace >= 0 ? b->pace : 0};
    for (int i = 0; i < 7; i++) e->mark[i] = marks[i] * b->len * .01f;
    for (int i = 0; i < 3; i++) for (int k = 0; k <= 32; k++) e->edge[i][k] = k == 32 ? e->plain[i] : edge_color(b, b->c[i], k / 32.0f);
}
static inline float inside(float a, float b, float d, float r) {
    r = fmaxf(fminf(r, (a + b) * .5f), 0);
    const float e = fminf(a, b);
    return e < r && d < r ? r - sqrtf((r - e) * (r - e) + (r - d) * (r - d)) : fminf(e, d);
}
static uint16_t bar_point(const BarLook* e, float a, float d, uint16_t under) {
    const Bar* b = &e->b;
    const float len = b->len, beyond = 50 * b->flat, cover = clampf(inside(a + beyond, len - a + beyond, d, b->r) + .5f, 0, 1) * b->alpha;
    if (cover <= 0) return under;
    float fill = b->fill * len * .01f, strip = b->strip * len * .01f, pace = b->pace * len * .01f;
    const float from = b->from * len * .01f, strip_from = b->strip_from * len * .01f;
    fill += from;
    strip += strip_from;
    if (b->whole > 0 && from == 0 && strip_from == 0) {
        fill += (floorf(fill + .001f) - fill) * b->whole;
        strip += (floorf(strip + .5f) - strip) * b->whole;
        pace += (floorf(pace + .5f) + .5f - pace) * b->whole;
    }
    pace = clampf(pace, 4.5f, len - 4.5f);
    const float k_fill = fill - from > .5f ? clampf(inside(a - from + (from < .5f ? beyond : 0), fill - a + (fill >= len - .5f ? beyond : 0), d, b->r) + .5f, 0, 1) : 0;
    const float k_strip = b->strip > 0 ? (strip >= fill - .01f ? 1 : clampf(strip - a + .5f, 0, 1)) * (strip_from <= from + .01f ? 1 : clampf(a - strip_from + .5f, 0, 1)) : 0;
    const float k_pace = b->pace >= 0 ? clampf(b->pace_w * .5f + .5f - fabsf(a - pace), 0, 1) * (b->stand >= 1 ? 1 : b->stand <= .01f ? 0 : clampf(d - b->th * .5f * (1 - b->stand) + .5f, 0, 1)) : 0;
    if (k_pace <= 0 && (k_fill <= 0 || (k_fill >= 1 && (k_strip <= 0 || k_strip >= 1)))) {       // one colour alone
        const int look = k_fill <= 0 ? 0 : k_strip <= 0 ? 1 : 2, k = (int)(cover * 32 + .5f);
        return k >= 32 ? e->plain[look] : k <= 0 ? under : under == change.bg ? e->edge[look][k] : mix565(under, e->plain[look], k);
    }
    const uint16_t u = (uint16_t)(under << 8 | under >> 8);
    const float back[3] = {(u >> 11) * 8.2258f, (u >> 5 & 63) * 4.0476f, (u & 31) * 8.2258f};
    float out[3];
    for (int j = 0; j < 3; j++) {
        float v[2] = {0, 0};           // the numbers mixed as LVGL does, and the light as the world does
        for (int light = 0; light < 2; light++) {
            if (light ? b->lin <= 0 : b->lin >= 1) continue;
            float c[5];
            for (int i = 0; i < 4; i++) c[i] = b->c[i] >> (16 - 8 * j) & 255;
            c[4] = back[j];
            if (light) for (int i = 0; i < 5; i++) c[i] *= c[i];
            float s = c[1] + (c[2] - c[1]) * k_strip;
            s = c[0] + (s - c[0]) * k_fill;
            s += (c[3] - s) * k_pace;
            s = c[4] + (s - c[4]) * cover;
            v[light] = light ? sqrtf(s) : s;
        }
        out[j] = v[0] * (1 - b->lin) + v[1] * b->lin;
    }
    const float round = cover >= 1 ? 4 * b->lin : 4;
    return rgb565(out[0] + round, out[1] + round * .5f, out[2] + round);
}
// From x to end on a row. full: nothing but bar there; else its edge runs
// through these pixels. Where no mark is near it is of one colour, so it is
// halved until that is so. Only what is from "from" to "to" is wanted; where it is
// cut doesn't depend on that, so every pixel is the same in any strip.
#define NEAR 8.5f                      // so close to a mark a pixel is looked at alone
static void bar_span(const BarLook* e, int y, uint16_t* line, int x, int end, int full, int from, int to) {
    if (x >= end || end <= from || x >= to) return;
    const Bar* b = &e->b;
    const float *m = e->mark, half = b->th * .5f;
    const float lo = x + .5f - e->start, hi = end - .5f - e->start, side = fabsf(y + .5f - b->y);
    int plain = b->alpha >= 1 && b->len > 30;
    const float near = full && half - side >= b->r ? 3 : NEAR;            // on the rows between its round corners every end is straight
    for (int i = 0; i < 6; i++) plain &= m[i] < lo - near || m[i] > hi + near;
    plain &= m[6] < lo - NEAR || m[6] > hi + NEAR;
    if (plain) {
        if (hi < m[0] || lo > m[1]) return;            // before it, or behind it
        const int look = lo > m[3] || lo < m[2] ? 0 : lo > m[5] || lo < m[4] ? 1 : 2;
        const uint16_t c = e->plain[look], *edge = e->edge[look];
        if (x < from) x = from;
        if (end > to) end = to;
        if (full) {
            fill_pixels(line + x, end - x, c);
            return;
        }
        const int k = (int)((half + .5f - side) * 32 + .5f);
        if (k > 0) for (; x < end; x++) line[x] = k >= 32 ? c : line[x] == change.bg ? edge[k] : mix565(line[x], c, k);
        return;
    }
    if (end - x > 8) {
        const int middle = (x + end) / 2;
        bar_span(e, y, line, x, middle, full, from, to);
        bar_span(e, y, line, middle, end, full, from, to);
        return;
    }
    if (x < from) x = from;
    const float d = half - side;
    if (d > -.5f) for (; x < end && x < to; x++) line[x] = bar_point(e, x + .5f - e->start, d, line[x]);
}
static void bar_row(const BarLook* e, int y, uint16_t* line, int from, int to) {
    const Bar* b = &e->b;
    bar_span(e, y, line, (int)clampf(e->start - 1, -16, glass.w), (int)clampf(e->start + b->len + 2, 0, glass.w + 16), fabsf(y + .5f - b->y) <= b->th * .5f - .5f, from, to);
}

// ---- The battery, and him

void part_icon(const uint8_t* alpha, int x, int y, int w, int h, uint32_t rgb) {
    Part* p = alpha ? part_new(PART_ICON, x, x + w - 1, y, y + h - 1) : 0;
    if (!p) return;
    p->c = color_of(rgb);
    p->icon.alpha = alpha;
    p->icon.x = x;
    p->icon.w = w;
}
void part_picture(const uint8_t* bits, int x, int y, int w, int h, uint16_t (*paint)(uint16_t)) {
    Part* p = part_new(PART_PICTURE, x, x + w, y, y + h);
    if (!p) return;
    p->picture.bits = bits;
    p->picture.paint = paint;
    p->picture.x = x;
    p->picture.w = w;
    p->picture.h = h;
}
static void picture_row(const Part* p, int y, uint16_t* line, int from, int to) {
    const int w = p->picture.w, row = y - p->y0;
    if (row < 0 || row >= p->picture.h) return;
    const uint16_t* c = (const uint16_t*)p->picture.bits + row * w;
    const uint8_t* alpha = p->picture.bits + 2 * w * p->picture.h + row * w;
    uint16_t last = 0, ink = 0;
    int known = 0;
    for (int x = p->picture.x > from ? p->picture.x : from; x < to && x < p->picture.x + w; x++) {
        const int i = x - p->picture.x;
        if (alpha[i] < 128) continue;
        if (!known || c[i] != last) {
            last = c[i];
            ink = p->picture.paint ? p->picture.paint(last) : last;
            ink = (uint16_t)(ink << 8 | ink >> 8);
            known = 1;
        }
        line[x] = ink;
    }
}
// x: his middle, feet: the line he stands on, q: pixels a cell.
void part_him(int anim, int frame, int mirrored, float x, float feet, int q) {
    const int f = ANIM_FRAMES[anim] + frame, y = whole(feet) - 37 * q;
    const float left = whole(x) - (mirrored ? 28 : 27) * q;
    Part* p = part_new(PART_HIM, left, left + 55 * q, y, y + 38 * q);
    if (!p) return;
    p->him.x = (int16_t)(whole(x) - (mirrored ? 28 : 27) * q);
    p->him.run0 = FRAME_RUNS[f][0];
    p->him.run1 = FRAME_RUNS[f][1];
    p->him.q = q;
    p->him.mirrored = mirrored;
}
static void him_row(const Part* p, int y, uint16_t* line, int from, int to) {
    const int row = (y - p->y0) / p->him.q, q = p->him.q;
    int lo = p->him.run0, hi = p->him.run1;
    while (lo < hi) {
        const int middle = (lo + hi) / 2;
        if (CLAWD_RUNS[middle].row < row) lo = middle + 1; else hi = middle;
    }
    for (; lo < p->him.run1 && CLAWD_RUNS[lo].row == row; lo++) {
        const Run* r = &CLAWD_RUNS[lo];
        const int a = p->him.mirrored ? 55 - r->to : r->from, b = p->him.mirrored ? 55 - r->from : r->to;
        run(line, p->him.x + a * q, p->him.x + b * q, from, to, parts->him_colors[r->color], 32);
    }
}

// ---- Rows y0 to y1 of all of it, onto lines of w pixels that begin at x0

void parts_paint(int y0, int y1, uint16_t* to, int x0, int w, int behind) {
    for (int i = 0; i < parts->count; i++) {
        const Part* p = &parts->list[i];
        if (p->behind != behind || p->y0 >= y1 || p->y1 <= y0) continue;
        for (int y = p->y0 > y0 ? p->y0 : y0; y < p->y1 && y < y1; y++) {
            uint16_t* line = to + (y - y0) * w - x0;
            switch (p->kind) {
            case PART_BOX: box_row(p, y, line, x0, x0 + w); break;
            case PART_PICTURE: picture_row(p, y, line, x0, x0 + w); break;
            case PART_TEXT:
                for (int k = p->text.first; k < p->text.end; k++) letter_row(&parts->letters[k], p->text.how, p->text.alpha, p->c, y, line, x0, x0 + w);
                break;
            case PART_BAR: bar_row(&parts->bars[p->bar], y, line, x0, x0 + w); break;
            case PART_ICON: {
                const uint8_t* alpha = p->icon.alpha + (y - p->y0) * p->icon.w;
                for (int k = 0; k < p->icon.w; k++) if (alpha[k]) dot(line, p->icon.x + k, x0, x0 + w, p->c, steps_of(alpha[k]));
                break;
            }
            case PART_HIM: if (!PAINTERS_ONLY) him_row(p, y, line, x0, x0 + w); break;
            }
        }
    }
}
