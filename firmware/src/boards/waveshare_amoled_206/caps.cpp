#include "../../hal/board_caps.h"
#include "board.h"

namespace CLAWD_BOARD {

static const BoardCaps caps = {
    .name = BOARD_NAME,
    .width = LCD_WIDTH,
    .height = LCD_HEIGHT,
    .corner_px = 114,         // R9.2 mm on Waveshare's size drawing
    .button_count = 1,
    .has_battery = true,
    .has_imu = true,
    .minimal_ui   = false,   // full animated UI; true for e-ink / slow panels
    .has_pwr_button = true,  // AXP2101 PKEY
    .has_touch = true,
    .voxel_world = VOXEL_UNTRIED,
};

const BoardCaps& board_caps(void) { return caps; }

}  // namespace CLAWD_BOARD
