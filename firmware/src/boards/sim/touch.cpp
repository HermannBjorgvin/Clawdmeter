#include "board.h"
#include "../../hal/touch_hal.h"
#include <SDL.h>
#include "sim_platform.h"
#include "../../display_geometry.h"

void touch_hal_init(void) {}

// Mouse position + left button = one finger. Events are pumped every loop
// by sim_main.cpp, so SDL_GetMouseState is always fresh here.
void touch_hal_read(uint16_t* x, uint16_t* y, bool* pressed) {
    if (sim_ctrl_active()) { *pressed = sim_ctrl_touch(x, y); return; }
    if (sim_scripted_touch(x, y)) { *pressed = true; return; }
    int mx, my;
    uint32_t b = SDL_GetMouseState(&mx, &my);
    if (mx < 0) mx = 0;
    const DisplayGeometry g = display_geometry();   // the window is the turned frame
    if (mx >= g.width) mx = g.width - 1;
    if (my < 0) my = 0;
    if (my >= g.height) my = g.height - 1;
    *x = (uint16_t)mx;
    *y = (uint16_t)my;
    *pressed = (b & SDL_BUTTON(SDL_BUTTON_LEFT)) != 0;
}
