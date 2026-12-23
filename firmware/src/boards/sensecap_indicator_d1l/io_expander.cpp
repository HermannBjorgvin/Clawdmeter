#include "io_expander.h"
#include "board.h"
#include "../../hal/console.h"
#include <Arduino.h>
#include <Wire.h>

namespace CLAWD_BOARD {

// PCA9535 register map (port 0):
//   0x00 = input port 0   (read)
//   0x02 = output port 0  (write)
//   0x06 = config port 0  (1 = input, 0 = output)
#define IOX_REG_INPUT   0x00
#define IOX_REG_OUTPUT  0x02
#define IOX_REG_CONFIG  0x06

// P04 and P07 are outputs (0); all other pins are inputs (1).
// 0b01101111 = 0x6F: bits 4 and 7 cleared, rest set.
#define IOX_CONFIG_MASK    0x6F
// All outputs HIGH at init: CS deasserted, touch RST released.
#define IOX_OUTPUT_DEFAULT 0xFF

static uint8_t output_state = IOX_OUTPUT_DEFAULT;

static bool write_reg(uint8_t reg, uint8_t val) {
    Wire.beginTransmission(SENSECAP_PCA9535_ADDR);
    Wire.write(reg);
    Wire.write(val);
    return Wire.endTransmission() == 0;
}

static bool read_reg(uint8_t reg, uint8_t& val) {
    Wire.beginTransmission(SENSECAP_PCA9535_ADDR);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(SENSECAP_PCA9535_ADDR, (uint8_t)1) != 1) return false;
    val = Wire.read();
    return true;
}

bool io_expander_init(void) {
    if (!write_reg(IOX_REG_CONFIG, IOX_CONFIG_MASK)) {
        device_console().println("PCA9535 init failed");
        return false;
    }
    output_state = IOX_OUTPUT_DEFAULT;
    if (!write_reg(IOX_REG_OUTPUT, output_state)) {
        device_console().println("PCA9535 init failed (output)");
        return false;
    }
    device_console().println("PCA9535 init OK");
    return true;
}

void io_expander_set(uint8_t pin, bool high) {
    if (pin > 7) return;
    if (high) output_state |=  (1u << pin);
    else      output_state &= ~(1u << pin);
    write_reg(IOX_REG_OUTPUT, output_state);
}

bool io_expander_get(uint8_t pin) {
    if (pin > 7) return false;
    uint8_t v = 0;
    if (!read_reg(IOX_REG_INPUT, v)) return false;
    return (v & (1u << pin)) != 0;
}

}  // namespace CLAWD_BOARD
