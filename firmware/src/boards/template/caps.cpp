#include "../../hal/board_caps.h"
#include "board.h"

namespace CLAWD_BOARD {

static const BoardCaps caps = {
    .name = BOARD_NAME,
    .width = LCD_WIDTH,
    .height = LCD_HEIGHT,
    .round_panel = false,    // true for a round panel; the layout keeps inside the circle
    .corner_px = 0,          // radius of the lit area's rounded corners in pixels, off the maker's dimension drawing
    // Use zero with no primary/secondary input. PWR is counted separately.
    .button_count = (uint8_t)(1 + BOARD_HAS_SECONDARY_BUTTON),
    // A board that turns its picture sets these from board.h
    // (BOARD_ORIENT_TURNS / BOARD_ORIENT_AUTO, docs/porting/capability-flags.md).
    .orient_turns = 0,
    .orient_auto  = ORIENT_AUTO_NONE,
    .has_battery  = (bool)BOARD_HAS_BATTERY,
    .has_imu      = (bool)BOARD_HAS_IMU,
    .minimal_ui   = false,   // full animated UI; true for e-ink / slow panels
    .has_pwr_button = false,  // set true once power.cpp reports PWR presses
    // Set false on non-touch boards and supply safe touch stubs.
    .has_touch = true,
    .mono_panel = false,     // true for a 1-bit panel (e-paper): docs/porting/capability-flags.md
    .rgb_panel = false,      // true for an RGB parallel panel (bounce buffers): USB updates only
    .voxel_world = VOXEL_NONE, // VOXEL_UNTRIED on an S3 with PSRAM; VOXEL_SEEN once somebody has seen it run
};

const BoardCaps& board_caps(void) { return caps; }

}  // namespace CLAWD_BOARD
