#include "io_expander.h"
#include "board.h"
#include <Arduino.h>
#include <Wire.h>

namespace CLAWD_BOARD {

// TCA9554 register map
#define IOX_REG_INPUT    0x00
#define IOX_REG_OUTPUT   0x01
#define IOX_REG_CONFIG   0x03   // 1 = input, 0 = output

#define IOX_OUTPUT_PINS  ((1u << IOX_PIN_EPD_PWR) | (1u << IOX_PIN_AUDIO_PWR) | \
                          (1u << IOX_PIN_PA_CTRL) | (1u << IOX_PIN_VBAT_LATCH))
// Panel, audio power and the battery latch on. The amp stays off until a
// ding plays (sound.cpp), so the idle class-D amp adds no hiss.
#define IOX_OUTPUT_DEFAULT ((1u << IOX_PIN_EPD_PWR) | (1u << IOX_PIN_AUDIO_PWR) | \
                            (1u << IOX_PIN_VBAT_LATCH))

// Starts at the default so a set() before init can't write the latch LOW.
static uint8_t output_state = IOX_OUTPUT_DEFAULT;

static bool write_reg(uint8_t reg, uint8_t val) {
    Wire.beginTransmission(XCA9554_ADDR);
    Wire.write(reg);
    Wire.write(val);
    return Wire.endTransmission() == 0;
}

static bool read_reg(uint8_t reg, uint8_t& val) {
    Wire.beginTransmission(XCA9554_ADDR);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(XCA9554_ADDR, (uint8_t)1) != 1) return false;
    val = Wire.read();
    return true;
}

bool io_expander_init(void) {
    // The TCA9554 keeps its outputs through an ESP32 reset, and EXIO5 LOW
    // cuts battery power. So the levels go in before the pins become
    // outputs, and nothing ever pulses them LOW (the SSD1681 has its own
    // RST pin and needs no power-cycle).
    if (!write_reg(IOX_REG_OUTPUT, output_state) ||
        !write_reg(IOX_REG_CONFIG, (uint8_t)~IOX_OUTPUT_PINS)) {
        Serial.println("TCA9554 not found: no battery latch, no panel power");
        return false;
    }
    return true;
}

void io_expander_set(uint8_t pin, bool high) {
    if (pin > 7) return;
    if (high) output_state |= (1u << pin);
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
