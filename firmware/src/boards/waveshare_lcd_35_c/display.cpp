#include "../../hal/display_hal.h"
#include "../../hal/panel_stream.h"
#include "../../clawd_prefs.h"
#include "../../rotation_transition.h"
#include "../common/lent_bus.h"
#include "board.h"
#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <lvgl.h>

namespace CLAWD_BOARD {

// Waveshare LCD-3.5-C: ST7796 IPS panel over 4-wire SPI, 320x480 portrait.
// Every turn is the driver's own Arduino_ST7796::setRotation (MADCTL row /
// column exchange in hardware), so there is no software rotation or PSRAM
// buffer. Turns 1 and 3 are landscape: Arduino_GFX takes 480x320, and
// display_geometry.h resizes LVGL and rebuilds the meters live.

#define BL_PWM_FREQ   5000
#define BL_PWM_BITS   8

// setRotation 0 = upright (portrait), 1..3 = clockwise quarter turns.
#define ROT_UPRIGHT   0

static LentSpi*        bus = nullptr;
static Arduino_ST7796* gfx = nullptr;

void display_hal_init(void) {
    bus = new LentSpi(LCD_DC, LCD_CS, LCD_SCK, LCD_MOSI);
    gfx = new Arduino_ST7796(
        bus, LCD_RST, ROT_UPRIGHT, true /*IPS*/,
        LCD_WIDTH, LCD_HEIGHT, 0, 0, 0, 0);
    rotation_transition_begin(ROT_UPRIGHT);
}

const PanelStream* display_hal_stream(void) {
    static const PanelStream panel = {.wire = PanelStream::SPI, .carries_on = false, .turns = true,
                                      .lend = [](void (*finish)(void)) { lend_bus(bus, gfx, finish); },
                                      .cs = LCD_CS, .dc = LCD_DC, .mode = SPI_MODE0, .hz = 80000000};
    return &panel;
}

void display_hal_begin(void) {
    // Waveshare's ST7796 wiring uses SPI mode 0. Arduino GFX defaults to
    // mode 3 on ESP32, which leaves this panel backlit but command-deaf.
    gfx->begin(80000000, SPI_MODE0);
    gfx->fillScreen(0x0000);
    // Enable the backlight only after the panel is initialized + cleared, so
    // there's no white flash on boot. LEDC gives us real brightness control.
    ledcAttach(LCD_BL, BL_PWM_FREQ, BL_PWM_BITS);
    ledcWrite(LCD_BL, 200);
}

void display_hal_set_brightness(uint8_t level) {
    ledcWrite(LCD_BL, level);
}

void display_hal_draw_bitmap(int32_t x, int32_t y, int32_t w, int32_t h,
                             const uint16_t* pixels) {
    if (gfx) gfx->draw16bitRGBBitmap(x, y, (uint16_t*)pixels, w, h);
}

// Auto: the IMU's 0/180 flip (imu.cpp). Fixed `ro` n: setRotation(n). The
// shared transition blanks, switches, relays out a size change and ramps back
// (rotation_transition.h); it runs from loop(), never inside a flush.
static void apply_rotation(uint8_t r) { gfx->setRotation(r); }

void display_hal_tick(void) {
    if (!gfx) return;
    rotation_transition_tick(display_rotation_quadrant(), apply_rotation);
}

void display_hal_round_area(int32_t* x1, int32_t* y1, int32_t* x2, int32_t* y2) {
    // ST7796 has no even-alignment constraint on flush regions.
    (void)x1; (void)y1; (void)x2; (void)y2;
}

}  // namespace CLAWD_BOARD
