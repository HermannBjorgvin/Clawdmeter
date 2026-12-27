#pragma once
#include "world_internal.h"

// Adding to the lists of flat shapes (Shape). Inline, because a picture has
// thousands of them. Coordinates are pixels, colours RGB565 (rgb565()).

// Into the list of every strip it is in.
void shape_put(const Shape* s);
static inline void shape_add(int y0, int y1, float xl, float xr, float dl, float dr, uint16_t c, int kind) {
    if (y0 < glass.top) {
        xl += dl * (glass.top - y0);
        xr += dr * (glass.top - y0);
        y0 = glass.top;
    }
    if (y1 > pic.bottom) y1 = pic.bottom;
    if (y1 <= y0) return;
    xl = clampf(xl, -1000, 1000);
    xr = clampf(xr, -1000, 1000);
    Shape s;
    s.y0 = y0;
    s.y1 = y1;
    s.xl = (int16_t)(xl * 32);
    s.xr = (int16_t)(xr * 32);
    s.dl = (int16_t)clampf(dl * 128, -32000, 32000);
    s.dr = (int16_t)clampf(dr * 128, -32000, 32000);
    s.c = c;
    s.kind = kind;
    shape_put(&s);
}

static inline void shape_rect(float x0, float y0, float x1, float y1, uint16_t c) { shape_add((int)(y0 + .5f), (int)(y1 + .5f), x0, x1, 0, 0, c, SHAPE_FILL); }
// Level top and bottom edges.
static inline void shape_trapezoid(float top, float top_left, float top_right, float bottom, float bottom_left, float bottom_right, uint16_t c, int kind) {
    const int y0 = (int)(top + .5f), y1 = (int)(bottom + .5f);
    if (y1 <= y0) return;
    const float k = 1 / (bottom - top), dl = (bottom_left - top_left) * k, dr = (bottom_right - top_right) * k;
    const float first = y0 + .5f - top;        // the middle of the first row
    shape_add(y0, y1, top_left + dl * first, top_right + dr * first, dl, dr, c, kind);
}
// Two upright edges: at xa from ya0 down to ya1, at xb from yb0 to yb1.
void shape_flank(float xa, float ya0, float ya1, float xb, float yb0, float yb1, uint16_t c, int kind);
// The kinds that are more than one colour.
void shape_special(int kind, int y0, int y1, int c);
// From here on nothing this core adds is beyond these edges, however it is drawn: until shapes_anywhere().
void shapes_within(float left, float top, float right, float foot);
void shapes_anywhere(void);
