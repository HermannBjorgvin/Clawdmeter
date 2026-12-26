#include "board.h"

#include <Arduino.h>

namespace CLAWD_BOARD {

// Nothing on this board gates the panel: LCD reset is tied to EN, touch sits
// on its own SPI bus, and there is no I2C peripheral at all (so no Wire.begin
// here, unlike every other port). All board_init() has to do is park the
// backlight off, so the panel stays dark through ILI9341 init instead of
// flashing whatever noise is in GRAM at power-on.
void board_init(void) {
    // The rear RGB LED's green and blue, lit when low. The shared app looks
    // for PSRAM before the preset is known, and on a board without it the
    // Arduino core leaves both pins driven low.
    pinMode(16, INPUT);
    pinMode(17, INPUT);

    pinMode(LCD_BL, OUTPUT);
    digitalWrite(LCD_BL, LOW);
}

}  // namespace CLAWD_BOARD
