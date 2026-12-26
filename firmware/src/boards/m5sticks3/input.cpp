#include "../../hal/input_hal.h"
#include "board.h"
#include <Arduino.h>

namespace CLAWD_BOARD {

void input_hal_init(void) {
    pinMode(BTN_A_GPIO, INPUT_PULLUP);
}

bool input_hal_is_held(InputButton btn) {
    switch (btn) {
    case INPUT_BTN_PRIMARY:
        return digitalRead(BTN_A_GPIO) == LOW;
    case INPUT_BTN_SECONDARY:
        return false;   // BtnB is the PWR-role button — see power.cpp
    }
    return false;
}

}  // namespace CLAWD_BOARD
