#pragma once
// The account's name on the status line (`an`, `al`; ui.cpp draws it): when
// it shows and how it fits. It takes the line for a moment after a switch
// and, as a reminder, in place of every third verb the line shows. Pure: no
// LVGL, no Arduino, so the rules are tested natively (test_account_line).
#include <stddef.h>
#include <stdint.h>

static const uint32_t ACCOUNT_SHOW_MS = 3000;   // one moment
static const uint8_t  ACCOUNT_EVERY_VERBS = 3;  // the reminder takes every third verb's place

// The moments the name shows. Zero-initialised: no moment yet, so nothing
// shows at boot before the first switch or reminder.
struct AccountMoments {
    bool     on;     // a moment is running
    uint32_t at_ms;  // when it started
    uint8_t  verbs;  // verbs shown since the name last showed
};

// A moment starts at now_ms (a switch, or the reminder).
void account_moment_start(AccountMoments* m, uint32_t now_ms);

// Whether a moment is running at now_ms. It ends once ACCOUNT_SHOW_MS has
// passed, so the clock wrapping round never brings it back.
bool account_moment_on(AccountMoments* m, uint32_t now_ms);

// The status line turned to its next verb. `shows`: the line shows it, so
// the name could take its place (there is one, and the board is connected
// with live numbers, past its "Connected" moment). Every
// ACCOUNT_EVERY_VERBS-th verb shown is the reminder instead: a moment
// starts and this returns true. A verb that doesn't show, or turns during a
// moment, isn't counted.
bool account_verb_turn(AccountMoments* m, uint32_t now_ms, bool shows);

// Where the verb clock starts after a reminder at now_ms, so the next verb
// turns when the moment ends rather than flashing in for the rest of the
// verb's slot (verbs every verb_ms). now_ms when they turn faster.
uint32_t account_verb_start(uint32_t now_ms, uint32_t verb_ms);

// The width of a status-line text, in pixels.
typedef int32_t (*AccountTextWidth)(const char* text, void* ctx);

// What follows "<glyph> " on the status line for `name` (at most 24 bytes):
// "Auto: <name>" for the app's own pick (`auto_mode`), else the name. Too
// wide for `max_w` (measured after `glyph` and a space), the name keeps its
// end after an ellipsis ("~/.claude-work" and "~/.claude-home" differ
// there). "Auto: " is left out where it would leave fewer than six
// characters of the name. "" for no name.
void account_fit(char* out, size_t cap, const char* name, bool auto_mode, const char* glyph, int32_t max_w,
                 AccountTextWidth width, void* ctx);
