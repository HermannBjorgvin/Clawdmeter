#include "../../hal/display_hal.h"
#include "../../rotation_transition.h"
#include "board.h"
#include <Arduino_GFX_Library.h>

static Arduino_GFX* gfx;
static uint8_t backlight;

void display_hal_init(void) {
    const auto& p = diy_profile();
    const auto& pins = p.pins;
    // A write-only bus. In particular, leave MISO free for a user-chosen DC or CS.
    auto* bus = new Arduino_ESP32SPI(pins[diy::DC_PIN], pins[diy::CS_PIN], pins[diy::SCK_PIN],
                                     pins[diy::MOSI_PIN], GFX_NOT_DEFINED, VSPI);
    const int8_t reset = pins[diy::RESET_PIN] == diy::NC ? GFX_NOT_DEFINED : pins[diy::RESET_PIN];
    if (p.panel == diy::ILI320) {
        gfx = new Arduino_ILI9341(bus, reset, 0, p.inverted, p.width(), p.height());
    } else {
        // 170-wide glass is centered. The square panel's hidden rows move
        // to the leading edge for turns 2 and 3.
        const int x = (240 - p.width()) / 2;
        gfx = new Arduino_ST7789(bus, reset, 0, p.inverted, p.width(), p.height(), x, 0, x, 320-p.height());
    }
    backlight = pins[diy::BACKLIGHT_PIN];
}

void display_hal_begin(void) {
    gfx->begin(40000000);
    gfx->fillScreen(0);
    if (backlight != diy::NC) ledcAttach(backlight, 5000, 8);
    rotation_transition_begin(0);
}

void display_hal_set_brightness(uint8_t level) {
    if (backlight != diy::NC) ledcWrite(backlight, level);
}

void display_hal_draw_bitmap(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t* pixels) {
    gfx->draw16bitRGBBitmap(x, y, const_cast<uint16_t*>(pixels), w, h);
}

void display_hal_tick(void) {
    rotation_transition_tick(display_rotation_quadrant(), [](uint8_t r) { gfx->setRotation(r); });
}

void display_hal_round_area(int32_t*, int32_t*, int32_t*, int32_t*) {}
