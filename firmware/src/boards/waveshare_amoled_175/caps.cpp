#include "../../hal/board_caps.h"
#include "board.h"

namespace CLAWD_BOARD {

static const BoardCaps caps = {
    .name = BOARD_NAME,
    .width = LCD_WIDTH,
    .height = LCD_HEIGHT,
    .round_panel = true,
    .button_count = 1,
    .orient_turns = BOARD_ORIENT_TURNS,
    .orient_auto  = BOARD_ORIENT_AUTO,
    .has_battery = true,
    .has_imu = true,
    .minimal_ui = false,
    .has_pwr_button = true,
    .has_touch = true,
    .voxel_world = VOXEL_UNTRIED,
};

const BoardCaps& board_caps(void) { return caps; }

}  // namespace CLAWD_BOARD
