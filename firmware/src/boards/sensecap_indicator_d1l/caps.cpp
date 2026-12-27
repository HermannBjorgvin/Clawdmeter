#include "../../hal/board_caps.h"
#include "board.h"

namespace CLAWD_BOARD {

static const BoardCaps caps = {
    .name         = BOARD_NAME,
    .width        = LCD_WIDTH,
    .height       = LCD_HEIGHT,
    .round_panel = false,
    .button_count = 0,   // no BOOT/primary key: the GPIO 38 key is the PWR role
    .has_battery  = (bool)BOARD_HAS_BATTERY,
    .has_imu      = (bool)BOARD_HAS_IMU,
    .minimal_ui   = false,   // full animated UI
    .has_pwr_button = true,  // GPIO38 user button, PWR role (power.cpp)
    .has_touch = true,
    .rgb_panel = true,       // USB updates only for now (board_caps.h)
    .voxel_world = VOXEL_UNTRIED,
};

const BoardCaps& board_caps(void) { return caps; }

}  // namespace CLAWD_BOARD
