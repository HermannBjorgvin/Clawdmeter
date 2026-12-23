#include "board.h"

#include <Arduino.h>
#include <Wire.h>

namespace CLAWD_BOARD {

void board_init(void) {
    // The rear RGB LED's green and blue, lit when low. The shared app looks
    // for PSRAM before the preset is known, and on a board without it the
    // Arduino core leaves both pins driven low.
    pinMode(16, INPUT);
    pinMode(17, INPUT);

    Wire.begin(IIC_SDA, IIC_SCL);
    Wire.setClock(400000);

    pinMode(TP_RESET, OUTPUT);
    digitalWrite(TP_RESET, LOW);
    delay(10);
    digitalWrite(TP_RESET, HIGH);
    delay(50);
}

}  // namespace CLAWD_BOARD
