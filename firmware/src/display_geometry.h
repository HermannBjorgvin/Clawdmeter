#pragma once
// The size LVGL draws at right now, and the live switch between portrait and
// landscape. BoardCaps::width/height are the upright (turn 0) size; an odd
// turn on a non-square panel swaps them here, at runtime, with no restart:
//
//   1. the board switches its panel with its driver's own rotation call
//      (rotation_transition.h, from display_hal_tick, between frames);
//   2. display_geometry_apply_turn() resizes the LVGL display
//      (lv_display_set_resolution) and, when the size changed, runs the
//      relayout hook main.cpp registered: the meters, the corner mascot,
//      the performer and the face are torn down and built again for the
//      new size, and the last state is replayed onto them;
//   3. the screen is redrawn at once (lv_refr_now), still blanked, so the
//      backlight ramps up on a finished frame.
//
// Turns that keep the size (180°, or any turn on a square panel) only redraw.
#include <stdint.h>
#include <lvgl.h>

struct DisplayGeometry {
    int16_t width;
    int16_t height;
};

// Before LVGL: the upright size from BoardCaps.
void display_geometry_init(void);
DisplayGeometry display_geometry(void);
// The widest row any turn this board supports needs: what the LVGL strip
// buffers are sized for, so a turn never reallocates them.
int16_t display_geometry_max_width(void);

// main.cpp, once the LVGL display exists. `relayout` rebuilds every widget
// laid out from the size (called only when the size really changes).
void display_geometry_attach(lv_display_t* disp, void (*relayout)(void));

// The panel now shows `turn` (0..3 clockwise quarter turns from upright).
// Called from rotation_transition_tick(), outside lv_timer_handler(), so no
// flush is in flight. Before display_geometry_attach() it only records the
// size, so a saved landscape orientation is built at the right size from the
// first frame.
void display_geometry_apply_turn(uint8_t turn);

// How many relayouts have run since boot (the `rotation` serial command
// reports it; QA checks repeated turns don't leak).
uint32_t display_geometry_relayouts(void);
