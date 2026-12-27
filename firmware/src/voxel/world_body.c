// A Clawd with a body: him, and the guests of the jazz club. The artist drew one.
// Where he is turned, the shaded cells on the outside of a drawing are his side,
// and the others lie in the crease where an arm meets him. So all it takes is a
// drawing, and a new one that is shaded the same way has its depth by itself.
//   body_read   what each piece of the drawing is, and how large the body is
//   body_draw   behind his front, as flat shapes: side, tops, and the ends of arms and legs
//   body_row    his front, straight from the drawing
#include "world_shapes.h"
#include <stdlib.h>
#include <string.h>

// How bright he is where he doesn't face us. His front is 1.
#define CREASE_TONE .83f               // where an arm comes out of him, and under his belly
#define SIDE_TONE .78f
#define END_TONE .66f                  // the ends of arms and legs, and what an arm keeps the light from
#define TOP_TONE 1.10f
#define TOP_MORE 14                    // and so much is added
// In cells: how far his top reaches up behind his front, and how thick his arms
// and legs are.
#define BODY_UP .95f
#define LIMB_UP .46f
#define LIMB_ASIDE .62f

Body* guests;

#define MIN_ARM 2                      // whatever sticks out less is none
enum { FRONT, SIDE, UNDER };           // UNDER: the top of a leg, in the shade of his belly

// Where a piece begins and ends on the glass, the way he faces.
static inline int from_of(const Body* b, const Run* r) { return b->mirrored ? 55 - r->to : r->from; }
static inline int to_of(const Body* b, const Run* r) { return b->mirrored ? 55 - r->from : r->to; }
static inline int width_of(const Run* r) { return r->to - r->from; }
// The colour of a piece on its top and its ends: a crease is only shaded in front.
static inline int color_of(const Run* r) { return r->color == SHADE_COLOR ? 0 : r->color; }
static inline int part_of(const Body* b, int i) { return i - b->run0 < MAX_PIECES_OF_HIM ? b->part[i - b->run0] : FRONT; }
// The piece that touches this one on the left (-1) or on the right (1), below 0: none.
static int neighbour(const Body* b, int i, int way) {
    const int k = (way < 0) != b->mirrored ? i - 1 : i + 1;
    if (k < b->run0 || k >= b->run1 || CLAWD_RUNS[k].row != CLAWD_RUNS[i].row) return -1;
    return CLAWD_RUNS[k].from == CLAWD_RUNS[i].to || CLAWD_RUNS[k].to == CLAWD_RUNS[i].from ? k : -1;
}

// ---- What is what in the drawing

// The colours up to this one are his own: orange, the black of his eyes, the shade.
static inline int is_him(const Run* r) { return r->color <= SHADE_COLOR; }
// Nothing of him is further out on that side. What he sits in or holds may be.
static int is_outermost(const Body* b, int i) {
    const int step = (b->side < 0) != b->mirrored ? -1 : 1;
    for (int k = i + step; k >= b->run0 && k < b->run1 && CLAWD_RUNS[k].row == CLAWD_RUNS[i].row; k += step) if (is_him(&CLAWD_RUNS[k])) return 0;
    return 1;
}
// Narrow, nothing on either side, and his belly right above it: rows above0 to above1.
static int is_top_of_leg(const Body* b, int i, int above0, int above1) {
    const Run* r = &CLAWD_RUNS[i];
    if (r->color || width_of(r) > 4 || neighbour(b, i, -1) >= 0 || neighbour(b, i, 1) >= 0) return 0;
    for (const Run* a = &CLAWD_RUNS[above0]; a < &CLAWD_RUNS[above1]; a++)
        if (a->row == r->row - 1 && !a->color && width_of(a) >= 8 && a->from <= r->from && a->to >= r->to) return 1;
    return 0;
}
// How wide he is without his arms, when he faces us. His arms come and go, and
// so does the corner of a head he holds askew: his body is what lies furthest in
// on at least three rows.
static void read_trunk(Body* b) {
    uint8_t lefts[56] = {0}, rights[56] = {0};
    for (int i = b->run0, end; i < b->run1; i = end) {
        end = i + 1;
        if (!is_him(&CLAWD_RUNS[i])) continue;
        while (end < b->run1 && is_him(&CLAWD_RUNS[end]) && CLAWD_RUNS[end].row == CLAWD_RUNS[i].row && CLAWD_RUNS[end].from == CLAWD_RUNS[end - 1].to) end++;
        const int from = CLAWD_RUNS[i].from, to = CLAWD_RUNS[end - 1].to;
        if (to - from < 14) continue;
        b->belly = CLAWD_RUNS[i].row;
        if (++lefts[from] >= 3 && from > b->trunk_from) b->trunk_from = from;
        if (++rights[to] >= 3 && (!b->trunk_to || to < b->trunk_to)) b->trunk_to = to;
    }
    if (b->mirrored) {
        const int from = b->trunk_from;
        b->trunk_from = b->trunk_to ? 55 - b->trunk_to : 0;
        b->trunk_to = from ? 55 - from : 0;
    }
}
// What stands on the ground: its shadow is as wide, and smaller while he is in
// the air.
static void read_shadow(Body* b) {
    int low = 0, from = 99, to = 0;
    for (int i = b->run0; i < b->run1; i++) if (CLAWD_RUNS[i].row + 1 > low) low = CLAWD_RUNS[i].row + 1;
    for (int i = b->run0; i < b->run1; i++) {
        if (CLAWD_RUNS[i].row + 4 < low) continue;
        if (CLAWD_RUNS[i].from < from) from = CLAWD_RUNS[i].from;
        if (CLAWD_RUNS[i].to > to) to = CLAWD_RUNS[i].to;
    }
    const float air = clampf((37 - low) / 9.0f, 0, 1), half = (to - from) * .5f * (1 - .33f * air), middle = (from + to) * .5f - 27;
    b->shadow_from = b->x + ((b->mirrored ? 1 - middle : middle) - half) * b->q;
    b->shadow_to = b->x + ((b->mirrored ? 1 - middle : middle) + half) * b->q;
}
// One of his colours so bright, in this light.
static inline uint16_t lit(const Body* b, int color, float k, float more) {
    const uint16_t swapped = b->colors[color], c = (uint16_t)(swapped << 8 | swapped >> 8);
    return rgb565(((c >> 11) * 8.226f * k + more) * b->light[0], (((c >> 5) & 63) * 4.048f * k + more) * b->light[1], ((c & 31) * 8.226f * k + more) * b->light[2]);
}
void body_read(Body* b) {
    const float q = b->q;
    b->run0 = FRAME_RUNS[b->frame][0];
    b->run1 = FRAME_RUNS[b->frame][1];
    b->side = (FRAME_SIDE[b->frame] > 0) - (FRAME_SIDE[b->frame] < 0);
    if (b->mirrored) b->side = -b->side;
    b->corner = b->deep = 0;
    for (int row = b->run0, above = row, end; row < b->run1; above = row, row = end) {
        for (end = row; end < b->run1 && CLAWD_RUNS[end].row == CLAWD_RUNS[row].row; end++) {}
        for (int i = row; i < end; i++) {
            const Run* r = &CLAWD_RUNS[i];
            const int side = b->side && r->color == SHADE_COLOR && is_outermost(b, i);
            if (side && !b->deep) {
                b->deep = width_of(r);
                b->corner = b->side < 0 ? to_of(b, r) : from_of(b, r);
            }
            if (i - b->run0 < MAX_PIECES_OF_HIM) b->part[i - b->run0] = side ? SIDE : is_top_of_leg(b, i, above, row) ? UNDER : FRONT;
        }
    }
    b->trunk_from = b->trunk_to = 0;
    if (!b->side) read_trunk(b);

    b->left = b->x - (b->mirrored ? 28 : 27) * q;
    b->top = b->feet - 37 * q;
    b->turned = clampf(b->turn * b->side, 0, 1);
    b->back_x = b->side * b->deep * q * b->solid * b->turned;
    b->back_y = BODY_UP * q * b->solid;
    b->limb_x = LIMB_ASIDE * q * b->solid * b->turn;
    b->limb_y = LIMB_UP * q * b->solid;
    if (b->thick > 0) {                // a thing is as deep all over
        b->back_x = b->limb_x *= b->thick;
        b->back_y = b->limb_y *= b->thick;
    }
    if (q == (int)q) {                 // standing at rest he is on whole pixels
        b->left = (int)(b->left + .5f);
        b->top = (int)(b->top + .5f);
        b->back_y = (int)(b->back_y + .5f);
        if (b->thick > 0) b->back_x = floor_int(b->back_x + .5f);
        b->limb_x = floor_int(b->limb_x + .5f);
        b->limb_y = (int)(b->limb_y + .5f);
    }
    read_shadow(b);

    const int noon = b->light[0] == 1 && b->light[1] == 1 && b->light[2] == 1;
    for (int i = 0; i < N_CLAWD_COLORS; i++) b->front[i] = noon ? b->colors[i] : lit(b, i, 1, 0);
    const uint16_t crease = lit(b, 0, CREASE_TONE, 0);
    const int solid = (int)(32 * b->solid);
    b->front[SHADE_COLOR] = mix565(b->front[SHADE_COLOR], crease, solid);      // on the meters it is the artist's own
    b->under = mix565(b->front[0], crease, solid);
    b->rim = b->moon > .05f ? (int)fmaxf(1, q * .22f + .3f) : 0;
}

// ---- Behind his front, as shapes

// As flat as on the meters his side is in the shade the artist gave it.
static uint16_t side_color(const Body* b, float tone) {
    return mix565(b->front[SHADE_COLOR], lit(b, 0, 1 - (1 - tone) * b->turned, 0), (int)(32 * b->solid));
}

// The cells of one row of him, a bit each.
typedef struct {
    int row, end;                      // end: where in CLAWD_RUNS the next row begins
    uint64_t all, front, own;          // of these the ones that face us, and of those the ones in his own orange, shaded or not
} Cells;
static Cells cells_of(const Body* b, int i) {
    Cells c = {CLAWD_RUNS[i].row, i, 0, 0, 0};
    for (; c.end < b->run1 && CLAWD_RUNS[c.end].row == c.row; c.end++) {
        const Run* r = &CLAWD_RUNS[c.end];
        const uint64_t mine = ((1ull << width_of(r)) - 1) << from_of(b, r);
        c.all |= mine;
        if (part_of(b, c.end) == SIDE) continue;
        c.front |= mine;
        if (!color_of(r)) c.own |= mine;
    }
    return c;
}
static inline int has(uint64_t cells, int x) { return x >= 0 && (cells >> x) & 1; }

// A piece of his side: some rows of one width. near is its edge at his front,
// far the one that goes back. of_body: his front goes on beside it, or else it is
// the leg on that side. open: nothing of him is above.
typedef struct { int near, far, row0, row1, of_body, open; } Slab;
#define MAX_SLABS 24
static int read_slabs(const Body* b, Slab* s) {
    int n = 0;
    Cells above = {-1, 0, 0, 0, 0};
    for (int i = b->run0; i < b->run1; i = above.end) {
        const Cells here = cells_of(b, i);
        for (; i < here.end; i++) {
            if (part_of(b, i) != SIDE) continue;
            const Run* r = &CLAWD_RUNS[i];
            const int from = from_of(b, r), to = to_of(b, r);
            const uint64_t mine = ((1ull << (to - from)) - 1) << from;
            const Slab one = {b->side < 0 ? to : from, b->side < 0 ? from : to, r->row, r->row + 1, neighbour(b, i, -b->side) >= 0, above.row != r->row - 1 || !(above.all & mine)};
            Slab* last = &s[n - 1];
            if (n && last->near == one.near && last->far == one.far && last->of_body == one.of_body && last->row1 == one.row0) last->row1++;
            else if (n < MAX_SLABS) s[n++] = one;
        }
        above = here;
    }
    return n;
}
static inline int slab_width(const Slab* s) { return abs(s->near - s->far); }
// The ground goes up as it goes back, and so does his side. Rows row0 to row1 of
// it: so many pixels higher are the upper edge at its near and its far end, and
// the lower edge.
static void side_draw(const Body* b, const Slab* s, float up_near, float up_far, float low_near, float low_far, uint16_t color) {
    const float y0 = b->top + s->row0 * b->q, y1 = b->top + s->row1 * b->q;
    shape_flank(b->left + s->near * b->q, y0 - up_near, y1 - low_near, b->left + s->far * b->q, y0 - up_far, y1 - low_far, color, SHAPE_FILL);
}
// Two slabs of the body one of which stands out a cell or two.
static int is_ledge(const Slab* a, const Slab* b) {
    const int out = abs(a->near - b->near);
    return a->of_body && b->of_body && out && out < 3;
}
// Slab k, of his body.
static void side_of_body(const Body* b, const Slab* s, int n, int k) {
    const Slab *here = &s[k], *next = k + 1 < n ? here + 1 : 0;
    const int wide = slab_width(here);
    const float full = wide < b->deep ? b->back_y * wide / b->deep : b->back_y, back = full * b->turned;
    if (b->turned < 1 && here->open) { // it still swings back: so much of his top is over it
        const float y = b->top + here->row0 * b->q;
        shape_flank(b->left + here->near * b->q, y - b->back_y, y + 1, b->left + here->far * b->q, y - b->back_y, y - back + 1, lit(b, 0, TOP_TONE, TOP_MORE), SHAPE_FILL);
    }
    // No gap where the next one stands out. A leg that swings back reaches
    // further than his side: that goes down to it.
    const int over = k && is_ledge(here - 1, here), under = next && is_ledge(here, next);
    const int leg = next && next->of_body && next->near == here->near ? slab_width(next) : 0;
    const float low = leg > wide && leg > b->deep ? b->back_y * b->turned * wide / leg - 1 : back - under;
    side_draw(b, here, over, back + over, -under, low, side_color(b, SIDE_TONE));
}
// The leg on that side hangs from the lower edge of the body, body: up to its
// corner that goes up, and beyond it is level. The leg stands flat, as far back as
// its middle: returns how far up that is. more: this hangs from a piece of the
// leg, which said so. next: what comes below it, 0: nothing.
static float side_of_leg(const Body* b, const Slab* leg, const Slab* body, const Slab* next, int more, float up) {
    const float back = b->back_y * b->turned;
    const int deep = slab_width(body), corner = body->far;
    float at[3];                       // how far up the body ends over its near edge, the corner and its far edge
    const int x[3] = {leg->near, corner, leg->far};
    for (int i = 0; i < 3; i++) at[i] = more ? up : back * clampf(abs(x[i] - body->near) / (float)deep, 0, 1);
    if (!more) up = (at[0] + at[2]) * .5f;
    const float low = next && next->of_body && next->row0 == leg->row1 ? 0 : up;       // no slit over a foot he has in front of it
    const int bent = !more && (corner - leg->near) * (leg->far - corner) > 0;
    Slab piece = *leg;
    if (bent) {
        piece.far = corner;
        side_draw(b, &piece, at[0] + 1, at[1] + 1, low, low, side_color(b, SIDE_TONE));
        piece.near = corner;
        piece.far = leg->far;
        at[0] = at[1];
    }
    side_draw(b, &piece, at[0] + 1, at[2] + 1, low, low, side_color(b, SIDE_TONE));
    return up;
}
static void sides(const Body* b) {
    Slab s[MAX_SLABS];
    const int n = read_slabs(b, s);
    const float back = b->back_y * b->turned;
    // Behind his arm his body goes on, in its shade.
    for (int i = 0; i + 2 < n; i++) {
        for (int j = i + 2; j < n && j < i + 5; j++) {
            if (!s[i].of_body || !s[j].of_body || s[i].near != s[j].near) continue;
            const Slab hidden = {s[j].near, s[j].far, s[i].row1, s[j].row0, 1, 0};
            side_draw(b, &hidden, 0, back, 0, back, side_color(b, END_TONE));
            break;
        }
    }
    Slab body = {b->corner, b->corner + b->side * b->deep, 0, 0, 1, 0};        // what his leg hangs from
    int in_leg = 0;
    float up = 0;
    for (int i = 0; i < n; i++) {
        if (s[i].of_body) {
            side_of_body(b, s, n, i);
            body = s[i];
        } else {
            // Of a hole of one cell over his bent foot only a speck would be left.
            const Slab* next = i + 1 < n ? &s[i + 1] : 0;
            if (!in_leg && s[i].row1 - s[i].row0 == 1 && next && !next->of_body && abs(next->near - body.near) < abs(s[i].near - body.near)) s[i].near = next->near;
            up = side_of_leg(b, &s[i], &body, next, in_leg, up);
        }
        in_leg = !s[i].of_body;
    }
}
// The end of a piece of his front, where he shows it: of an arm, a leg, or of
// his head where it is higher.
static void end_of(const Body* b, int i, const Cells* here) {
    const Run* r = &CLAWD_RUNS[i];
    const int right = b->limb_x >= 0, at = right ? to_of(b, r) : from_of(b, r);
    if (fabsf(b->limb_x) <= .7f || has(here->all, right ? at : at - 1)) return;
    const int deep = !r->color && width_of(r) >= 8 && b->side == (right ? 1 : -1);
    const float x = b->left + at * b->q, y = b->top + r->row * b->q, dx = deep ? b->back_x : b->limb_x, dy = deep ? b->back_y : b->limb_y;
    shape_flank(x, y, y + b->q, x + dx, y - dy, y + b->q - dy, lit(b, color_of(r), deep ? 1 - (1 - SIDE_TONE) * b->turned : END_TONE, 0), SHAPE_FILL);
}
// The top of cells from to to: as deep as he is, or as a limb.
static void top_of(const Body* b, const Cells* here, int from, int to, int color) {
    const float y = b->top + here->row * b->q, x0 = b->left + from * b->q, x1 = b->left + to * b->q;
    const uint64_t side = here->all & ~here->front;
    int end = b->side < 0 ? from : to - 1, wide = 0;           // where this piece of him ends on his side, and how wide that is there
    if (!color) while (has(here->own, end + b->side) && b->side) end += b->side;
    if (b->side) while (has(side, end + b->side * (wide + 1))) wide++;
    const int narrow = to - from < 3;
    if (narrow && wide && !color && end >= from && end < to) {  // it would be a bright line: it goes with his side, as deep as that is
        const float k = fminf(wide / (float)b->deep, 1), dx = b->back_x * k;
        const float dx0 = has(here->own, from - 1) ? 0 : dx, dx1 = has(here->own, to) ? 0 : dx;       // up to the leg that stands on it
        shape_trapezoid(y - b->back_y * k - 1, x0 + dx0 - 1, x1 + dx1 + 1, y + 1, x0 - 1, x1 + 1, lit(b, 0, 1 - (1 - SIDE_TONE) * b->turned, 0), SHAPE_FILL);
        return;
    }
    const int limb = narrow && !wide;                          // a foot, or an ear
    const float dx = limb ? b->limb_x : b->back_x, dy = limb ? b->limb_y : b->back_y;
    shape_trapezoid(y - dy, x0 + dx, x1 + dx, y, x0, x1, lit(b, color, TOP_TONE, TOP_MORE), SHAPE_FILL);
}
// Every stretch of cells with a bit in open.
static void tops_of(const Body* b, const Cells* here, uint64_t open, int color) {
    for (int from = 0, to; open >> from; from = to) {
        while (!has(open, from)) from++;
        for (to = from; has(open, to); to++) {}
        top_of(b, here, from, to, color);
    }
}
// His side goes up as it goes back, and a foot he has in front of it stands where it stands: his leg goes on down to it.
static void down_to_foot(const Body* b, int row, uint64_t under) {
    for (int from = 0, to; under >> from; from = to) {
        while (!has(under, from)) from++;
        for (to = from; has(under, to); to++) {}
        const float y = b->top + row * b->q;
        shape_rect(b->left + from * b->q, y - b->back_y * b->turned - 1, b->left + to * b->q, y + 1, side_color(b, SIDE_TONE));
    }
}
static void tops_and_ends(const Body* b) {
    Cells above = {-1, 0, 0, 0, 0};
    for (int i = b->run0; i < b->run1; i = above.end) {
        const Cells here = cells_of(b, i);
        const uint64_t open = above.row == here.row - 1 ? ~above.front : ~0ull;        // his arm has a top where it comes out of his side
        for (; i < here.end; i++) {
            if (part_of(b, i) == SIDE) continue;
            const Run* r = &CLAWD_RUNS[i];
            end_of(b, i, &here);
            if (color_of(r)) tops_of(b, &here, (((1ull << width_of(r)) - 1) << from_of(b, r)) & open, r->color);
        }
        uint64_t wide = here.own;          // eight and more in one piece: that is no foot
        for (int k = 1; k < 8; k++) wide &= wide >> 1;
        const uint64_t foot = wide || above.row != here.row - 1 ? 0 : here.own & above.all & ~above.front;
        if (foot) down_to_foot(b, here.row, foot);
        tops_of(b, &here, here.own & open & ~foot, 0);         // from piece to piece
        above = here;
    }
}
// The largest piece of his front, or nearly, without a hole: under his widest row for as long
// as he stays about as wide.
void body_hides(Body* b) {
    float best = 0;
    int from = 0, to = 55, first = 0, last = -1;
    for (int i = 0; i < 4; i++) b->hides[i] = 0;
    if (b->solid < 1) return;
    for (int i = b->run0, end; i < b->run1; i = end) {
        int x0 = 99, x1 = 0, wide0 = 0, wide1 = 0;
        for (end = i; end < b->run1 && CLAWD_RUNS[end].row == CLAWD_RUNS[i].row; end++) {      // the widest without a gap
            const Run* r = &CLAWD_RUNS[end];
            if (part_of(b, end) == SIDE) { x1 = 99; continue; }        // that is not where the drawing has it
            if (x1 != r->from) x0 = r->from;
            x1 = r->to;
            if (x1 - x0 > wide1 - wide0) wide0 = x0, wide1 = x1;
        }
        const int row = CLAWD_RUNS[i].row, a = from > wide0 ? from : wide0, z = to < wide1 ? to : wide1;
        if (row != last + 1 || (z - a) * (row + 1 - first) < best) {
            if ((wide1 - wide0) < 12 || best > 12 * 8) { if (best > 12 * 8) break; first = row + 1; from = 0; to = 55; best = 0; last = row; continue; }
            first = row;
            from = wide0;
            to = wide1;
        } else from = a, to = z;
        last = row;
        best = (to - from) * (row + 1 - first);
        b->hides[0] = b->left + (b->mirrored ? 55 - to : from) * b->q + 1;
        b->hides[1] = b->top + first * b->q + 1;
        b->hides[2] = b->left + (b->mirrored ? 55 - from : to) * b->q - 1;
        b->hides[3] = b->top + (row + 1) * b->q - 1;
    }
}
void body_shadow_behind(const Body* b) {
    if (!b->shade) return;             // under all of him, not only under his front
    const float up = fmaxf(b->back_y, b->q * .9f) + b->q * .25f, aside = b->back_x * .3f;
    shape_trapezoid(b->ground - up, b->shadow_from + fminf(aside, 0), b->shadow_to + fmaxf(aside, 0), b->ground, b->shadow_from, b->shadow_to, b->shade, SHAPE_SHADE);
}
void body_draw(const Body* b, int number) {
    if (b->side) sides(b);
    if (b->solid > 0) tops_and_ends(b);
    shape_special(SHAPE_CLAWD, (int)clampf(b->top - 1, glass.top, glass.bottom), (int)clampf(b->top + 38 * b->q + 1, glass.top, glass.bottom), number);
}
void body_shadow_before(const Body* b) {
    if (b->shade) shape_trapezoid(b->ground, b->shadow_from, b->shadow_to, b->ground + b->q * .8f, b->shadow_from, b->shadow_to, b->shade, SHAPE_SHADE);
}

// ---- His front, straight from the drawing

static inline void fill_between(uint16_t* line, int from, int to, int left, int right, uint16_t c) {
    if (from < left) from = left;
    if (to > right) to = right;
    fill_pixels(line + from, to - from, c);
}
// One row of the drawing. A pixel that two cells share gets some of both.
static void drawing_row(const Body* b, uint16_t* line, int left, int right, int row) {
    int lo = b->run0, hi = b->run1;
    while (lo < hi) {
        const int middle = (lo + hi) / 2;
        if (CLAWD_RUNS[middle].row < row) lo = middle + 1; else hi = middle;
    }
    int end = lo;
    while (end < b->run1 && CLAWD_RUNS[end].row == row) end++;
    const float q = b->q;
    int before = -1;                   // where the last piece ended
    uint16_t c_before = 0;
    for (int n = end - lo, k = 0; k < n; k++) {
        const int i = b->mirrored ? end - 1 - k : lo + k, part = part_of(b, i);
        if (part == SIDE) continue;
        const Run* r = &CLAWD_RUNS[i];
        const int from = from_of(b, r), to = to_of(b, r);
        const uint16_t c = part == UNDER ? b->under : b->front[r->color];
        float x0 = b->left + from * q, x1 = b->left + to * q;
        if (b->sharp) {
            x0 = floor_int(x0 + .5f);
            x1 = floor_int(x1 + .5f);
        }
        const int last = floor_int(x1), last_share = (int)((x1 - last) * 32);
        int first = floor_int(x0);
        const int first_share = 32 - (int)((x0 - first) * 32);
        if (first_share < 32) {
            if (first >= left && first < right) line[first] = mix565(before == from ? c_before : line[first], c, first_share);
            first++;
        }
        fill_between(line, first, last, left, right, c);
        if (!b->side && !r->color && b->trunk_to && row <= b->belly) {            // facing us his arms come out of his sides, and there it is darker. As he turns that goes
            const uint16_t crease = mix565(c, b->under, (int)(32 * (1 - fminf(fabsf(b->turn), 1))));
            const int l = b->trunk_from, z = b->trunk_to;
            if (from <= l - MIN_ARM && to > l) fill_between(line, floor_int(b->left + (l - 1) * q + .5f), floor_int(b->left + l * q + .5f), left, right, crease);
            if (from < z && to >= z + MIN_ARM) fill_between(line, floor_int(b->left + z * q + .5f), floor_int(b->left + (z + 1) * q + .5f), left, right, crease);
        }
        if (b->rim && r->color != 1 && (k == n - 1 || from_of(b, &CLAWD_RUNS[b->mirrored ? i - 1 : i + 1]) > to))      // his edge towards the moon, but not of an eye
            fill_between(line, last - b->rim > first ? last - b->rim : first, last, left, right, mix565(b->front[r->color], rgb565(236, 196, 190), (int)(13 * b->moon + .5f)));
        if (last_share > 0 && last >= left && last < right) line[last] = mix565(line[last], c, last_share);
        before = to;
        c_before = c;
    }
}
void body_row(const Body* b, int y, uint16_t* line, int left, int right) {
    const float v = (y - b->top) / b->q, w = (y + 1 - b->top) / b->q;
    if (w <= 0 || v >= 38) return;
    if (b->sharp) {
        drawing_row(b, line, left, right, floor_int((v + w) * .5f));
        return;
    }
    const int upper = floor_int(v), lower = floor_int(w - 1e-4f);
    const int share = upper == lower ? 32 : (int)((lower - v) / (w - v) * 32 + .5f);           // of the upper one, when two rows of the drawing are on this one
    if (share >= 32 || share <= 0) {
        drawing_row(b, line, left, right, share > 0 ? upper : lower);
        return;
    }
    int x0 = (int)b->left - 6, x1 = (int)(b->left + 56 * b->q) + 6;
    if (x0 < left) x0 = left;
    if (x1 > right) x1 = right;
    if (x1 <= x0) return;
    uint16_t room[VG_MAX_W + 16], *other = room + 8;
    memcpy(other + x0, line + x0, (x1 - x0) * 2);
    drawing_row(b, other, left, right, upper);
    drawing_row(b, line, left, right, lower);
    for (int x = x0; x < x1; x++) if (other[x] != line[x]) line[x] = mix565(line[x], other[x], share);
}
