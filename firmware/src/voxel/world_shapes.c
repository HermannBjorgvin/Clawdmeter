// The lists of flat shapes the picture is made of.
#include "world_shapes.h"

Shape* shapes;
uint16_t* shape_numbers;
ShapeList (*strip_shapes)[MAX_STRIPS];
uint8_t* strip_of_row;
int strip_lines;
int shape_count[2], bundle_count[2];
int vg_prims;
#ifndef ESP_PLATFORM
_Thread_local int this_core;
#endif

void vg_strips(int top, int lines) {
    strip_lines = lines;
    for (int row = 0, strip = 0, left = top + lines; row <= VG_MAX_H; row++, left--) {
        if (!left) {
            left = lines;
            if (strip < MAX_STRIPS - 1) strip++;
        }
        strip_of_row[row] = strip;
    }
}
void shapes_reset(void) {
    shape_count[0] = shape_count[1] = bundle_count[0] = bundle_count[1] = 0;
    for (int near = 0; near < 2; near++) for (int i = 0; i < MAX_STRIPS; i++) strip_shapes[near][i] = (ShapeList){BUNDLE - 1, BUNDLE - 1};     // as if its last bundle were full
}
static struct { int on, left, top, right, foot; } within[2];     // of each core
void shapes_within(float left, float top, float right, float foot) {
    const int core = THIS_CORE;
    within[core].left = (int)floorf(clampf(left, glass.left, glass.right) + .5f);         // on most glasses the picture begins left of 0
    within[core].right = (int)floorf(clampf(right, glass.left, glass.right) + .5f);
    within[core].top = (int)floorf(clampf(top, glass.top, glass.bottom) + .5f);
    within[core].foot = (int)floorf(clampf(foot, glass.top, glass.bottom) + .5f);
    within[core].on = 1;
}
void shapes_anywhere(void) { within[THIS_CORE].on = 0; }
static void put_within(int core, Shape s);
static void IRAM_ATTR store(int core, const Shape* s);
void IRAM_ATTR shape_put(const Shape* s) {
    const int core = THIS_CORE;
    if (within[core].on) put_within(core, *s);
    else store(core, s);
}
// Where a slanting edge crosses the limit it is two shapes, or three.
static void put_within(int core, Shape s) {
    const int left = within[core].left, right = within[core].right;
    const int skipped = s.y0 < within[core].top ? within[core].top - s.y0 : 0, end = s.y1 < within[core].foot ? s.y1 : within[core].foot;
    s.y0 += skipped;
    s.y1 = end;
    if (s.y0 >= end || left >= right) return;
    if (s.kind == SHAPE_CLAWD) {       // his front is no shape with edges: body_row is told
        s.xl = left;
        s.xr = right;
        store(core, &s);
        return;
    }
    const int32_t from = left * 128, to = right * 128;       // as shapes_paint has them
    int32_t l = s.xl * 4 + s.dl * skipped, r = s.xr * 4 + s.dr * skipped;
    const int32_t l1 = l + s.dl * (end - 1 - s.y0), r1 = r + s.dr * (end - 1 - s.y0);
    Shape part = s;
    if ((r <= from && r1 <= from) || (l >= to && l1 >= to)) return;
    if ((s.dl == 0 || (l >= from && l1 >= from)) && (s.dr == 0 || (r <= to && r1 <= to))) {        // nearly all are upright, or inside
        part.xl = (int16_t)((l < from ? from : l) >> 2);
        part.xr = (int16_t)((r > to ? to : r) >> 2);
        store(core, &part);
        return;
    }
    for (int y = s.y0, was = -1; y <= end; y++, l += s.dl, r += s.dr) {
        const int is = y == end ? -1 : (l < to && r > from) | (l < from) << 1 | (r > to) << 2;
        if (is == was) continue;
        part.y1 = y;
        if (was > 0 && was & 1) store(core, &part);
        part.y0 = y;
        part.xl = (int16_t)((is & 2 ? from : l) >> 2);
        part.xr = (int16_t)((is & 4 ? to : r) >> 2);
        part.dl = is & 2 ? 0 : s.dl;
        part.dr = is & 4 ? 0 : s.dr;
        was = is;
    }
}
static void IRAM_ATTR store(int core, const Shape* s) {
    const int row0 = s->y0 + glass.dy, row1 = s->y1 - 1 + glass.dy;
    if (row1 < row0 || shape_count[0] + shape_count[1] >= MAX_SHAPES - 4) return;      // the other core may be adding one too
    const int number = core ? MAX_SHAPES - 1 - shape_count[1]++ : shape_count[0]++;
    shapes[number] = *s;
    ShapeList* list = &strip_shapes[core][strip_of_row[row0 > 0 ? row0 : 0]];
    ShapeList* const last = &strip_shapes[core][strip_of_row[row1 < VG_MAX_H ? row1 : VG_MAX_H]];
    for (; list <= last; list++) {
        int k = list->next;
        if (k % BUNDLE == BUNDLE - 1) {
            if (bundle_count[0] + bundle_count[1] >= MAX_BUNDLES - 4) return;
            const int fresh = BUNDLE * (core ? MAX_BUNDLES - 1 - bundle_count[1]++ : bundle_count[0]++);
            if (list->first == k) list->first = fresh;
            else shape_numbers[k] = fresh;
            k = fresh;
        }
        shape_numbers[k] = number;
        list->next = k + 1;
    }
}

void shape_flank(float xa, float ya0, float ya1, float xb, float yb0, float yb1, uint16_t c, int kind) {
    float y[4] = {ya0, ya1, yb0, yb1};
    for (int i = 1; i < 4; i++) {
        for (int j = i; j > 0 && y[j] < y[j - 1]; j--) {
            const float t = y[j];
            y[j] = y[j - 1];
            y[j - 1] = t;
        }
    }
    const float top_slope = yb0 != ya0 ? (xb - xa) / (yb0 - ya0) : 0, bottom_slope = yb1 != ya1 ? (xb - xa) / (yb1 - ya1) : 0;
    for (int i = 0; i < 3; i++) {              // between two corners it is a trapezoid
        const float y0 = y[i], y1 = y[i + 1];
        if (y1 - y0 < .05f) continue;
        const float middle = (y0 + y1) / 2;
        float left[2], right[2];
        for (int e = 0; e < 2; e++) {
            const float at = e ? y1 : y0;
            float lo = 1e9f, hi = -1e9f;
            if (middle >= ya0 && middle <= ya1) { lo = fminf(lo, xa); hi = fmaxf(hi, xa); }
            if (middle >= yb0 && middle <= yb1) { lo = fminf(lo, xb); hi = fmaxf(hi, xb); }
            if (yb0 != ya0 && (middle - ya0) * (middle - yb0) < 0) {
                const float x = xa + (at - ya0) * top_slope;
                lo = fminf(lo, x);
                hi = fmaxf(hi, x);
            }
            if (yb1 != ya1 && (middle - ya1) * (middle - yb1) < 0) {
                const float x = xa + (at - ya1) * bottom_slope;
                lo = fminf(lo, x);
                hi = fmaxf(hi, x);
            }
            left[e] = lo;
            right[e] = hi;
        }
        shape_trapezoid(y0, left[0], right[0], y1, left[1], right[1], c, kind);
    }
}
void shape_special(int kind, int y0, int y1, int c) {
    const Shape s = {.y0 = y0, .y1 = y1, .c = c, .kind = kind};
    shape_put(&s);
}
