#include "../../hal/board_caps.h"
#include "board.h"

namespace CLAWD_BOARD {

// Nobody knows whose glass it is: the radius of the panel of this size that
// Waveshare builds in. A square corner loses nothing by it.
static int16_t usual_corner(int w, int h) {
    static const int16_t known[][3] = {{480, 480, 72}, {410, 502, 114}, {368, 448, 58}, {240, 284, 38}, {172, 320, 23}};
    for (const auto& k : known) if (k[0] == w && k[1] == h) return k[2];
    return 0;
}

const BoardCaps& board_caps(void) {
    // First read after board_init has accepted the wiring.
    static const auto& panel = *diy_profile().panel;
    static const BoardCaps caps = {
        .name = "Custom ESP32",
        .width = panel.width,
        .height = panel.height,
        .round_panel = panel.round,
        .corner_px = usual_corner(panel.width, panel.height),
        .button_count = 0,
        .orient_turns = (uint8_t)(panel.turns == 1 ? 0 : panel.turns),
        .orient_auto  = ORIENT_AUTO_NONE,
        .has_pwr_button = true,
        .pwr_button_is_boot = true,
    };
    return caps;
}

}  // namespace CLAWD_BOARD
