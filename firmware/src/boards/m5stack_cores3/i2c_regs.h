#pragma once
#include <stdint.h>

namespace CLAWD_BOARD {

// Single-register access on the internal I2C bus (board_init.cpp).
bool reg_read(uint8_t addr, uint8_t reg, uint8_t* val);
bool reg_write(uint8_t addr, uint8_t reg, uint8_t val);
// Sets and clears bits, leaving the register alone if it can't be read.
bool reg_bits(uint8_t addr, uint8_t reg, uint8_t set, uint8_t clear);

}  // namespace CLAWD_BOARD
