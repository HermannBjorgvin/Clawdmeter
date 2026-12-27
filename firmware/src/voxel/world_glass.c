// The glass: from the layout for this panel (world_layouts.c) to everything
// the rest needs to know about it, and the memory for all of it.
#include "world_dial.h"
#include "world_parts.h"
#include "world_weather.h"
#include <stdlib.h>
#include <string.h>

Glass glass;
uint16_t* background;
uint8_t* half_widths;
uint16_t* rim_first;
uint8_t* rim_cover;

// The acts (tools/voxel/acts.py) come to the glass and go back over distances
// that make him 5, 7 and 12 pixels a cell on the round panel they were made
// for. Here he shall be layout.pixels.
#define ROUND_FOCAL 440
#define WAITING_Z (ROUND_FOCAL / 7.0)
#define NEAR_Z    (ROUND_FOCAL / 12.0)
static void distances(void) {
    const uint8_t* q = layout.pixels;
    const double waiting = LANE_Z * q[0] / (double)q[1], near = LANE_Z * q[0] / (double)q[2];
    glass.focal = LANE_Z * q[0];
    glass.same_distances = q[0] == 5 && q[1] == 7 && q[2] == 12;
    glass.waiting_z = (float)waiting;
    glass.near_z = (float)near;
    glass.way_far = (float)((LANE_Z - waiting) / (LANE_Z - WAITING_Z));
    glass.way_near = (float)((waiting - near) / (WAITING_Z - NEAR_Z));
}
float glass_z(float z) {
    if (glass.same_distances) return z;
    const float middle = (float)WAITING_Z, near = (float)NEAR_Z;
    return z > middle ? glass.waiting_z + (z - middle) * glass.way_far : glass.near_z + (z - near) * glass.way_near;
}

#define AIR 6                          // rows under a line for what hangs from its letters, and some sky
#define ROOMY 18                        // cells from the middle to the sun: with fewer whatever flies meets it
float glass_ceiling(float z, int away) {
    const int disc = (int)(6.5f * layout.orb_pixel);
    int low = layout.clock.y;
    if (!away && layout.orb_top - disc > low && layout.orb_dx - disc < ROOMY * layout.pixels[0]) low = layout.orb_top + disc;
    return CAMERA_H + (glass.horizon_home - on_picture_y(low) - AIR) * (LANE_Z + z) / glass.focal;
}

// So high is a wall that far behind his lane that ends at the top of the glass, also when he looks at it from the hall.
int walls_high(float z, int least) { return (int)clampf(CAMERA_H + (glass.horizon_home - glass.top) * (LANE_Z + z + HALL_LONG) / glass.focal + 2, least, 200); }

static Layout layout_home;             // before it wanders (world_wander.c)
static void glass_of_layout(void) {
    const int w = glass.w, h = glass.h;
    if (layout.round) {
        glass.dx = w / 2 - CENTER + glass.ox;
        glass.dy = h / 2 - CENTER + glass.oy;
        glass.hole = layout.hole;
        glass.left = CENTER - glass.hole;
        glass.right = glass.bottom = CENTER + glass.hole;
        glass.top = layout.open ? -glass.dy : glass.left;
    } else {
        glass.dx = (layout.window.left + layout.window.right) / 2 - CENTER;
        glass.dy = h / 2 - CENTER;
        glass.hole = 0;
        glass.left = layout.window.left - glass.dx;
        glass.right = layout.window.right - glass.dx;
        glass.top = layout.window.top - glass.dy;
        glass.bottom = layout.window.bottom - glass.dy;
    }
    glass.horizon_home = layout.horizon[0] - glass.dy;
    glass.horizon_call = layout.horizon[1] - glass.dy;
    glass.quiet_from = on_picture_y(layout.quiet_from);
}
int vg_glass(int w, int h, int corner) {
    if (w > VG_MAX_W || h > VG_MAX_H || !layout_choose(w, h, corner == VG_ROUND)) return 0;
    layout_home = layout;
    glass.w = w;
    glass.h = h;
    glass.corner = corner;
    glass.ox = glass.oy = 0;
    wander_forget();
    glass_of_layout();
    distances();
    glass.sky_scale = glass.focal / ROUND_FOCAL;
    glass.quiet_step = 1.0f / layout.quiet_rows;
    glass.behind_clock = layout.clock.face == VG_T56 ? .42f : .28f;
    // The scenery (world_home.c, world_day.c) begins where it can't be seen
    // on a window 480 wide and 6 pixels a cell.
    const float half = (glass.right - glass.left) * .5f;
    glass.wide = fmaxf(half / glass.focal * (528 / 240.0f), 1);
    // No row has more blocks than there is room for.
    glass.coarse_z[0] = 216;
    while (glass.coarse_z[0] > 40 && 2 * (half + 4) * (glass.coarse_z[0] + 8) / glass.focal > 4 * (MAX_ROW_BLOCKS - 3)) glass.coarse_z[0] -= 8;
    glass.coarse_z[1] = 312;
    while (glass.coarse_z[1] > glass.coarse_z[0] && 2 * (half + 4) * (glass.coarse_z[1] + 16) / glass.focal > 8 * (MAX_ROW_BLOCKS - 3)) glass.coarse_z[1] -= 16;
    return 1;
}
int vg_window(int* x, int* y, int* w, int* h) {
    if (change.whole) {
        *x = change.window[0];
        *y = change.window[1];
        *w = change.window[2] - *x;
        *h = change.window[3] - *y;
        return 1;
    }
    *x = (glass.left + glass.dx) & ~1;
    *y = (glass.top + glass.dy) & ~1;
    *w = ((glass.right + glass.dx + 1) & ~1) - *x;
    *h = ((glass.bottom + glass.dy + 1) & ~1) - *y;
    if (*x + *w > glass.w) *w = glass.w - *x;      // a panel of odd pixels
    if (*y + *h > glass.h) *h = glass.h - *y;
    return 0;
}

// How far in from the side a round corner reaches on this row of the panel.
static int corner_at(int row) {
    const float r = glass.corner == VG_ROUND ? glass.h * .5f : glass.corner;
    const float in = r - fminf(row + .5f, glass.h - row - .5f);
    return in <= 0 ? 0 : (int)ceilf(r - sqrtf(fmaxf(r * r - in * in, 0)));
}
void glass_visible(int y0, int y1, int window, int* left, int* right) {
    const int first = y0 + glass.dy, last = y1 - 1 + glass.dy;
    int in = first < 0 || last >= glass.h ? glass.w / 2 : corner_at(first);
    if (last < glass.h && last >= 0 && corner_at(last) > in) in = corner_at(last);
    *left = in - glass.dx;
    *right = glass.w - in - glass.dx;
    if (!window) return;
    const int edge0 = CENTER - half_width(first < 0 ? -glass.dy : y0), edge1 = CENTER - half_width(last >= glass.h ? glass.h - 1 - glass.dy : y1 - 1);
    const int edge = edge0 > edge1 ? edge0 : edge1;
    if (edge > *left) *left = edge;
    if (2 * CENTER - edge < *right) *right = 2 * CENTER - edge;
}

// ---- The shape of the window, row by row

static void window_straight(void) {
    for (int y = glass.top; y < glass.bottom; y++) half_widths[y + glass.dy] = (glass.right - glass.left) / 2;
}
static void window_round(void) {
    const float r = glass.hole + .5f;
    int n = 0;
    for (int row = 0; row < glass.hole; row++) {   // from the middle outwards
        const float dy = row + .5f;
        int half = (int)(sqrtf(r * r - dy * dy) + .5f);
        if (half > glass.hole) half = glass.hole;
        half_widths[CENTER + row + glass.dy] = half_widths[CENTER - 1 - row + glass.dy] = half;
        rim_first[row] = n;
        for (int x = half - 1; x >= 0 && n < MAX_RIM; x--) {
            const float dx = x + .5f;
            const float inside = clampf(r - sqrtf(dx * dx + dy * dy), 0, 1);
            if (inside >= 1) break;
            rim_cover[n++] = (uint8_t)(32 * sqrtf(inside) + .5f);
        }
    }
    rim_first[glass.hole] = n;
    glass.gap = glass.top;
}
// And between the ends of the rings it goes on, up to the edge of the glass, as far from them as it is all the way round. open:
// where they end, so far from the top (world_bars.c). They close when there is no clock, and it with them.
#define FROM_THE_RINGS 4
void glass_opens(float open) {
    if (!layout.open || !half_widths) return;
    const float out = glass.w * .5f + ROUND_FAR + 1, s = sinf(open), c = cosf(open), r = glass.hole + .5f;
    int n = rim_first[glass.hole];
    uint16_t* const first = rim_first + glass.hole + 1;
    const int before = glass.gap;
    glass.gap = glass.top;
    for (int y = glass.top; y < CENTER; y++) {
        const float dy = CENTER - y - .5f, disc = dy < r ? sqrtf(r * r - dy * dy) : 0, side = (dy * s - FROM_THE_RINGS) / c + .5f, half = fminf(side, sqrtf(fmaxf(out * out - dy * dy, 0)));
        if (half <= disc && dy < r) {  // from here on it is the round one
            if (y >= before) break;
            half_widths[y + glass.dy] = (int)fminf(disc + .5f, glass.hole);
            continue;
        }
        half_widths[y + glass.dy] = half > 0 ? (int)(half + .5f) : 0;
        glass.gap = y + 1;
        if (y - glass.top >= MAX_GAP) break;
        first[y - glass.top] = n;
        for (int x = half_widths[y + glass.dy] - 1; x >= 0 && n < MAX_RIM; x--) {
            const float inside = clampf((side - x - .5f) * c, 0, 1);
            if (inside >= 1) break;
            rim_cover[n++] = (uint8_t)(32 * sqrtf(inside) + .5f);
        }
        first[y - glass.top + 1] = n;
    }
}

// All of it, so far from where it belongs. The background has to follow.
void glass_moves(int ox, int oy) {
    layout = layout_home;
    glass.ox = ox;
    glass.oy = oy;
    Line* const lines[] = {&layout.say[0], &layout.say[1], &layout.clock, &layout.clock_ampm, &layout.word, &layout.fps};
    for (int i = 0; i < 6; i++) {
        if (!lines[i]->y) continue;
        lines[i]->y += oy;
        if (!layout.round) lines[i]->dx += ox;
    }
    int16_t* const rows[] = {&layout.quiet_from, &layout.starless[0].top, &layout.starless[0].bottom, &layout.starless[1].top, &layout.starless[1].bottom, &layout.orb_top};
    for (int i = 0; i < 6; i++) *rows[i] += oy;
    layout.horizon[0] += oy;
    layout.horizon[1] += oy;
    if (!layout.round) {
        layout.window.bottom += oy;
        for (int i = 0; i < 2; i++) {
            layout.starless[i].dx += ox;
            layout.bar_y[i] += oy;
        }
        if (layout.word_top) layout.word_top += oy;
    }
    glass_of_layout();
    memset(half_widths, 0, VG_MAX_H + 1);
    if (layout.round) window_round(), bars_window(); else window_straight();
}

// While the change is on a straight window reaches down to row bottom of the
// panel, and is only seen above row seen.
static int not_at_rest;
void glass_reach(int bottom, int seen) {
    not_at_rest = bottom != layout.window.bottom || seen != bottom;
    glass.bottom = bottom - glass.dy;
    for (int row = layout.window.top; row < glass.h; row++) half_widths[row] = row < bottom && row < seen ? (glass.right - glass.left) / 2 : 0;
}
void glass_at_rest(void) {
    if (not_at_rest) glass_reach(layout.window.bottom, layout.window.bottom);
}

// ---- Memory

static void* from_heap(unsigned bytes, int fast) {
    (void)fast;
    return calloc(1, bytes);
}
void* (*vg_alloc)(unsigned bytes, int fast) = from_heap;
void (*vg_release)(void*) = free;

// The rows, and where the lists of the shapes begin and end.
int vg_fast(int on) {
    if (on && !rows) {
        rows = vg_alloc(MAX_ROWS * sizeof(Row) + 2 * sizeof(*strip_shapes), 2);
        row_count = 0;
        if (!rows) return 0;
        strip_shapes = (void*)(rows + MAX_ROWS);
        shapes_reset();
        weather_opened();
    } else if (!on && rows) {
        vg_release(rows);
        rows = 0;
        strip_shapes = 0;
        row_count = 0;
    }
    return rows != 0;
}
void vg_quit(void) {
    vg_change_end();
    vg_fast(0);
    sent_close();
    if (block_pool) vg_release(block_pool);
    if (remembered) vg_release(remembered);
    if (shapes) vg_release(shapes);
    if (guests) vg_release(guests);
    if (own_parts) vg_release(own_parts);
    if (row_blocks) vg_release(row_blocks);
    weather_memory(0);
    tree_memory(0);
    runs_memory(0);
    block_pool = 0;
    remembered = 0;
    shapes = 0;
    guests = 0;
    props = 0;
    parts = own_parts = 0;
    bars_open(0);
    row_blocks = 0;
    him = 0;
    rim_first = 0;
    half_widths = strip_of_row = 0;
    world_forget();
}
int vg_init(uint16_t* bg) {
    background = bg;
    if (!row_blocks) {                 // the small tables that are read all the time. First: then they find a small gap
        row_blocks = vg_alloc(MAX_ROWS * sizeof(*row_blocks) + sizeof(*him) + RIM_ROWS * sizeof(*rim_first) + 2 * (VG_MAX_H + 1), 2);
        if (!row_blocks) return 0;
        him = (Body*)(row_blocks + MAX_ROWS);
        rim_first = (uint16_t*)(him + 1);
        half_widths = (uint8_t*)(rim_first + RIM_ROWS);
        strip_of_row = half_widths + VG_MAX_H + 1;
    }
    if (!shapes) {
        block_pool = vg_alloc(MAX_BLOCKS * sizeof(Block), 1);
        remembered = vg_alloc(MAX_REMEMBERED * sizeof(Remembered), 0);
        shapes = vg_alloc(MAX_SHAPES * sizeof(Shape) + (MAX_BUNDLES + 1) * BUNDLE * sizeof(uint16_t) + SKY_BYTES, 0);
        shape_numbers = (uint16_t*)(((uintptr_t)(shapes + MAX_SHAPES) + 63) & ~(uintptr_t)63);
        sky_open(shape_numbers + MAX_BUNDLES * BUNDLE);
        guests = vg_alloc(MAX_GUESTS * sizeof(Body) + MAX_PROPS * sizeof(Prop) + MAX_LETTERS * sizeof(Letter) + MAX_PIECES * sizeof(Piece) + sizeof(VgRings) + MAX_BOXES * sizeof(*word_boxes) + MAX_RIM + 3 + 2 * MAX_ROWS * sizeof(*paged_rows), 0);
        if (guests) {                  // one piece for all the small lists
            props = (Prop*)(guests + MAX_GUESTS);
            letters = (Letter*)(props + MAX_PROPS);
            pieces = (Piece*)(letters + MAX_LETTERS);
            VgRings* const rings = (VgRings*)(pieces + MAX_PIECES);
            bars_open(rings);
            word_boxes = (WordBox*)(rings + 1);
            rim_cover = (uint8_t*)(word_boxes + MAX_BOXES);
            paged_rows = (PagedRow*)(((uintptr_t)(rim_cover + MAX_RIM) + 3) & ~(uintptr_t)3);
        }
    }
    if (!own_parts) own_parts = vg_alloc(sizeof(Parts), 0);
    weather_memory(1);
    tree_memory(1);
    if (!runs_memory(1) || !sent_open() || !vg_fast(1) || !block_pool || !remembered || !shapes || !props || !own_parts) return 0;
    if (!change.on) parts = own_parts;
    memset(remembered, 0, MAX_REMEMBERED * sizeof(Remembered));
    memset(bg, 0, glass.w * glass.h * 2);
    memset(half_widths, 0, VG_MAX_H + 1);
    vg_strips(0, 8);                   // whoever paints in others says so
    if (layout.round) window_round(), bars_window(); else window_straight();
    words_init();
    return 1;
}
