#include "board.h"
#include <Arduino.h>
#include <Wire.h>

namespace CLAWD_BOARD {

// Bring up the I2C bus shared by touch and the IMU, and light the backlight
// before the panel comes up so the first frame is not a black flash. The
// panel reset is pulsed by gfx->begin().
void board_init(void) {
    pinMode(LCD_BL, OUTPUT);
    digitalWrite(LCD_BL, HIGH);
    Wire.begin(IIC_SDA, IIC_SCL);
}

}  // namespace CLAWD_BOARD
