#include "board.h"
#include <Arduino.h>
#include <Wire.h>

namespace CLAWD_BOARD {

// The display and touch resets are separate direct GPIOs.
void board_init(void) {
    Wire.begin(IIC_SDA, IIC_SCL);
}

}  // namespace CLAWD_BOARD
