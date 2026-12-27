#pragma once
#include <stdint.h>

// Without a computer Voxel World lives on for a while with the last numbers,
// stepped back; then the pairing hint is more use to whoever looks at it. Once
// the while is over it stays over until the computer is back: the difference of
// two times starts again at 0 after 49.7 days, and with it would the world.
class LinkGrace {
public:
    static const uint32_t GRACE_MS = 5 * 60 * 1000;
    // Every round of the loop, or the end of the while goes by unseen.
    bool step(bool connected, uint32_t now_ms) {
        if (connected) {
            seen_ms = now_ms;
            within = true;
        } else if (now_ms - seen_ms >= GRACE_MS) within = false;
        return within;
    }

private:
    uint32_t seen_ms = 0;
    bool within = false;
};
