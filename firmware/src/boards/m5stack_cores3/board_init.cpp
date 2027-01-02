#include "../../hal/board_info_hal.h"
#include "board.h"
#include "i2c_regs.h"
#include <Arduino.h>
#include <Wire.h>

namespace CLAWD_BOARD {

bool reg_write(uint8_t addr, uint8_t reg, uint8_t val) {
    Wire.beginTransmission(addr);
    Wire.write(reg);
    Wire.write(val);
    return Wire.endTransmission() == 0;
}

bool reg_read(uint8_t addr, uint8_t reg, uint8_t* val) {
    Wire.beginTransmission(addr);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(addr, (uint8_t)1) != 1) return false;
    *val = Wire.read();
    return true;
}

bool reg_bits(uint8_t addr, uint8_t reg, uint8_t set, uint8_t clear) {
    uint8_t v;
    return reg_read(addr, reg, &v) && reg_write(addr, reg, (uint8_t)((v & ~clear) | set));
}

// Rails and values follow M5Stack's own CoreS3 bring-up (M5GFX / M5Unified).
void board_init(void) {
    pinMode(SD_CS, OUTPUT);
    digitalWrite(SD_CS, HIGH);
    Wire.begin(IIC_SDA, IIC_SCL, 400000);

    // AXP2101. 0x90 enables the rails: b0..b3 ALDO1..4, b4 BLDO1, b5 BLDO2,
    // b7 DLDO1 (backlight, off until display_hal_begin()).
    reg_bits(AXP2101_ADDR, 0x23, 0, 0x1F);   // a rail dip must not latch the chip off
    reg_bits(AXP2101_ADDR, 0x90, 0, 0x80);
    reg_write(AXP2101_ADDR, 0x92, 18 - 5);   // ALDO1 1.8 V (amplifier)
    reg_write(AXP2101_ADDR, 0x94, 33 - 5);   // ALDO3 3.3 V
    reg_write(AXP2101_ADDR, 0x95, 33 - 5);   // ALDO4 3.3 V (microSD)
    reg_bits(AXP2101_ADDR, 0x90, 0x3F, 0);
    reg_bits(AXP2101_ADDR, 0x27, 0x10, 0x30);   // power key: "long press" at 1.5 s

    // AW9523B outputs: P0_0 touch reset, P0_2 amplifier reset, P1_0 camera
    // reset, P1_1 panel reset. The 5 V switches (P0_1, P0_5, P1_7) are left
    // as they are. The amplifier stays in reset between dings (sound.cpp).
    reg_bits(AW9523_ADDR, 0x02, 0, 0x05);
    reg_bits(AW9523_ADDR, 0x03, 0, 0x03);
    reg_write(AW9523_ADDR, 0x04, 0x18);      // port 0 directions (1 = input)
    reg_write(AW9523_ADDR, 0x05, 0x0C);      // port 1 directions
    reg_write(AW9523_ADDR, 0x11, 0x10);      // port 0 push-pull
    reg_write(AW9523_ADDR, 0x12, 0xFF);      // GPIO mode, not LED drive
    reg_write(AW9523_ADDR, 0x13, 0xFF);
    delay(20);
    reg_bits(AW9523_ADDR, 0x02, 0x01, 0);
    const bool ok = reg_bits(AW9523_ADDR, 0x03, 0x03, 0);
    delay(120);
    Serial.printf("CoreS3 SE: panel and touch resets %s\n", ok ? "released" : "FAILED (no IO expander)");
}

// Reported by the `info` serial command: the panel controller. Valid after
// display_hal_init().
const char* cores3_panel_name(void);  // display.cpp
const char* board_hal_rev(void) { return cores3_panel_name(); }

}  // namespace CLAWD_BOARD
