#pragma once
#include "world_math.h"

// What time of day it is for the sun. It follows the date: in December it is
// gone at four in the afternoon, in June it stays until late in the evening.
// Not what an almanac says for any place, but short days, long days, and for a
// week in March and in September the hours all of the world's light was made
// for: up at 5:00, down at 20:24. They hold as well while nobody knows the date.
// Whatever asks how light it is, or where the sun and the moon are, asks for
// this hour (sun_now in world_day.c), and nothing but what is written for the clock's.
#define SUN_UP 5.0f
#define SUN_DOWN 20.4f
#define LAST_LIGHT 21.5f               // from here on
#define FIRST_LIGHT 4.6f               // until here it is as dark as it gets
#define TWILIGHT (LAST_LIGHT - SUN_DOWN)
#define DAWN (SUN_UP - FIRST_LIGHT)

// 1 at midwinter, -1 at midsummer, 0 in between and without a date. It moves
// on by the second, so no midnight is a step.
static inline float sun_season(uint32_t epoch) {
    const uint32_t year = 31556952u, midwinter = 1797811200u % year;       // 21 December 2026
    const float c = cosf((epoch % year + year - midwinter) % year * (6.2831853f / year)), week = .07f;
    return !epoch || fabsf(c) <= week ? 0 : (c > 0 ? c - week : c + week) / (1 - week);
}
static inline float sun_rises(float season) { return SUN_UP + (season > 0 ? 4.2f : 1.6f) * season; }        // 9:12, 3:24
static inline float sun_sets(float season) { return SUN_DOWN - (season > 0 ? 4.4f : 2.4f) * season; }       // 16:00, 22:48
// How much faster than the clock it goes at most: by day in winter, at night in summer.
static inline float sun_haste(float season) {
    const float day = (sun_sets(season) - sun_rises(season)) / (SUN_DOWN - SUN_UP);
    return season > 0 ? 1 / day : season < 0 ? (FIRST_LIGHT + 24 - LAST_LIGHT) / (sun_rises(season) - DAWN + 24 - sun_sets(season) - TWILIGHT) : 1;
}
// hour: the clock's, 0 to 24. Dusk and the end of dawn take as long as ever; the
// day and the depth of the night are what grows and shrinks.
static inline float sun_hour(float hour, float season) {
    if (season == 0) return hour;
    const float up = sun_rises(season), down = sun_sets(season), dark = down + TWILIGHT, light = up - DAWN;
    if (hour >= up && hour <= down) return SUN_UP + (hour - up) * (SUN_DOWN - SUN_UP) / (down - up);
    if (hour > down && hour < dark) return SUN_DOWN + (hour - down);
    if (hour < up && hour > light) return SUN_UP - (up - hour);
    const float into = (hour <= light ? hour + 24 : hour) - dark, v = LAST_LIGHT + into * (FIRST_LIGHT + 24 - LAST_LIGHT) / (light + 24 - dark);
    return v >= 24 ? v - 24 : v;
}
