#pragma once
#include <stdint.h>
#include "data.h"
#include "reset_time.h"
#include "voxel/world.h"

// What the meters of a round panel say (ui_round.cpp draws it): two rings and
// under the clock a column for each, or one in the middle. Pure: no LVGL and
// no Arduino, so test_round_facts runs it on the host.
//
// The rings, the clock and the minutes left are worked out as voxel.cpp tell()
// does for Voxel World, from the same payload: the two screens turn into one
// another, so they may not disagree on a percent or a minute.

enum RoundLook : uint8_t {
    ROUND_CLAUDE,
    ROUND_CODEX,                       // fills in the text colour, the pace line dim, no Fable
    ROUND_SPEND,                       // the money inside, its billing period around it
};

struct RoundColumn {
    const char* label;
    char    number[8];                 // "42%"; "": not known, a stroke stands in its place. Never a zero
    char    under[24];                 // "2h 5m left"; "": nothing
    uint8_t under_pace;                // the colour of that: 0 as the label, else 1 on pace, 2 ahead, 3 far ahead
};

struct RoundFacts {
    VgNow       rings;                 // used, pace, level, fable, none, stale, clock
    RoundLook   look;
    int         columns;               // 1 or 2
    RoundColumn column[2];
};

struct RoundSettings {
    bool          pace_marker;         // `pm`
    ResetTimeMode reset_time;          // `rt`
};

// d: the last numbers, since_ms old; null: there have been none yet. live: they
// still count as fresh.
void round_facts(const UsageData* d, uint32_t since_ms, bool live, const RoundSettings& s, RoundFacts* out);
