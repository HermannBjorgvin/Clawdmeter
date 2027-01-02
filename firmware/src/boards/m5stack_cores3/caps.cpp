#include "../../hal/board_caps.h"
#include "board.h"

namespace CLAWD_BOARD {

static const BoardCaps caps = {
    .name = BOARD_NAME,
    .width = LCD_WIDTH,
    .height = LCD_HEIGHT,
    .round_panel = false,
    .button_count = 0,        // the power button is the only one the firmware reads
    .has_battery  = (bool)BOARD_HAS_BATTERY,
    .has_imu      = (bool)BOARD_HAS_IMU,
    .minimal_ui   = false,
    .has_pwr_button = true,   // AXP2101 power key
    .has_touch = true,
};

const BoardCaps& board_caps(void) { return caps; }

}  // namespace CLAWD_BOARD
