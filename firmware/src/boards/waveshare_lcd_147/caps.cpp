#include "../../hal/board_caps.h"
#include "board.h"

namespace CLAWD_BOARD {

static const BoardCaps caps = {
    .name = BOARD_NAME,
    .width = LCD_WIDTH,
    .height = LCD_HEIGHT,
    .corner_px = 23,         // 2.3 mm on Waveshare's drawing of the C6 board
    // Zero HID buttons: the kit's only usable key (BOOT) is given the PWR
    // role in power.cpp — see the comment in board.h. Shared code handles a
    // board with no primary button (the HID Space / Shift+Tab paths simply
    // never fire).
    .button_count = 0,
    .has_battery  = (bool)BOARD_HAS_BATTERY,
    .has_imu      = (bool)BOARD_HAS_IMU,
    .minimal_ui   = false,   // full animated UI
    .has_pwr_button = true,  // BOOT (GPIO 0) carries the PWR role, see power.cpp
    .has_touch = true,
    .voxel_world = VOXEL_UNTRIED,
};

const BoardCaps& board_caps(void) { return caps; }

}  // namespace CLAWD_BOARD
