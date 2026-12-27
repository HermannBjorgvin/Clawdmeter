#pragma once
#include <stdint.h>

namespace CLAWD_BOARD {

// TCA9554 8-bit I2C IO expander, board-private. It holds the battery power
// latch and the panel power, so board_init() brings it up before anything
// else.

bool io_expander_init(void);
void io_expander_set(uint8_t pin, bool high);
bool io_expander_get(uint8_t pin);

}  // namespace CLAWD_BOARD
