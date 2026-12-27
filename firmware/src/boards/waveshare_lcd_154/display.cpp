#include "../../hal/display_hal.h"
#include "../../hal/panel_stream.h"
#include "../../brightness.h"
#include "../common/lent_bus.h"
#include "board.h"
#include "rotation.h"
#include "../../rotation_transition.h"
#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <lvgl.h>

namespace CLAWD_BOARD {

// ST7789 over plain 4-wire SPI — the first non-QSPI panel in the tree, but
// Arduino_GFX abstracts the bus so the HAL surface is identical. The ST7789
// has no in-panel brightness command; brightness is a LEDC PWM duty on the
// backlight GPIO instead, which keeps the idle fade working unchanged.

static LentSpi*        bus = nullptr;
static Arduino_ST7789*  gfx = nullptr;

uint8_t lcd_applied_rotation(void) { return rotation_transition_shown(); }

void display_hal_init(void) {
    bus = new LentSpi(LCD_DC, LCD_CS, LCD_SCLK, LCD_MOSI);
    // 240x240 window of the 240x320 GRAM: rows 0-239 at rotation 0, so
    // offsets are 0,0 (the 80-row offset only matters for rotations 2/3;
    // Arduino_TFT::setRotation picks the right offset pair per rotation).
    // ips=true — this module needs color inversion (matches the
    // hardware-tested BambuHelper config's USE_ST7789_INVERT).
    gfx = new Arduino_ST7789(bus, LCD_RST, LCD_ROTATION, true /* ips */,
                             LCD_WIDTH, LCD_HEIGHT, 0, 0, 0, 80);
    // Touch maps through the shown rotation, also with LCD_AUTO_ROTATE=0.
    rotation_transition_begin(LCD_ROTATION & 3);
}

// The 80 rows its glass doesn't show lie elsewhere for each rotation, as Arduino_TFT::setRotation has them.
const PanelStream* display_hal_stream(void) {
    static const PanelStream panel = {.wire = PanelStream::SPI, .carries_on = false, .turns = true, .at = {{0, 0}, {0, 0}, {0, 80}, {80, 0}},
                                      .lend = [](void (*finish)(void)) { lend_bus(bus, gfx, finish); },
                                      .cs = LCD_CS, .dc = LCD_DC, .mode = SPI_MODE3, .hz = 80000000};
    return &panel;
}

void display_hal_begin(void) {
    gfx->begin(80000000);   // 80 MHz write clock, hardware-tested on this panel
    gfx->fillScreen(0x0000);
    ledcAttach(LCD_BL, 5000 /* Hz */, 8 /* bits */);
    ledcWrite(LCD_BL, 200);
}

void display_hal_set_brightness(uint8_t level) {
    ledcWrite(LCD_BL, level);
}

void display_hal_draw_bitmap(int32_t x, int32_t y, int32_t w, int32_t h,
                             const uint16_t* pixels) {
    if (gfx) gfx->draw16bitRGBBitmap(x, y, (uint16_t*)pixels, w, h);
}

// Auto-rotation: the ST7789 rotates in hardware (MADCTL row/column exchange),
// so unlike the CO5300 boards there is no CPU pixel remap. On an orientation
// change: blank the backlight, switch MADCTL, force a full LVGL redraw at the
// new orientation, then ramp back to the user's brightness over ~100 ms.
// Called from loop() between lv_timer_handler() runs, so no flush is in
// flight while MADCTL changes.
void display_hal_tick(void) {
#if LCD_AUTO_ROTATE
    if (!gfx) return;
    rotation_transition_tick(lcd_effective_rotation(), [](uint8_t r) { gfx->setRotation(r); });
#endif
}

// ST7789 over SPI has no flush-region alignment requirement.
void display_hal_round_area(int32_t* x1, int32_t* y1, int32_t* x2, int32_t* y2) {
    (void)x1; (void)y1; (void)x2; (void)y2;
}

}  // namespace CLAWD_BOARD
