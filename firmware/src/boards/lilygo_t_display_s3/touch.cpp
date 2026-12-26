#include "../../hal/touch_hal.h"

namespace CLAWD_BOARD {

// The Basic T-Display S3 has no touch controller.

void touch_hal_init(void) {}

void touch_hal_read(uint16_t* x, uint16_t* y, bool* pressed) {
    *x = 0;
    *y = 0;
    *pressed = false;
}

}  // namespace CLAWD_BOARD
