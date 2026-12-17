#include "../../hal/display_hal.h"
#include "../../rotation_transition.h"
#include "board.h"
#include <Arduino_GFX_Library.h>
#include <new>
#include "../common/ili9342_m5.inc"
#include "../common/jd9853.h"

namespace CLAWD_BOARD {

static Arduino_DataBus* bus;
static Arduino_GFX* gfx;
static Arduino_OLED* oled;
static uint8_t backlight;

void display_hal_init(void) {
    const auto& profile = diy_profile();
    const auto& p = *profile.panel;
    const auto& pins = profile.pins;
    backlight = profile.backlight();
    const int8_t reset = pins[diy::RESET_PIN] == diy::NC ? GFX_NOT_DEFINED : pins[diy::RESET_PIN];
    if (p.bus == diy::Bus::QSPI) {
        bus = new (std::nothrow) Arduino_ESP32QSPI(pins[diy::CS_PIN], pins[diy::SCK_PIN], pins[diy::D0_PIN],
                                    pins[diy::D1_PIN], pins[diy::D2_PIN], pins[diy::D3_PIN]);
    } else {
        // Write-only. Arduino_GFX selects VSPI on classic ESP32, FSPI on S3/C6.
        bus = new (std::nothrow) Arduino_ESP32SPI(pins[diy::DC_PIN], pins[diy::CS_PIN], pins[diy::SCK_PIN],
                                   pins[diy::MOSI_PIN], GFX_NOT_DEFINED);
    }

    if (!bus) diy_wait_for_profile();

    switch (p.driver) {
    case diy::Driver::SH8601:
        oled = new (std::nothrow) Arduino_SH8601(bus, reset, 0, p.width, p.height);
        break;
    case diy::Driver::CO5300:
        oled = new (std::nothrow) Arduino_CO5300(bus, reset, 0, p.width, p.height, p.col1, p.row1, p.col2, p.row2);
        break;
    case diy::Driver::RM690B0:
        oled = new (std::nothrow) Arduino_RM690B0(bus, reset, 0, p.width, p.height, p.col1, p.row1, p.col2, p.row2);
        break;
    case diy::Driver::ILI9341:
        gfx = new (std::nothrow) Arduino_ILI9341(bus, reset, 0, profile.inverted, p.width, p.height);
        break;
    case diy::Driver::ILI9342C:
    case diy::Driver::ILI9342E:
        gfx = new (std::nothrow) M5_ILI9342(bus, reset, 0, profile.inverted,
                             p.driver == diy::Driver::ILI9342C ? ILI9342_VARIANT_C : ILI9342_VARIANT_E);
        break;
    case diy::Driver::ST7796:
        gfx = new (std::nothrow) Arduino_ST7796(bus, reset, 0, profile.inverted, p.width, p.height);
        break;
    case diy::Driver::JD9853:
    case diy::Driver::ST7789:
        gfx = new (std::nothrow) Arduino_ST7789(bus, reset, 0, profile.inverted, p.width, p.height,
                                 p.col1, p.row1, p.col2, p.row2);
        break;
    }
    if (oled) gfx = oled;
    if (!gfx) diy_wait_for_profile();
}

void display_hal_begin(void) {
    // The 3.5" ST7796 uses mode 0, overriding the ESP32 driver default of 3.
    const auto driver = diy_profile().panel->driver;
    const bool ok = driver == diy::Driver::ST7796
        ? static_cast<Arduino_ST7796*>(gfx)->begin(40000000, SPI_MODE0)
        : gfx->begin(40000000);
    // In particular, a failed QSPI DMA allocation leaves no usable bus.
    if (!ok) diy_wait_for_profile();
    if (driver == diy::Driver::JD9853) {
        jd9853_reg_init(bus);
        gfx->invertDisplay(false); // reapply the configured IPS flag after the vendor INVON
    }
    gfx->fillScreen(0);
    if (backlight != diy::NC && !ledcAttach(backlight, 5000, 8)) diy_wait_for_profile();
    rotation_transition_begin(0);
}

void display_hal_set_brightness(uint8_t level) {
    if (oled) oled->setBrightness(level);
    else if (backlight != diy::NC) ledcWrite(backlight, level);
}

void display_hal_draw_bitmap(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t* pixels) {
    gfx->draw16bitRGBBitmap(x, y, const_cast<uint16_t*>(pixels), w, h);
}

void display_hal_tick(void) {
    if (oled) return; // fixed upright, no software rotation buffer
    rotation_transition_tick(display_rotation_quadrant(), [](uint8_t r) { gfx->setRotation(r); });
}

void display_hal_round_area(int32_t* x1, int32_t* y1, int32_t* x2, int32_t* y2) {
    if (!oled) return;
    // CO5300 requires even-aligned writes. All AMOLED windows have even dimensions.
    *x1 &= ~1;
    *y1 &= ~1;
    *x2 |= 1;
    *y2 |= 1;
}

}  // namespace CLAWD_BOARD
