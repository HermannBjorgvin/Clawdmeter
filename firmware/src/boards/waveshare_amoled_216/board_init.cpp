#include "board.h"
#include <Arduino.h>
#include <Wire.h>

namespace CLAWD_BOARD {

// Bring up the shared I2C bus. AMOLED-2.16 has no IO expander, so this is
// all the early init needed before display/touch/power/imu HAL calls.
void board_init(void) {
    Wire.begin(IIC_SDA, IIC_SCL);
}

}  // namespace CLAWD_BOARD
