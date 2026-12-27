#include "../../hal/board_caps.h"
#include "board.h"

namespace CLAWD_BOARD {

static const BoardCaps caps = {
    .name = BOARD_NAME,
    .width = LCD_WIDTH,
    .height = LCD_HEIGHT,
    // BOOT (primary) + GPIO5 (secondary). The PWR-role button on GPIO4 is
    // handled in power.cpp and not counted here.
    .button_count = (uint8_t)(1 + BOARD_HAS_SECONDARY_BUTTON),
    .orient_turns = BOARD_ORIENT_TURNS,   // board.h
    .orient_auto  = BOARD_ORIENT_AUTO,
    .has_battery  = (bool)BOARD_HAS_BATTERY,
    .has_imu      = (bool)BOARD_HAS_IMU,
    .minimal_ui   = false,   // full animated UI; true for e-ink / slow panels
    .has_pwr_button = true,  // GPIO4, PWR role
    .has_touch = true,
    .legacy_gap_no_ppcp = true,
    .voxel_world = VOXEL_UNTRIED,
};

const BoardCaps& board_caps(void) { return caps; }

}  // namespace CLAWD_BOARD
