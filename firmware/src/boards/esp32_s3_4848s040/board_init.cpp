#include "board.h"
#include <Arduino.h>
#include <Wire.h>

namespace CLAWD_BOARD {

void board_init(void) {
    Wire.begin(IIC_SDA, IIC_SCL, 400000UL);
}

}  // namespace CLAWD_BOARD
