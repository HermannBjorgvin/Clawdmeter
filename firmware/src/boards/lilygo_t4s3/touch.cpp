#include "../../hal/driver_instance.h"
#include "../../hal/touch_hal.h"
#include "board.h"
#include <Arduino.h>
#include <Wire.h>
#include <TouchDrvCST.hpp>

namespace CLAWD_BOARD {

static volatile bool     touch_data_ready = false;
static volatile bool     touch_pressed = false;
static volatile uint16_t touch_x = 0;
static volatile uint16_t touch_y = 0;

static void IRAM_ATTR touch_isr(void) {
    touch_data_ready = true;
}

void touch_hal_init(void) {
    auto& touch = driver_instance<TouchDrvCST226>();
    touch.setPins(TP_RST, TP_INT);
    // No pins: board_init() already started Wire, and SensorLib would
    // call Wire.setPins() on the running bus (an [E] log line).
    if (!touch.begin(Wire, CST226_ADDR)) {
        Serial.println("CST226 init failed");
        return;
    }
    touch.setMaxCoordinates(LCD_WIDTH, LCD_HEIGHT);
    // Empirical swap/mirror for the CST226SE as mounted on the LilyGO
    // T4-S3 — touch X is the panel's long axis, Y is the short axis, and
    // X is mirrored relative to the display.
    touch.setSwapXY(true);
    touch.setMirrorXY(true, false);
    pinMode(TP_INT, INPUT_PULLUP);
    attachInterrupt(TP_INT, touch_isr, FALLING);
    Serial.println("CST226 init OK");
}

void touch_hal_read(uint16_t* x, uint16_t* y, bool* pressed) {
    auto& touch = driver_instance<TouchDrvCST226>();
    if (touch_data_ready) {
        touch_data_ready = false;
        const TouchPoints &pts = touch.getTouchPoints();
        if (pts.hasPoints()) {
            touch_pressed = true;
            touch_x = pts.getPoint(0).x;
            touch_y = pts.getPoint(0).y;
        } else {
            touch_pressed = false;
        }
    }
    *x = touch_x;
    *y = touch_y;
    *pressed = touch_pressed;
}

}  // namespace CLAWD_BOARD
