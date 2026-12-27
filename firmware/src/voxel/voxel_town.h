#pragma once
#include <stdint.h>
#include "world_town.h"

// The last town the app told of, kept through a restart. Pure (native tests):
// voxel.cpp brings the storage and the clock. The app says it with every write
// it sends, many times an hour, and flash wears out, so it is written when
// there is something to see in it, and otherwise once an hour at most: what a
// power cut can cost is an hour of building, and the next write brings it back.
#define TOWN_KEEP_EVERY_MS 3600000u
#define TOWN_UNKNOWN 0xFFFFFFFFu       // nobody has ever told: the 17th century, in good order

struct TownKeeper {
    int  town = 0, wear = 0;           // what is shown: the app's, or somebody's on the console
    int  most = 0;                     // and the furthest it has ever been: after long neglect the app's falls back
    bool trying = false;

    // At start, with what was kept. Anything that isn't a town is none.
    void begin(uint32_t was, uint32_t was_most, uint32_t now_ms) {
        const bool valid = (was & 0xFFFF) <= TOWN_LAST && (was >> 16) <= WEAR_LAST;
        kept = valid ? was : TOWN_UNKNOWN;
        told = valid ? was : 0;
        greatest = 0;
        reaches(valid && was_most <= TOWN_LAST ? was_most : 0);
        reaches(told & 0xFFFF);
        kept_ms = now_ms;
        follow();
    }
    // The app has told: below 0 is "not known", and leaves what there is.
    // True: keep packed() and kept_most() now.
    bool tell(int t, int w, uint32_t now_ms) {
        if (t < 0) return false;
        if (w < 0) w = (int)(told >> 16);
        told = (uint32_t)town_clamp(t) | (uint32_t)wear_clamp(w) << 16;
        reaches(told & 0xFFFF);
        if (!trying) follow();
        if (told == kept) return false;
        const bool seen = kept == TOWN_UNKNOWN || (told & 0xFFFF) / TOWN_AGE != (kept & 0xFFFF) / TOWN_AGE || !(told >> 16) != !(kept >> 16);
        if (!seen && now_ms - kept_ms < TOWN_KEEP_EVERY_MS) return false;
        kept = told;
        kept_ms = now_ms;
        return true;
    }
    uint32_t packed() const { return kept; }
    uint32_t kept_most() const { return greatest; }
    // `voxel town <0..5999> [<wear>]`: never kept, and the app's waits behind it.
    void attempt(int t, int w) { trying = true; town = most = town_clamp(t); wear = wear_clamp(w); }
    // `voxel town auto`
    void follow() { trying = false; town = (int)(told & 0xFFFF); wear = (int)(told >> 16); most = (int)greatest; }

private:
    void reaches(uint32_t t) { if (t > greatest) greatest = t; }
    uint32_t told = 0, kept = TOWN_UNKNOWN, kept_ms = 0, greatest = 0;
};
