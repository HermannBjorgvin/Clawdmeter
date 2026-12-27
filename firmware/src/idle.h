#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "display_sleep.h"

void idle_init(void);
void idle_tick(void);
// A sign of you from the computer (a prompt, an alert): wakes a panel the
// idle timeout put to sleep. Display sleep (below) stays dark through it.
void idle_note_activity(void);

// Display sleep (display_sleep.h), as the app set it (`ds`, `qs`/`qe`) and as
// the link stands. The quiet hours count down from the call.
void idle_set_sleep_mode(DisplaySleepMode mode);
void idle_set_quiet_hours(QuietHours q);
void idle_set_computer_linked(bool linked);
// The quiet hours are on and running: the panel is dark and the chimes
// stay silent.
bool idle_in_quiet_hours(void);
// With display sleep on the quiet hours: how many minutes from now they next
// begin and end. False when that is off or the app hasn't said.
bool idle_quiet_hours_next(int* begins_in_min, int* ends_in_min);

// Set the "awake" brightness target (0..255). idle owns display brightness
// (it fades between this and 0), so user brightness control routes through
// here. Applied immediately if the screen is currently fully awake; otherwise
// picked up by the next fade-in. See brightness.{h,cpp}.
void idle_set_awake_brightness(uint8_t level);

// Returns true if this press was consumed as a wake-up (caller MUST skip the
// button's normal action). Returns false when already awake — also notes the
// activity, so callers don't need a separate idle_note_activity() call.
bool idle_consume_wake_press(void);

// Touch should NOT count as activity (avoids accidental wakes from pets,
// sleeves, etc.). Callers use this to silently drop touch events while the
// panel is dark.
bool idle_is_asleep(void);
// How long ago somebody last touched the device or pressed a button.
uint32_t idle_input_ago_ms(void);
// The level idle last gave the panel (the awake level, or a step of a fade),
// dimmed as idle_dim says. A rotation's blank-and-ramp (rotation_transition.h)
// returns to this, so it never overrides idle.
uint8_t idle_panel_brightness(void);
// Show only this part of the brightness, 0 to 1 (1 = all of it), until told
// otherwise. Fades and turns end at the dimmed level too. Not in the middle of a
// turn: the panel is blank then.
void idle_dim(float part);
