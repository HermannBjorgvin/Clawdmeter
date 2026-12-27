#include "../../hal/board_caps.h"
#include "board.h"

namespace CLAWD_BOARD {

static const BoardCaps caps = {
    .name = BOARD_NAME,
    .width = LCD_WIDTH,
    .height = LCD_HEIGHT,
    .corner_px = 72,         // the same panel as the S3 board's
    // BOOT (primary) + KEY (secondary) GPIO buttons. PWR is on the AXP
    // PKEY and handled separately (not counted here).
    .button_count = (uint8_t)(1 + BOARD_HAS_SECONDARY_BUTTON),
    .orient_turns = BOARD_ORIENT_TURNS,   // board.h
    .orient_auto  = BOARD_ORIENT_AUTO,
    .has_battery = (bool)BOARD_HAS_BATTERY,
    .has_imu = (bool)BOARD_HAS_IMU,
    .minimal_ui   = false,   // full animated UI; true for e-ink / slow panels
    .has_pwr_button = true,  // AXP2101 PKEY
    .has_touch = true,
};

const BoardCaps& board_caps(void) { return caps; }

}  // namespace CLAWD_BOARD
