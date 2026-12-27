#include "../../hal/board_caps.h"
#include "board.h"

namespace CLAWD_BOARD {

static const BoardCaps caps = {
    .name = BOARD_NAME,
    .width = LCD_WIDTH,
    .height = LCD_HEIGHT,
    .round_panel = false,
    .button_count = (uint8_t)(1 + BOARD_HAS_SECONDARY_BUTTON),
    .orient_turns = BOARD_ORIENT_TURNS,   // board.h
    .orient_auto  = BOARD_ORIENT_AUTO,
    .has_battery = (bool)BOARD_HAS_BATTERY,
    .has_imu = (bool)BOARD_HAS_IMU,
    .minimal_ui = false,     // full animated UI
    .has_pwr_button = true,  // AXP2101 PKEY, see power.cpp
    .has_touch = true,
    .voxel_world = VOXEL_UNTRIED,
};

const BoardCaps& board_caps(void) { return caps; }

}  // namespace CLAWD_BOARD
