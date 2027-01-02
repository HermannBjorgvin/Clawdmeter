#include "../../hal/display_hal.h"
#include "board.h"
#include "i2c_regs.h"
#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include "../common/ili9342_m5.inc"

namespace CLAWD_BOARD {

// ILI9342C or, on later units, ILI9342E (probed at boot) with M5GFX's init
// lists (ili9342_m5.inc). board_init() released the reset line, so the driver
// gets no RST pin.

static Arduino_DataBus* bus = nullptr;
static M5_ILI9342* gfx = nullptr;
static Ili9342Variant panel_variant = ILI9342_VARIANT_UNKNOWN;

const char* cores3_panel_name(void) { return ili9342_variant_name(panel_variant); }

void display_hal_init(void) {
    panel_variant = ili9342_probe(150);
    bus = new Arduino_ESP32SPI(LCD_DC, LCD_CS, LCD_SCLK, LCD_MOSI, GFX_NOT_DEFINED /* MISO */);
    gfx = new M5_ILI9342(bus, GFX_NOT_DEFINED, 2 /* rotation */, true /* ips */, panel_variant);
}

void display_hal_begin(void) {
    gfx->begin(40000000);
    gfx->fillScreen(0x0000);
    display_hal_set_brightness(200);
}

// The backlight is the AXP2101's DLDO1: 2.5..3.3 V (register steps 20..28);
// the LED is dark below that.
void display_hal_set_brightness(uint8_t level) {
    if (level) reg_write(AXP2101_ADDR, 0x99, (uint8_t)((level + 641) >> 5));
    reg_bits(AXP2101_ADDR, 0x90, level ? 0x80 : 0, level ? 0 : 0x80);
}

void display_hal_draw_bitmap(int32_t x, int32_t y, int32_t w, int32_t h,
                             const uint16_t* pixels) {
    if (gfx) gfx->draw16bitRGBBitmap(x, y, (uint16_t*)pixels, w, h);
}

void display_hal_tick(void) {}

void display_hal_round_area(int32_t* x1, int32_t* y1, int32_t* x2, int32_t* y2) {
    (void)x1; (void)y1; (void)x2; (void)y2;
}

}  // namespace CLAWD_BOARD
