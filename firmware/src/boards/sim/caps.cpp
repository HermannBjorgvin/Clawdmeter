#include <stdlib.h>

#include "../../hal/board_caps.h"
#include "board.h"

// SIM_NO_PWR=1 plays a board without a PWR button (LCD-4): the p key does
// nothing and the pairing hint offers the touch hold instead. SIM_MINIMAL=1
// plays a minimal-mode board. SIM_NO_TOUCH=1 plays a board without a
// touchscreen (BOOT dismisses an alert). SIM_CIRCLE=1 plays a round panel (the
// corners outside the circle are drawn as a grey bezel). SIM_BUTTONS=0|1|2 plays
// a board with no buttons / BOOT only / BOOT + secondary. SIM_MONO=1 plays a
// 1-bit panel (the window shows what it prints: black ink on white paper).
static BoardCaps make_caps(void) {
    BoardCaps caps = {
    .name = BOARD_NAME,
    .width = LCD_WIDTH,
    .height = LCD_HEIGHT,
    .round_panel = false,    // SIM_CIRCLE=1 below
    .button_count = 2,      // B and N keys stand in for BOOT + GPIO18
    .orient_turns = 0,       // SIM_TURNS=<mask> below
    .orient_auto  = ORIENT_AUTO_NONE,
    .has_battery = true,    // fake battery, adjustable with -/=
    .has_imu = false,
    .minimal_ui   = false,   // full animated UI; true for e-ink / slow panels
    .has_pwr_button = true,  // the p key
    .has_touch = true,       // the mouse
    .mono_panel = false,     // SIM_MONO=1 below
    };
    const char* no_pwr = getenv("SIM_NO_PWR");
    if (no_pwr && *no_pwr && *no_pwr != '0') caps.has_pwr_button = false;
    const char* no_touch = getenv("SIM_NO_TOUCH");
    if (no_touch && *no_touch && *no_touch != '0') caps.has_touch = false;
    const char* minimal = getenv("SIM_MINIMAL");
    if (minimal && *minimal && *minimal != '0') caps.minimal_ui = true;
    const char* buttons = getenv("SIM_BUTTONS");
    if (buttons && (*buttons >= '0' && *buttons <= '2')) caps.button_count = (uint8_t)(*buttons - '0');
    const char* circle = getenv("SIM_CIRCLE");
    if (circle && *circle && *circle != '0') caps.round_panel = true;
    // SIM_TURNS=<mask> plays a board that turns its picture: bit n = turn n
    // (15 = all four, 3 = the CYD 2.8R's portrait + landscape). Fixed only:
    // the sim has no motion sensor. `rotation N` on serial (or SIM_CMDS)
    // turns it live, the window following the new size.
    const char* turns = getenv("SIM_TURNS");
    if (turns && *turns) caps.orient_turns = (uint8_t)(strtoul(turns, NULL, 0) & 0x0F);
    const char* mono = getenv("SIM_MONO");
    if (mono && *mono && *mono != '0') caps.mono_panel = true;
    return caps;
}

const BoardCaps& board_caps(void) {
    static const BoardCaps caps = make_caps();
    return caps;
}
