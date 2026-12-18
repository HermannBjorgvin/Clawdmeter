#pragma once
// The screen as an RGB565 snapshot, for the serial `screenshot` command
// (main.cpp) and screenshots over Bluetooth (shot.cpp), so both send the
// same picture. It needs PSRAM: boards without it (the C6 ones, the Sunton
// CYDs) can't take one.
#include <stdint.h>

// Whether this board can take a snapshot at all.
bool screenshot_supported(void);

struct Screenshot {
    uint8_t* pixels;   // little-endian RGB565, rows top to bottom; NULL: failed
    uint16_t w, h;
    bool no_memory;    // failed for want of PSRAM rather than in LVGL
};

// Draw the shown screen into a new PSRAM buffer, which the caller frees with
// screenshot_free(). The update screen is drawn when it's up (it sits on the
// top layer, which a snapshot of the active screen leaves out). LVGL's task
// (the loop) only.
Screenshot screenshot_take(void);
void screenshot_free(Screenshot& s);
