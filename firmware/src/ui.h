#pragma once
#include "data.h"
#include "ble.h"
#include "reset_time.h"
#include "ui_text.h"

// The meters room: clock, the two usage cards, the status line, battery and
// the corner Clawd's seat. Rooms, transitions and attention sequencing belong
// to the director (clawd_director.h); ui only draws the meters.

void ui_init(void);
// Rebuild the meters, the corner mascot and the performer for a new panel
// size (display_geometry.h), replaying what they showed. Only between frames.
void ui_relayout(void);
void ui_update(const UsageData* data);
// Pace marker on the Pro/Max usage bars (`pm`, pace.h); redraws the last data.
void ui_set_pace_marker(bool on);
void ui_set_reset_time(ResetTimeMode mode);   // countdown, time or both on the reset lines
void ui_apply_theme(void);          // repaint everything in the live palette (theme_palette.h)
void ui_tick_anim(void);
void ui_update_ble_status(ble_state_t state, const char* name, const char* mac);
void ui_update_battery(int percent, bool charging, bool usb_power);  // percent < 0 = no battery

// True while the meters show live numbers (connected, data fresh) rather than
// the pairing hint or the stale-data idle view.
bool ui_meters_live(void);

// The followed computer's number beside the battery; 0 hides it.
void ui_set_host(int number);

// The pairing hint (shown while disconnected or pairing) is on screen.
bool ui_pair_hint_visible(void);
// It says how a hold is going or how it ended, not just how to pair.
bool ui_pair_hint_answering(void);

// Pairing is open: the hint says so until it closes, and a hold then stops it.
void ui_set_pairing_open(bool open);

// What it says about a hold (PairHint, ui_text.h).
void ui_set_pair_hint(PairHint hint);

// Attention message on the status line (scrolls when long); NULL clears it
// and the whimsical status line resumes.
void ui_set_alert_text(const char* message);

// The account on the device (`an`, "" for none) and whether it's the latest
// active one (`al`), from every payload. `announce` (a switch) names it on
// the status line for a few seconds, below an alert and the waiting/stale
// states; it also shows there every few verbs as a reminder.
void ui_set_account(const char* name, bool auto_mode, bool announce);
