#include "../../hal/display_hal.h"
#include "../../clawd_prefs.h"
#include "../../rotation_transition.h"
#include "board.h"
#include <Arduino.h>
#include <Arduino_GFX_Library.h>

namespace CLAWD_BOARD {

// ILI9341 over plain 4-wire SPI on the ESP32's native HSPI pins. Same shape as
// the LCD-1.54 ST7789 port — Arduino_GFX hides the bus, the panel has no
// brightness command so brightness is LEDC PWM on the backlight GPIO, and
// there is no flush-alignment requirement.
//
// PANEL VARIANTS. Sunton has shipped this model with more than one panel and
// more than one gamma table, and the differences are all cosmetic-but-obvious
// on first boot. Two build flags cover what has been seen in the wild:
//
//   -DCYD_ILI9341_TYPE2      washed-out / crushed colours → alternate init
//                            (the equivalent of TFT_eSPI's ILI9341_2_DRIVER)
//   -DCYD_NO_INVERT_COLORS   photo-negative image → this panel does NOT need
//                            the inversion that is on by default
//
// Inversion defaults ON: the panel this port was brought up on renders a
// photo-negative image without it. If yours comes out inverted, that's the
// other revision — build with -DCYD_NO_INVERT_COLORS.

static Arduino_DataBus*  bus = nullptr;
static Arduino_ILI9341*  gfx = nullptr;

void display_hal_init(void) {
    // MISO is deliberately not claimed: the panel is write-only here, and
    // GPIO 12 is the MTDI strapping pin that selects flash voltage at reset.
    bus = new Arduino_ESP32SPI(LCD_DC, LCD_CS, LCD_SCLK, LCD_MOSI,
                               GFX_NOT_DEFINED /* no MISO */, HSPI);

    // Arduino_GFX's `ips` flag is what drives the panel's INVON/INVOFF.
#ifdef CYD_NO_INVERT_COLORS
    const bool ips = false;
#else
    const bool ips = true;
#endif

#ifdef CYD_ILI9341_TYPE2
    gfx = new Arduino_ILI9341(bus, LCD_RST, 0 /* portrait; display_hal_tick turns it */, ips,
                              LCD_NATIVE_WIDTH, LCD_NATIVE_HEIGHT,
                              0, 0, 0, 0,
                              ili9341_type2_init_operations,
                              sizeof(ili9341_type2_init_operations));
#else
    gfx = new Arduino_ILI9341(bus, LCD_RST, 0 /* portrait; display_hal_tick turns it */, ips,
                              LCD_NATIVE_WIDTH, LCD_NATIVE_HEIGHT);
#endif
}

void display_hal_begin(void) {
    gfx->begin(LCD_SPI_SPEED);
    gfx->fillScreen(0x0000);

    // Backlight comes up only after the panel has been cleared — board_init()
    // parked it LOW so power-on GRAM noise never reaches the screen.
    ledcAttach(LCD_BL, 5000 /* Hz */, 8 /* bits */);
    ledcWrite(LCD_BL, 200);

    rotation_transition_begin(0);
    Serial.printf("Display ILI9341 ready (%dx%d native, HSPI %d MHz)\n",
                  LCD_NATIVE_WIDTH, LCD_NATIVE_HEIGHT, LCD_SPI_SPEED / 1000000);
}

void display_hal_set_brightness(uint8_t level) {
    ledcWrite(LCD_BL, level);
}

void display_hal_draw_bitmap(int32_t x, int32_t y, int32_t w, int32_t h,
                             const uint16_t* pixels) {
    if (gfx) gfx->draw16bitRGBBitmap(x, y, (uint16_t*)pixels, w, h);
}

// Portrait (0) or landscape (1), from `ro`: Arduino_ILI9341::setRotation,
// the same call the old landscape image made at construction. The shared
// transition blanks, switches, relays out at the new size and ramps back
// (rotation_transition.h), from loop(), never inside a flush.
static void apply_rotation(uint8_t r) { gfx->setRotation(r); }

void display_hal_tick(void) {
    if (!gfx) return;
    rotation_transition_tick(display_rotation_quadrant(), apply_rotation);
}

// ILI9341 over SPI has no flush-region alignment requirement.
void display_hal_round_area(int32_t* x1, int32_t* y1, int32_t* x2, int32_t* y2) {
    (void)x1; (void)y1; (void)x2; (void)y2;
}

}  // namespace CLAWD_BOARD
