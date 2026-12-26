#include "../../hal/input_hal.h"
#include "board.h"
#include <Arduino.h>

namespace CLAWD_BOARD {

void input_hal_init(void) {
    pinMode(BTN_BACK_GPIO, INPUT_PULLUP);
}

bool input_hal_is_held(InputButton btn) {
    switch (btn) {
    case INPUT_BTN_PRIMARY:
        return digitalRead(BTN_BACK_GPIO) == LOW;
    case INPUT_BTN_SECONDARY:
        return false;   // BOOT is the only button on this board
    }
    return false;
}

}  // namespace CLAWD_BOARD
