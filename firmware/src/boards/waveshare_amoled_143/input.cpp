#include "../../hal/input_hal.h"
#include "board.h"
#include <Arduino.h>

namespace CLAWD_BOARD {

// Only the BOOT button is a usable physical input on this board. There is no
// secondary button (no HID Shift+Tab) and no PWR button — pairing is the 5 s
// touch hold on the pairing hint (BoardCaps.has_pwr_button = false).

void input_hal_init(void) {
    pinMode(BTN_BACK_GPIO, INPUT_PULLUP);
}

bool input_hal_is_held(InputButton btn) {
    switch (btn) {
    case INPUT_BTN_PRIMARY:
        return digitalRead(BTN_BACK_GPIO) == LOW;
    case INPUT_BTN_SECONDARY:
        return false;   // not present on this board
    }
    return false;
}

}  // namespace CLAWD_BOARD
