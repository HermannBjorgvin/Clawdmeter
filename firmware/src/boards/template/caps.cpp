#include "../../hal/board_caps.h"
#include "board.h"

static const BoardCaps caps = {
    .name = BOARD_NAME,
    .width = LCD_WIDTH,
    .height = LCD_HEIGHT,
    .round_panel = false,    // true for a round panel; the layout keeps inside the circle
    .button_count = (uint8_t)(1 + BOARD_HAS_SECONDARY_BUTTON),
    .has_rotation = (bool)BOARD_HAS_ROTATION,
    .has_battery  = (bool)BOARD_HAS_BATTERY,
    .has_imu      = (bool)BOARD_HAS_IMU,
    .minimal_ui   = false,   // full animated UI; true for e-ink / slow panels
    .has_pwr_button = false,  // set true once power.cpp reports PWR presses
    .has_touch = true,
    .mono_panel = false,     // true for a 1-bit panel (e-paper): docs/porting/capability-flags.md
    .rgb_panel = false,      // true for an RGB parallel panel (bounce buffers): USB updates only
};

const BoardCaps& board_caps(void) { return caps; }
