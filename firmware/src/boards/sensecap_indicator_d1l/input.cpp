#include "../../hal/input_hal.h"
#include "board.h"

namespace CLAWD_BOARD {

void input_hal_init(void) {}

bool input_hal_is_held(InputButton btn) {
    (void)btn;
    return false;
}

}  // namespace CLAWD_BOARD
