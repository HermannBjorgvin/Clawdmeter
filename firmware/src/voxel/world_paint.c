// Shapes to pixels, some rows at a time. Both cores do this at once, each on
// rows of its own, straight into the memory the panel is fed from.
#include "world_parts.h"
#include <string.h>

// What a pixel is before anything is painted on it. tools/voxel/matrix.c looks
// for holes in the ground with a colour that nothing has.
#ifdef FIND_HOLES
extern uint16_t unpainted;
#define UNPAINTED unpainted
#else
#define UNPAINTED 0
#endif

// Everything on a row of the panel that isn't the world is background.
static inline void start_row(int y, uint16_t* line, int x0, int w) {
    int left = CENTER - half_width(y) - x0, right = CENTER + half_width(y) - x0;
    if (left < 0) left = 0;
    if (right > w) right = w;
    if (change.whole && !layout.round) {
        fill_pixels(line, w, change.bg);
        if (right > left && change.world) memset(line + left, 0, (right - left) * 2);
        return;
    }
    if (change.whole && change.bg) {                   // as LVGL has it: the rings on the colour of the theme. On black they are in the background
        fill_pixels(line, w, change.bg);
        bars_row(y + glass.dy, x0 + glass.dx, x0 + glass.dx + w, line);
        return;
    }
    const uint16_t* from = background + (y + glass.dy) * glass.w + x0 + glass.dx;
    if (left > 0) memcpy(line, from, left * 2);
    if (right < w) memcpy(line + right, from + right, (w - right) * 2);
    if (right > left) memset(line + left, UNPAINTED, (right - left) * 2);
}
static inline void darken(uint16_t* line, int from, int to, int k) {
    for (int x = from; x < to; x++) line[x] = mix565(line[x], 0, k);
}
static inline uint32_t swapped(uint32_t two) { return (two & 0x00ff00ffu) << 8 | (two >> 8 & 0x00ff00ffu); }
static inline void veil(uint16_t* line, int from, int to, uint16_t color) {
    const uint32_t half = swapped(color | (uint32_t)color << 16) >> 1 & 0x7bef7befu;
    if ((uintptr_t)(line + from) & 2 && from < to) {
        line[from] = (uint16_t)swapped((swapped(line[from]) >> 1 & 0x7befu) + (half & 0xffff));
        from++;
    }
    for (; from + 1 < to; from += 2) {
        uint32_t* const at = __builtin_assume_aligned(line + from, 4);
        uint32_t two;
        memcpy(&two, at, 4);
        two = swapped((swapped(two) >> 1 & 0x7bef7befu) + half);
        memcpy(at, &two, 4);
    }
    if (from < to) line[from] = (uint16_t)swapped((swapped(line[from]) >> 1 & 0x7befu) + (half & 0xffff));
}
// The rim of a round window, not a staircase.
static inline void smooth_rim(int y, uint16_t* line) {
    const int row = y < glass.gap ? glass.hole + 1 + y - glass.top : y >= CENTER ? y - CENTER : CENTER - 1 - y;
    if (y >= glass.gap && row >= glass.hole) return;
    uint16_t* middle = line + CENTER;
    const uint16_t outside = change.whole ? change.bg : 0;
    for (int k = rim_first[row], x = half_width(y) - 1; k < rim_first[row + 1]; k++, x--) {
        middle[x] = mix565(outside, middle[x], rim_cover[k]);
        middle[-1 - x] = mix565(outside, middle[-1 - x], rim_cover[k]);
    }
}

// ---- Under the lettering
//
// Whatever stands behind the clock, a wall, a lamp's cord, a roof or the crown of a tree, falls off to black towards
// the top as the sky does at night: in every room, in every door and whenever the camera is close. With nothing but
// the sky there it stays as it is. And where the spinner's word stands on the land, what is pale there is no paler
// than a street at dusk, a pixel at a time: so it needs no plank, and dark ground stays as it is.

static struct Under { float top, end; uint8_t foot[64]; int from; } under;      // foot: so much is taken off a pixel with so much green, of 32
static float shade, shade_at;          // so much of that there is behind the clock, and just now
#define FOOT_RISES 16
void shade_ready(void) {
    shade_at = shade * (change.on ? change.dim : 1);
    under.top = glass.top;
    under.end = glass.quiet_from + .7f / glass.quiet_step;
    under.from = layout.word_top ? 9999 : (int)on_picture_y(layout.word.y) - 14 - FOOT_RISES;
    for (int g = 0; g < 64; g++) under.foot[g] = g <= 14 ? 0 : (uint8_t)(32.5f - 32 * (14 + .16f * (g - 14)) / g);
}
void shade_reset(void) { shade = 0; }
void shade_tick(void) {
    if (!stage_count) return;          // on the way from the meters there is no place yet
    const int wanted = PLACES[stage_top()->place].inside || door_grows() > 1.25f || pic.nearness > 6.5f;
    shade = toward(shade, wanted, TICK / 700);
}
static inline void dimmer(uint16_t* line, int from, int to, uint32_t k) {      // k of 32 of it
    if (k >= 32) return;
    if (from < to && (uintptr_t)(line + from) & 2) line[from] = mix565(0, line[from], k), from++;
    for (; from + 1 < to; from += 2) {
        uint32_t two;
        memcpy(&two, line + from, 4);
        two = swapped(two);
        two = ((two & 0x07e0f81fu) * k >> 5 & 0x07e0f81fu) | ((two >> 5 & 0x07c0f83fu) * k & 0xf81f07e0u);
        two = swapped(two);
        memcpy(line + from, &two, 4);
    }
    if (from < to) line[from] = mix565(0, line[from], k);
}
static void shade_rows(int y0, int y1, uint16_t* buf, int x0, int w) {
    for (int y = y0; y < y1; y++) {
        const int top = shade_at > 0 && y < under.end, foot = y >= under.from && call.word > 0;
        if (!top && !foot) continue;
        int from = CENTER - half_width(y) - x0, to = CENTER + half_width(y) - x0;
        if (from < 0) from = 0;
        if (to > w) to = w;
        uint16_t* line = buf + (y - y0) * w;
        if (top) {
            const float v = clampf((y - under.top) / (under.end - under.top), 0, 1);
            dimmer(line, from, to, (uint32_t)(32 * (1 - shade_at * (1 - v * v * (3 - 2 * v))) + .5f));
            continue;
        }
        const int most = (int)(32 * call.word * clampf((y - under.from) * (1.0f / FOOT_RISES), 0, 1));
        for (int x = from; x < to; x++) {
            const uint32_t c = line[x], g = (c << 3 & 0x38) | (c >> 13 & 7);
            const int less = under.foot[g] * most >> 5;
            if (less) line[x] = mix565(line[x], 0, less);
        }
    }
}

// The clock is before everything in the window. Around it the background has it
// already, but for the pictures that are painted without one.
static void clock_paint(int y0, int y1, uint16_t* buf, int x0, int w) {
    int box[4];
    if (!clock_box(box)) return;
    for (int y = box[1] - glass.dy > y0 ? box[1] - glass.dy : y0; y < y1 && y < box[3] - glass.dy; y++) {
        const int half = change.whole && change.bg ? glass.w : half_width(y), from = CENTER - half > x0 ? CENTER - half : x0, to = CENTER + half < x0 + w ? CENTER + half : x0 + w;
        clock_row(y + glass.dy, from + glass.dx, to + glass.dx, buf + (y - y0) * w + from - x0);
    }
}

// Rows that are all in one strip.
static inline void IRAM_ATTR shapes_paint(int y0, int y1, uint16_t* buf, int x0, int w) {
    for (int near = 0; near < 2; near++) {
        const ShapeList list = strip_shapes[near][strip_of_row[y0 + glass.dy]];
        for (int k = list.first; k != list.next; k++) {
            if (k % BUNDLE == BUNDLE - 1) k = shape_numbers[k];
            const Shape* s = &shapes[shape_numbers[k]];
            const int from = s->y0 > y0 ? s->y0 : y0, to = s->y1 < y1 ? s->y1 : y1;
            if (from >= to) continue;
            uint16_t* line = buf + (from - y0) * w - x0;       // pixel 0 of the picture
            switch (s->kind) {
            case SHAPE_WORDS:
                words_paint(y0, y1, buf, x0, w, 0);
                parts_paint(y0 + glass.dy, y1 + glass.dy, buf, x0 + glass.dx, w, 1);
                continue;
            case SHAPE_FLOOR:
                for (int y = from; y < to; y++, line += w) floor_row(change.floor.dial, pic.cam_x, change.floor.c, change.floor.k, y + glass.dy, x0 + glass.dx, x0 + w + glass.dx, line + x0, 1);
                continue;
            case SHAPE_SKY:
                for (int y = from; y < to; y++, line += w) sky_row(y, line);
                continue;
            case SHAPE_ORB:
                for (int y = from; y < to; y++, line += w) sky_orb_row(y, line, s->c);
                continue;
            case SHAPE_TREE:
                for (int y = from; y < to; y++, line += w) tree_row(y, line);
                continue;
            case SHAPE_CLAWD:
                for (int y = from; y < to; y++, line += w) {
                    int left = CENTER - half_width(y), right = CENTER + half_width(y);
                    if (s->xr > s->xl) {     // he is seen through a door
                        if (left < s->xl) left = s->xl;
                        if (right > s->xr) right = s->xr;
                    }
                    if (left < right) body_row(s->c ? &guests[s->c - 1] : him, y, line, left, right);
                }
                continue;
            }
            const int skipped = from - s->y0;
            int32_t xl = s->xl * 4 + s->dl * skipped, xr = s->xr * 4 + s->dr * skipped;      // in 1/128 px
            for (int y = from; y < to; y++, line += w, xl += s->dl, xr += s->dr) {
                const int left = CENTER - half_width(y), right = CENTER + half_width(y);
                int a = (xl + 64) >> 7, b = (xr + 64) >> 7;
                if (a < left) a = left;
                if (b > right) b = right;
                if (b <= a) continue;
                if (s->kind == SHAPE_FILL) fill_pixels(line + a, b - a, s->c);
                else if (s->kind == SHAPE_VEIL) veil(line, a, b, s->c);
                else if (s->kind >= SHAPE_SMOKE) for (int x = a; x < b; x++) line[x] = mix565(line[x], s->c, s->kind - SHAPE_SMOKE);
                else darken(line, a, b, s->c ? s->c : 18);
            }
        }
    }
}
void IRAM_ATTR vg_rows(int y0, int y1, uint16_t* buf, int x0, int w) {
    y0 -= glass.dy;
    y1 -= glass.dy;
    x0 -= glass.dx;
    for (int y = y0; y < y1; y++) start_row(y, buf + (y - y0) * w, x0, w);
    for (int from = y0, to; from < y1; from = to) {
        for (to = from + 1; to < y1 && strip_of_row[to + glass.dy] == strip_of_row[from + glass.dy]; to++) {}
        shapes_paint(from, to, buf + (from - y0) * w, x0, w);
    }
    if ((shade_at > 0 || y1 > under.from) && !(change.on && !change.world)) shade_rows(y0, y1, buf, x0, w);
    if (layout.round && !(change.on && !change.world)) for (int y = y0; y < y1; y++) smooth_rim(y, buf + (y - y0) * w - x0);
    if (layout.open) clock_paint(y0, y1, buf, x0, w);
    words_paint(y0, y1, buf, x0, w, 1);
    parts_paint(y0 + glass.dy, y1 + glass.dy, buf, x0 + glass.dx, w, 0);
}
