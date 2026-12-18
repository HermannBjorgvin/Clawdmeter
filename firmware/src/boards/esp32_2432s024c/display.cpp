#include "../../hal/display_hal.h"
#include "../../clawd_prefs.h"
#include "../../display_geometry.h"
#include "../../rotation_transition.h"
#include "board.h"

#include <Adafruit_ST7789.h>
#include <Arduino.h>
#include <SPI.h>

namespace CLAWD_BOARD {

static SPIClass& display_spi() {
    static SPIClass instance(HSPI);
    return instance;
}
static Adafruit_ST7789& display() {
    static Adafruit_ST7789 instance(&display_spi(), LCD_CS, LCD_DC, LCD_RESET);
    return instance;
}

static int32_t clamp_coordinate(int32_t value, int32_t maximum) {
    if (value < 0) {
        return 0;
    }
    if (value > maximum) {
        return maximum;
    }
    return value;
}

void display_hal_init(void) {
    display_spi().begin(LCD_SCLK, LCD_MISO, LCD_MOSI, LCD_CS);
    if (!ledcAttach(LCD_BACKLIGHT, 5000, 8)) {
        Serial.println("Backlight PWM attach failed");
    }
}

// Portrait (turn 0) or landscape (turn 1). Adafruit's setRotation sizes its
// own clipping; the panel uses BGR and needs MY instead of MX in portrait to
// avoid mirroring, and landscape additionally needs MX and MV. These two
// MADCTL values are the ones the portrait and _landscape images shipped
// with; no other orientation is offered (BOARD_ORIENT_TURNS).
static void apply_rotation(uint8_t turn) {
    const bool landscape = turn == LCD_TURN_LANDSCAPE;
    display().setRotation(landscape ? LCD_ROTATION_LANDSCAPE : 0);
    uint8_t madctl = landscape ? 0xE8 : 0x88;
    display().sendCommand(ST77XX_MADCTL, &madctl, 1);
}

void display_hal_begin(void) {
    display().init(LCD_NATIVE_WIDTH, LCD_NATIVE_HEIGHT, SPI_MODE0);
    display().setSPISpeed(40000000);
    apply_rotation(0);
    rotation_transition_begin(0);
    display().invertDisplay(false);
    display().fillScreen(ST77XX_BLACK);
    display_hal_set_brightness(200);
    Serial.printf("Display ST7789 ready (%dx%d native, HSPI 40MHz)\n",
                  LCD_NATIVE_WIDTH, LCD_NATIVE_HEIGHT);
}

void display_hal_set_brightness(uint8_t level) {
    ledcWrite(LCD_BACKLIGHT, level);
}

void display_hal_draw_bitmap(
    int32_t x,
    int32_t y,
    int32_t width,
    int32_t height,
    const uint16_t* pixels
) {
    display().drawRGBBitmap(x, y, pixels, width, height);
}

// The shared transition blanks, switches, relays out at the new size and
// ramps back (rotation_transition.h), from loop(), never inside a flush.
void display_hal_tick(void) {
    rotation_transition_tick(display_rotation_quadrant(), apply_rotation);
}

void display_hal_round_area(
    int32_t* x1,
    int32_t* y1,
    int32_t* x2,
    int32_t* y2
) {
    const DisplayGeometry g = display_geometry();   // portrait or landscape now
    *x1 = clamp_coordinate(*x1, g.width - 1);
    *y1 = clamp_coordinate(*y1, g.height - 1);
    *x2 = clamp_coordinate(*x2, g.width - 1);
    *y2 = clamp_coordinate(*y2, g.height - 1);
}

}  // namespace CLAWD_BOARD
