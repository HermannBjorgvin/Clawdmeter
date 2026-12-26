#include "board.h"
#include <Arduino.h>
#include <Wire.h>

namespace CLAWD_BOARD {

// Brings up the touch I2C bus. No IO expander on this board; the touch reset
// GPIO is pulsed in touch_hal_init().
void board_init(void) {
    Wire.begin(IIC_SDA, IIC_SCL);
}

}  // namespace CLAWD_BOARD
