#pragma once
// Display orientation rules, pure (no Arduino, no LVGL) so test_orientation
// runs them on the host.
//
// Terms (kept apart on purpose):
//   turn       0..3, the picture n clockwise quarter turns from the board's
//              documented upright. The `ro` key's fixed values, the same on
//              every board.
//   supported  BoardCaps::orient_turns (a bit per turn) and orient_auto (what
//              drives `ro` -1). A board advertises only what its driver does
//              natively.
//   preference the user's `ro`, kept in NVS (clawd_prefs.cpp).
//   geometry   the size LVGL draws at: the upright size, swapped on an odd
//              turn (display_geometry.h).
#include <stdint.h>

#define ORIENT_AUTO_CODE (-1)   // `ro` -1: the board's own sensor or button

// Can this board take `ro`? -1 needs an Auto source; 0..3 needs that turn's
// bit. Anything else never is.
static inline bool orient_supported(uint8_t turns, uint8_t auto_src, int ro) {
    if (ro == ORIENT_AUTO_CODE) return auto_src != 0;
    if (ro < 0 || ro > 3) return false;
    return (turns >> ro) & 1u;
}

// What a board shows with no saved preference: Auto where it has a source,
// else upright, else its first supported turn. -2 = it never turns.
static inline int orient_default(uint8_t turns, uint8_t auto_src) {
    if (auto_src != 0) return ORIENT_AUTO_CODE;
    for (int t = 0; t < 4; t++)
        if ((turns >> t) & 1u) return t;
    return -2;
}

// The saved value if this board can show it, else its default: a stale
// value from other firmware or another board is never applied.
static inline int orient_resolve(uint8_t turns, uint8_t auto_src, int stored) {
    return orient_supported(turns, auto_src, stored) ? stored : orient_default(turns, auto_src);
}

// The size the picture has at `turn`: an odd turn swaps width and height.
static inline void orient_size(uint8_t turn, int nw, int nh, int* w, int* h) {
    const bool swap = turn & 1u;
    *w = swap ? nh : nw;
    *h = swap ? nw : nh;
}

// A touch point in the panel's native (turn 0) frame, already calibrated and
// clamped to nw x nh, mapped into the frame the panel shows at `turn`, for a
// controller rotated by Arduino_GFX / Adafruit_GFX setRotation(turn): the
// row/column exchange of MADCTL. Turn 1 is nh wide and nw tall.
static inline void orient_map_touch(uint8_t turn, int nw, int nh, int px, int py, int* x, int* y) {
    if (px < 0) px = 0;
    if (py < 0) py = 0;
    if (px > nw - 1) px = nw - 1;
    if (py > nh - 1) py = nh - 1;
    switch (turn & 3u) {
    case 1:  *x = py;          *y = nw - 1 - px; break;
    case 2:  *x = nw - 1 - px; *y = nh - 1 - py; break;
    case 3:  *x = nh - 1 - py; *y = px;          break;
    default: *x = px;          *y = py;          break;
    }
}
