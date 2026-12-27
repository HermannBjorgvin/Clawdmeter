#include "screenshot.h"

#include <lvgl.h>
#include <esp_heap_caps.h>

#include "display_geometry.h"
#include "hal/board_caps.h"
#include "ota_ui.h"
#include "voxel/voxel.h"

bool screenshot_supported(void) {
#if !LV_USE_SNAPSHOT
    return false;
#elif defined(ARDUINO)
    // One image serves a whole chip family, so only the running board knows.
    return heap_caps_get_total_size(MALLOC_CAP_SPIRAM) != 0;
#else
    return true;   // simulator
#endif
}

Screenshot screenshot_take(void) {
    Screenshot s = { nullptr, 0, 0, false };
#if LV_USE_SNAPSHOT
    const DisplayGeometry g = display_geometry();
    const uint32_t row_bytes = (uint32_t)g.width * 2;
    const uint32_t size = row_bytes * g.height;
    uint8_t* buf = (uint8_t*)heap_caps_malloc(size, MALLOC_CAP_SPIRAM);
    if (!buf) {
        s.no_memory = true;
        return s;
    }
    lv_draw_buf_t draw_buf;
    lv_draw_buf_init(&draw_buf, g.width, g.height, LV_COLOR_FORMAT_RGB565, row_bytes, buf, size);
    // LVGL doesn't know what the voxel world drew.
    bool drawn = voxel_shown() && (uint32_t)g.width * g.height == (uint32_t)board_caps().width * board_caps().height &&
                 voxel_screenshot((uint16_t*)buf);
    lv_obj_t* shown = ota_ui_visible() ? lv_layer_top() : lv_screen_active();
    if (!drawn) drawn = lv_snapshot_take_to_draw_buf(shown, LV_COLOR_FORMAT_RGB565, &draw_buf) == LV_RESULT_OK;
    if (!drawn) {
        heap_caps_free(buf);
        return s;
    }
    s.pixels = buf;
    s.w = (uint16_t)g.width;
    s.h = (uint16_t)g.height;
#endif
    return s;
}

void screenshot_free(Screenshot& s) {
    if (s.pixels) heap_caps_free(s.pixels);
    s.pixels = nullptr;
}
