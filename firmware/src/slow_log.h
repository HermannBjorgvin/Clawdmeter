#pragma once
#include <stdint.h>

// What kept loop() busy when it took too long: the last rounds over SLOW_US,
// with what each spent on what. For the `slow` serial command, so that "it was
// slow just now" can be read afterwards. No Arduino in here: the caller brings
// the time and the memory.
#define SLOW_US     80000
#define SLOW_ROUNDS 16

enum SlowPart : uint8_t { SLOW_DRAW, SLOW_TOUCH, SLOW_BLE, SLOW_POWER, SLOW_IMU, SLOW_SOUND, SLOW_DISPLAY, SLOW_REST, SLOW_PARTS };
extern const char* const SLOW_NAMES[SLOW_PARTS];

struct SlowRound {
    uint32_t at_ms;                    // when it ended
    uint32_t us;                       // all of it
    uint16_t part[SLOW_PARTS];         // in units of 64 us, up to 4 s
    uint8_t  what;                     // the caller's: what was on the glass
};
struct SlowLog {
    uint32_t  count;                   // ever; the last of them are kept
    SlowRound round[SLOW_ROUNDS];
};

struct SlowClock {
    SlowLog* log = nullptr;            // null: nothing is kept
    uint32_t begun = 0, last = 0, inside = 0;
    uint32_t us[SLOW_PARTS] = {};

    void begin(uint32_t now_us);
    void done(SlowPart p, uint32_t now_us);            // everything since the last one was p
    void within(SlowPart p, uint32_t took_us);         // so much of what is under way was p
    void end(uint32_t now_us, uint32_t now_ms, uint8_t what);
};
// The i-th of those that are kept, the oldest first. Null: there are no more.
const SlowRound* slow_round(const SlowLog* log, int i);
