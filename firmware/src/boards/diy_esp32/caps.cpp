#include "../../hal/board_caps.h"
#include "board.h"

const BoardCaps& board_caps(void) {
    // First read after board_init has accepted the wiring.
    static const BoardCaps caps = {
        .name = "Custom ESP32",
        .width = diy_profile().width(),
        .height = diy_profile().height(),
        .round_panel = false,
        .button_count = 0,
        .orient_turns = BOARD_ORIENT_TURNS,
        .orient_auto  = BOARD_ORIENT_AUTO,
        .has_pwr_button = true,
        .pwr_button_is_boot = true,
    };
    return caps;
}
