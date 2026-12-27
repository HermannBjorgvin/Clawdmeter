#pragma once
#include <stdint.h>

// A finger as main.cpp takes it. The touch chips now and then have no finger to
// tell of while there is one: a reading that failed, or came between two of
// theirs. Taken as they come one touch is several. So it is up only once it has
// been up for a while; down it is at once, and between two taps that somebody
// means there is more time than this.
#define FINGER_UP_MS 70

struct Finger {
    bool     down = false;
    uint16_t x = 0, y = 0;             // where it is, or was last
    uint32_t seen_ms = 0;

    bool reading(bool pressed, uint16_t px, uint16_t py, uint32_t now_ms) {
        if (pressed) {
            down = true;
            x = px;
            y = py;
            seen_ms = now_ms;
        } else if (down && now_ms - seen_ms >= FINGER_UP_MS) down = false;
        return down;
    }
};
