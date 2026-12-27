#pragma once

// Copy on the meters whose width decides the layout: ui.cpp draws these
// strings and layout.cpp sizes the screen for the widest of them, so a
// rewording here is checked by test_layout on every panel size.

// Pairing hint: heading, two steps, and a note line, per board kind / state
// (ui.cpp apply_pair_text).
static const char* const PAIR_TEXT_PWR[3]     = { "To pair", "hold the power button", "for 3 seconds, then release" };
static const char* const PAIR_TEXT_BOOT[3]    = { "To pair", "hold the BOOT button", "for 3 seconds, then release" };
static const char* const PAIR_TEXT_TOUCH[3]   = { "To pair", "touch and hold here", "for 5 seconds" };
static const char* const PAIR_TEXT_CLEARED[3] = { "Ready to pair", "choose Clawdmeter", "on your computer" };
static const char* const PAIR_TEXT_HOLDING    = "keep holding...";

// Card pills: session, weekly, then the spend-capped account's spending and
// period, then a Codex account's main meter. The short set is for panels
// too narrow for the long one.
static const char* const PILL_TEXT[5]       = { "Session", "Weekly", "Spending", "Period", "Codex" };
static const char* const PILL_TEXT_SHORT[5] = { "5h", "7d", "Spend", "Period", "Codex" };

// A round panel's columns (round_facts.cpp): the session, the week, a
// spend-capped account's money and period, a Codex account's main meter and
// its reset credits. "Week" travels whole into Voxel World's "Week 57%".
static const char* const ROUND_TEXT[6] = { "Session", "Week", "Spend", "Period", "Codex", "Resets" };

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
