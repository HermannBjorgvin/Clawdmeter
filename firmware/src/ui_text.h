#pragma once

// Copy on the meters whose width decides the layout: ui.cpp draws these
// strings and layout.cpp sizes the screen for the widest of them, so a
// rewording here is checked by test_layout on every panel size.

// What the pairing hint shows: how to pair, or how a hold is going.
enum PairHint {
    PAIR_HINT_NORMAL,    // how to pair on this board
    PAIR_HINT_HOLDING,   // a hold is running
    PAIR_HINT_RELEASE,   // the button has been held long enough: letting go opens or stops pairing
    PAIR_HINT_READY,     // another computer can pair, until pairing closes; covers the meters
    PAIR_HINT_FULL,      // no place left (reverts by itself)
    PAIR_HINT_EARLY,     // the button was let go too early, nothing changed (reverts too)
    PAIR_HINT_LATE,      // the button was held too long, nothing changed (reverts too)
    PAIR_HINT_COUNT
};

// Pairing hint: heading, two steps, and a note line, per board kind / state
// (pair_text).
static const char* const PAIR_TEXT_PWR[3]     = { "To pair", "hold the power button", "for 3 seconds, then release" };
static const char* const PAIR_TEXT_BOOT[3]    = { "To pair", "hold the BOOT button", "for 3 seconds, then release" };
static const char* const PAIR_TEXT_TOUCH[3]   = { "To pair", "touch and hold here", "for 5 seconds" };
static const char* const PAIR_TEXT_RELEASE[3]      = { "Release now", "to start pairing", "" };
static const char* const PAIR_TEXT_RELEASE_STOP[3] = { "Release now", "to stop pairing", "" };
static const char* const PAIR_TEXT_READY[3]   = { "Ready to pair", "choose Clawdmeter", "on your computer" };
static const char* const PAIR_TEXT_FULL[3]    = { "3 of 3 paired", "clear them in the app", "over USB" };
static const char* const PAIR_NOTE_HOLDING    = "keep holding...";
static const char* const PAIR_NOTE_EARLY      = "released too early";
static const char* const PAIR_NOTE_LATE       = "held too long";

struct PairText {
    const char* const* lines;   // heading, two steps
    const char*        note;
};

// `pwr`: the board has a PWR-role button; `boot`: it is labelled BOOT; `open`:
// pairing is open, so a hold stops it. During a hold and after one that missed,
// what was on screen stays up beside the note.
inline PairText pair_text(PairHint hint, bool pwr, bool boot, bool open) {
    const char* const* how = !pwr ? PAIR_TEXT_TOUCH : boot ? PAIR_TEXT_BOOT : PAIR_TEXT_PWR;
    const char* const* before = open ? PAIR_TEXT_READY : how;
    switch (hint) {
    case PAIR_HINT_HOLDING: return { before, PAIR_NOTE_HOLDING };
    case PAIR_HINT_RELEASE: return { open ? PAIR_TEXT_RELEASE_STOP : PAIR_TEXT_RELEASE, "" };
    case PAIR_HINT_READY:   return { PAIR_TEXT_READY, "" };
    case PAIR_HINT_FULL:    return { PAIR_TEXT_FULL, "" };
    case PAIR_HINT_EARLY:   return { before, PAIR_NOTE_EARLY };
    case PAIR_HINT_LATE:    return { before, PAIR_NOTE_LATE };
    default:                return { how, "" };
    }
}

// Card pills: session, weekly, then the spend-capped account's spending and
// period, then a Codex account's main meter. The short set is for panels
// too narrow for the long one.
static const char* const PILL_TEXT[5]       = { "Session", "Weekly", "Spending", "Period", "Codex" };
static const char* const PILL_TEXT_SHORT[5] = { "5h", "7d", "Spend", "Period", "Codex" };

// Widest text a card's reset line shows: the weekly window's last day, the
// spend-capped account's caption, and its period line (its widest pace word and date).
static const char* const RESET_TEXT_WIDEST[] = { "Resets in 23h 59m", "Resets in 6d 23h", "of spending limit" };
// Codex Resets card (layout.cpp fit_resets). The title steps down to fit
// beside the count pill; chips hold a date ("Sep 30") or "+N more", sized
// for these widest ones (a two-digit N that doesn't fit drops " more"); the
// line in the first chip row's place steps down to the first that fits.
static const char* const RESETS_TITLE[]    = { "Resets expire", "Resets", "" };
#define RESETS_COUNT_WIDEST  "99"
static const char* const RESETS_CHIP_WIDEST[] = { "May 31", "Sep 30", "Nov 30", "Dec 31", "+9 more" };
static const char* const RESETS_EMPTY[]    = { "No resets available", "None available", "None" };
static const char* const RESETS_UNDATED[]  = { "Expiry dates unknown", "Dates unknown", "---" };
#define PERIOD_TEXT_WIDEST "Under pace - Resets May 30"
#define PERIOD_TEXT_SHORT_WIDEST "Resets May 30"   // where no size fits the pace word too
// Fable's number at the right end of the weekly reset line, after a dot in
// the strip's colour (layout.cpp layout_fable_fits). `wf` runs 0-999, so the
// layout sizes it for three digits.
#define FABLE_LABEL "%d%%"

// Status-line words every panel must fit (the whimsical verbs are skipped
// when they don't): "<spinner> <word>…".
static const char* const STATUS_TEXT_REQUIRED[] = {
    "\xE2\x9C\xBB Connected\xE2\x80\xA6", "\xE2\x9C\xBB Listening\xE2\x80\xA6",
    "\xE2\x9C\xBB Waiting\xE2\x80\xA6",   "\xE2\x9C\xBB No data\xE2\x80\xA6",
};
