#include "../../hal/board_info_hal.h"
#include "board.h"
#include "board_rev.h"
#include "io_expander.h"
#include <Arduino.h>
#include <Wire.h>

namespace CLAWD_BOARD {

// AMOLED-1.8 also needs the XCA9554 IO expander up first — the display
// and touch controllers stay in reset until EXIO0..1 go HIGH.

static BoardRev g_rev = REV_SH8601_FT3168;

BoardRev board_rev(void) { return g_rev; }

static bool i2c_present(uint8_t addr) {
    Wire.beginTransmission(addr);
    return Wire.endTransmission() == 0;
}

void board_init(void) {
    Wire.begin(IIC_SDA, IIC_SCL);
    io_expander_init();
    delay(10);  // let the touch controller exit reset before probing

    // Detect the panel revision by which touch controller answers. CST816
    // (0x15) ships on the CO5300 panel; FT3168 (0x38) on the original SH8601.
    if (i2c_present(CST816_ADDR)) {
        g_rev = REV_CO5300_CST816;
        Serial.println("Board revision: CO5300 + CST816");
    } else {
        g_rev = REV_SH8601_FT3168;
        Serial.println("Board revision: SH8601 + FT3168");
    }
}

// Optional HAL hook (hal/board_info_hal.h): reported by the `info` command so
// the desktop flasher can tell the two panel revisions apart.
const char* board_hal_rev(void) {
    return g_rev == REV_CO5300_CST816 ? "co5300_cst816" : "sh8601_ft3168";
}

}  // namespace CLAWD_BOARD
