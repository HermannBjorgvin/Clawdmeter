#include "../../hal/input_hal.h"

namespace CLAWD_BOARD {

void input_hal_init(void) {}

bool input_hal_is_held(InputButton button) {
    (void)button;
    return false;
}

}  // namespace CLAWD_BOARD
