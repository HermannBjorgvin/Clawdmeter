#include "../../hal/display_hal.h"
#include "board.h"
#include <Arduino.h>
#include "../common/jd9853.h"

namespace CLAWD_BOARD {

// JD9853 172x320 IPS over plain 4-wire SPI, run rotated to a 320x172
// landscape canvas. Same panel and init sequence as waveshare_lcd_147 (the
// JD9853's vendor init is a panel property, not an SoC one); only the pins
// differ (board.h).
//
// The JD9853 speaks the ST7789's command set for everything the framebuffer
// path touches (CASET/RASET/RAMWR/MADCTL/INVON), so Arduino_GFX's ST7789
// driver drives it directly — but only after the vendor power/gamma init
// sequence in jd9853.h has been pushed. Without it the panel stays dark or shows
// a washed-out image, because Arduino_ST7789::begin() only sends the
// ST7789's own init.
//
// The panel has no brightness command, so brightness is an LEDC PWM duty on
// the backlight GPIO — same approach as the LCD-1.54 port.

static Arduino_DataBus* bus = nullptr;
static Arduino_ST7789*  gfx = nullptr;

void display_hal_init(void) {
    bus = new Arduino_ESP32SPI(LCD_DC, LCD_CS, LCD_SCLK, LCD_MOSI,
                               GFX_NOT_DEFINED /* no MISO */);
    // Constructed in the panel's native portrait geometry with the GRAM
    // column offset; setRotation() below swaps the axes (and maps the offset
    // onto the right one) to give the UI a 320x172 landscape canvas.
    // Inversion comes from the vendor sequence: jd9853_reg_init() runs after
    // begin() and ends with INVON (0x21), whatever begin() sent. `ips` only
    // decides what begin()'s invertDisplay(false) sends (INVOFF here) and how
    // a later invertDisplay() reads its argument; nothing else calls it.
    gfx = new Arduino_ST7789(bus, LCD_RST, 0 /* rotation */, false /* ips */,
                             LCD_PANEL_W, LCD_PANEL_H,
                             LCD_COL_OFFSET, 0, LCD_COL_OFFSET, 0);
}

void display_hal_begin(void) {
    gfx->begin(40000000);   // 40 MHz write clock
    jd9853_reg_init(bus);
    gfx->setRotation(LCD_ROTATION);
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

void display_hal_tick(void) {
    // No runtime rotation on this board.
}

// SPI TFTs have no flush-region alignment requirement.
void display_hal_round_area(int32_t* x1, int32_t* y1, int32_t* x2, int32_t* y2) {
    (void)x1; (void)y1; (void)x2; (void)y2;
}

}  // namespace CLAWD_BOARD
