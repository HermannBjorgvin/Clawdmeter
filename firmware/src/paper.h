#pragma once
#include <lvgl.h>

// Painting straight into what LVGL is drawing, for things it has no call for:
// the rings and the lettering of Voxel World (voxel/world_dial.h), and Clawd cell
// by cell without a picture of him in memory. From an LV_EVENT_DRAW_MAIN.
struct Paper {
    uint16_t* px;                      // pixel 0, 0 of the panel; only what is inside the box below is there
    int stride;                        // pixels from one row to the next
    int x0, y0, x1, y1;                // to be painted now: columns x0 to x1 - 1, rows y0 to y1 - 1
    uint16_t* row(int y) const { return px + (intptr_t)y * stride; }
};
// False: nothing to paint.
bool paper_open(lv_event_t* e, Paper* p);
