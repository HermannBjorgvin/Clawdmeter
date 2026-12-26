#include "display_geometry.h"
#include "orientation.h"
#include "hal/board_caps.h"
#include <Arduino.h>
#include "hal/console.h"

static DisplayGeometry geo = { 0, 0 };
static lv_display_t* lv_disp = nullptr;
static void (*relayout_hook)(void) = nullptr;
static uint32_t relayouts = 0;

void display_geometry_init(void) {
    const BoardCaps& c = board_caps();
    geo = { c.width, c.height };
}

DisplayGeometry display_geometry(void) {
    if (geo.width == 0) display_geometry_init();
    return geo;
}

int16_t display_geometry_max_width(void) {
    const BoardCaps& c = board_caps();
    // An odd turn the board can show makes the upright height a row width.
    const bool odd = c.orient_turns & (ORIENT_TURN_BIT(1) | ORIENT_TURN_BIT(3));
    return odd && c.height > c.width ? c.height : c.width;
}

void display_geometry_attach(lv_display_t* disp, void (*relayout)(void)) {
    lv_disp = disp;
    relayout_hook = relayout;
}

void display_geometry_apply_turn(uint8_t turn) {
    const BoardCaps& c = board_caps();
    int w, h;
    orient_size(turn, c.width, c.height, &w, &h);
    const bool resized = w != geo.width || h != geo.height;
    geo = { (int16_t)w, (int16_t)h };
    if (!lv_disp) return;   // before LVGL: setup() builds at this size
    if (resized) {
        const uint32_t t0 = millis();
        // LVGL's own resize: screens and layers take the new size; the strip
        // buffers (sized for display_geometry_max_width) are reshaped per
        // area by the renderer.
        lv_display_set_resolution(lv_disp, w, h);
        if (relayout_hook) relayout_hook();
        relayouts++;
        device_console().printf("Display: %dx%d (turn %u), relayout %lu ms\n", w, h, (unsigned)turn,
                      (unsigned long)(millis() - t0));
    }
    lv_obj_invalidate(lv_screen_active());
    lv_obj_invalidate(lv_layer_top());
    // Draw the whole new frame now, while the panel is still blanked, so the
    // brightness ramp never shows a half-drawn or old-orientation frame.
    lv_refr_now(lv_disp);
}

uint32_t display_geometry_relayouts(void) { return relayouts; }
