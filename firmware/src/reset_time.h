#pragma once
#include <stddef.h>

// How the meters say when a window resets (`rt`). Pure, no Arduino or LVGL,
// so it runs in the native tests (test/test_reset_time); ui.cpp draws it.
//
//   countdown   "Resets in 4h 16m" (default)
//   time        "Resets at 4:40pm"; a day or more out, "Resets Thu 9:00pm"
//   both        "Resets 4h 16m (4:40pm)", "Resets 5d 8h (Thu 9:00pm)"
//
// The time is the app's `t`, or `lt` while the title clock is off (local
// wall-clock seconds), plus the minutes left, plus `so`/`wo` when a
// daylight-saving change comes first; `tf` is 12 or 24 hours. Without it every
// mode reads as the countdown.

enum ResetTimeMode {
    RESET_TIME_COUNTDOWN = 0,
    RESET_TIME_TIME      = 1,
    RESET_TIME_BOTH      = 2,
};

// A mode from the payload or NVS; anything unknown is the countdown.
ResetTimeMode reset_time_mode_clamp(int v);

// The clock to go on with when the app says it is `told` while the board shows
// `shown`. The app sends whole seconds, so every message puts the clock forward
// or back by up to one; back over a full minute it would read 2:09, 2:08, 2:09.
// So it waits for the app to catch up when it is a moment ahead, and takes
// anything else (another time zone, a clock set by hand) at once.
long clock_steady(long told, long shown);

// The line for a reset `mins` minutes after `epoch` (local wall-clock
// seconds; 0 = no clock), whose wall clock a daylight-saving change first
// moves by `shift` minutes, on a `clock_fmt`-hour clock. A negative `mins`
// (not started, unknown) writes `none`.
void reset_time_format(char* buf, size_t len, ResetTimeMode mode, int mins, long epoch, int shift,
                       int clock_fmt, const char* none);

// The drawn width of a string, in pixels.
typedef int (*ResetTimeWidth)(const char* s, void* ctx);

// Whether every line `mode` can draw in one form fits `max_w` on a
// `clock_fmt`-hour clock: under a day out, or a day or more out (`day`, with
// the weekday). The widest digits each position can hold, the widest weekday,
// morning and evening, so a line never changes form as its digits change. The
// countdown always fits.
bool reset_time_fits(ResetTimeMode mode, int clock_fmt, bool day, ResetTimeWidth width, void* ctx, int max_w);

// The width of the widest line `mode` draws in one form, measured the same
// way, the countdown's included ("Resets in 2Fh N#m" with the widest digits):
// what a label beside the line has to clear (ui.cpp, the Fable label).
int reset_time_widest(ResetTimeMode mode, int clock_fmt, bool day, ResetTimeWidth width, void* ctx);
// The mode a line of that form is drawn in: `mode` if it fits, else the clock
// alone (Both's time without its countdown), else the countdown.
ResetTimeMode reset_time_shown(ResetTimeMode mode, int clock_fmt, bool day, ResetTimeWidth width, void* ctx,
                               int max_w);
