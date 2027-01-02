#include "../../hal/input_hal.h"

namespace CLAWD_BOARD {

// No application buttons: one key is the hardware reset, the other is the
// power chip's (power.cpp). The touch panel ends with the screen, so there is
// no button strip as on the Core2.

void input_hal_init(void) {}

bool input_hal_is_held(InputButton btn) {
    (void)btn;
    return false;
}

}  // namespace CLAWD_BOARD
