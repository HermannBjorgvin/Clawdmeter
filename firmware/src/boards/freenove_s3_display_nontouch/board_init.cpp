#include "board.h"

namespace CLAWD_BOARD {

// Nothing to bring up before the display: no I2C devices are used, no IO
// expander gates the panel, and the backlight pin is configured in
// display_hal_begin().
void board_init(void) {}

}  // namespace CLAWD_BOARD
