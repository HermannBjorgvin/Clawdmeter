#include "../../hal/board_caps.h"
#include "board.h"

namespace CLAWD_BOARD {

const BoardCaps& board_caps(void) {
    // First read after board_init has accepted the wiring.
    static const auto& panel = *diy_profile().panel;
    static const BoardCaps caps = {
        .name = "Custom ESP32",
        .width = panel.width,
        .height = panel.height,
        .round_panel = panel.round,
        .button_count = 0,
        .orient_turns = (uint8_t)(panel.turns == 1 ? 0 : panel.turns),
        .orient_auto  = ORIENT_AUTO_NONE,
        .has_pwr_button = true,
        .pwr_button_is_boot = true,
    };
    return caps;
}

}  // namespace CLAWD_BOARD
