#include "board.h"
#include "../../build_info.h"
#include "../../hal/board_info_hal.h"
#include <Arduino.h>
#include <Preferences.h>

static diy::Profile profile;
static char revision[diy::WIRE_LEN + 1];

const diy::Profile& diy_profile(void) { return profile; }
const char* board_hal_rev(void) { return revision; }

static bool save(const char* text) {
    diy::Profile next{};
    if (!diy::decode(text, next)) return false;
    if (strcmp(text, revision) == 0) return true;  // keep Device page rotation on an update
    Preferences prefs;
    if (!prefs.begin("clawdmeter", false)) return false;
    const bool ok = prefs.putChar("rotation", (int8_t)next.rotation) == 1 &&
                    prefs.putString("spi_profile", text) == diy::WIRE_LEN;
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
static void wait_for_profile(void) {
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

extern "C" void board_init(void) {
    Preferences prefs;
    if (prefs.begin("clawdmeter", true)) {
        prefs.getString("spi_profile", revision, sizeof(revision));
        prefs.end();
    }
    if (!diy::decode(revision, profile)) {
        revision[0] = 0;
        wait_for_profile();
    }
    const uint8_t bl = profile.pins[diy::BACKLIGHT_PIN];
    if (bl != diy::NC) {
        pinMode(bl, OUTPUT);
        digitalWrite(bl, LOW);
    }
}
