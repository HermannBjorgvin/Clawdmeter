#pragma once
#include <stdint.h>

// The first seconds of Voxel World on a board nobody has seen it on
// (VOXEL_UNTRIED). If it hangs there, the console is dead with it, and as the
// setting is kept it would hang again after every start. So a mark is kept
// before the world gets the panel, and goes once pictures have come for
// TRIAL_MS. A start that finds it switches the setting off. A power cut or a
// restart in those seconds looks the same and does so as well, once.
//
// Pure: what is kept, and where, is the caller's (voxel.cpp: NVS, which a pulled
// plug doesn't empty). Each of the two says whether it was kept.
class VoxelTrial {
public:
    static const uint32_t TRIAL_MS = 10000;
    struct Keep {
        bool (*setting)(bool on);
        bool (*mark)(bool there);
    };

    // At a start, on such a board only: without it all below does nothing.
    // What the setting is from now on, given what was kept.
    bool start(const Keep& k, bool on, bool marked);
    // Before the world gets the panel, and before each picture. False: the mark
    // can't be kept, and without it the panel had better stay with the meters.
    bool begins(void);
    // A picture has come, so long after the one before it.
    void picture(uint32_t ms);
    // The panel has gone back, or is dark: nothing can hang there now. True: that was written down.
    bool rests(void);

private:
    Keep keep = {};
    bool trying = false, there = false;
    uint32_t lasted = 0;
};
