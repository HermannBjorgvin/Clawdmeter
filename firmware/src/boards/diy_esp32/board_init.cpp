#include "board.h"
#include "../../build_info.h"
#include "../../hal/board_info_hal.h"
#include <Arduino.h>
#include <Preferences.h>

namespace CLAWD_BOARD {

static diy::Profile profile;
static bool waiting_for_profile;
static char revision[diy::MAX_WIRE_LEN + 1];

const diy::Profile& diy_profile(void) { return profile; }
const char* board_hal_rev(void) { return waiting_for_profile ? "" : revision; }

static bool save(const char* text) {
    diy::Profile next{};
    if (!diy::decode(controller, text, next)) return false;
    // Preserve a working profile's live rotation on update. A profile whose
    // driver failed to start must not cause an endless configure/restart loop.
    if (strcmp(text, revision) == 0) return !waiting_for_profile;
    Preferences prefs;
    if (!prefs.begin("clawdmeter", false)) return false;
    const bool ok = prefs.putChar("rotation", (int8_t)next.rotation) == 1 &&
                    prefs.putString("spi_profile", text) == strlen(text);
    prefs.end();
    return ok;
}

bool board_serial_command(const char* command) {
    if (strncmp(command, "profile ", 8) != 0) return false;
    const bool ok = save(command + 8);
    Serial.printf("{\"profile\":%s}\n", ok ? "true" : "false");
    Serial.flush();
    if (ok) ESP.restart();
    return true;
}

// A fresh or damaged profile must leave every display pin alone. The flasher
// can always identify and configure this board over USB, even with no screen.
[[noreturn]] void diy_wait_for_profile(void) {
    waiting_for_profile = true;
    char line[48];
    size_t n = 0;
    for (;;) {
        if (!Serial.available()) { delay(5); continue; }
        int ch = Serial.read();
        if (ch == '\n' || ch == '\r') {
            if (n < sizeof(line)) {
                line[n] = 0;
                if (strcmp(line, "info") == 0)
                    Serial.printf("{\"env\":\"%s\",\"ver\":\"%s\",\"rev\":\"\",\"link\":\"setup\"}\n",
                                  CLAWD_ENV, CLAWD_VERSION);
                else board_serial_command(line);
            }
            n = 0;
        } else if (ch <= 0) n = sizeof(line);
        else if (n < sizeof(line)) line[n++] = (char)ch;
    }
}

void board_init(void) {
    Preferences prefs;
    if (prefs.begin("clawdmeter", true)) {
        prefs.getString("spi_profile", revision, sizeof(revision));
        prefs.end();
    }
    if (!diy::decode(controller, revision, profile)) {
        revision[0] = 0;
        diy_wait_for_profile();
    }
    const uint8_t bl = profile.backlight();
    if (bl != diy::NC) {
        pinMode(bl, OUTPUT);
        digitalWrite(bl, LOW);
    }
}

}  // namespace CLAWD_BOARD
