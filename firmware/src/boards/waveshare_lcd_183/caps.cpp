#include "../../hal/board_caps.h"
#include "board.h"

namespace CLAWD_BOARD {

static const BoardCaps caps = {
    .name = BOARD_NAME,
    .width = LCD_WIDTH,
    .height = LCD_HEIGHT,
    .round_panel = false,
    .corner_px = 38,         // measured on Waveshare's pictures, +-2
    .button_count = 1,
    .has_battery = true,
    .has_imu = true,
    .minimal_ui = false,     // full animated UI
    .has_pwr_button = true,  // AXP2101 PKEY, see power.cpp
    .has_touch = true,
    .voxel_world = VOXEL_UNTRIED,
};

const BoardCaps& board_caps(void) { return caps; }

}  // namespace CLAWD_BOARD
