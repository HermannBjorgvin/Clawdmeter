#pragma once
#include <stdint.h>

// Display sleep (`ds`): when the panel goes dark on its own. Pure rules, no
// Arduino, so they run in the native tests (test/test_display_sleep);
// idle.cpp applies them to the panel.
//
//   off            only the battery idle timeout (idle_cfg.h), as before
//   quiet hours    dark between two times of day, whatever the computer and
//                  its sessions are doing; the chimes stay silent too
//   with computer  dark once the BLE link to the computer has been down for
//                  a while, as when it is asleep, off or out of range, and
//                  awake again when the link is back. The link is all the
//                  device goes by: it can't see the computer sleeping
//
// While either keeps the panel dark, a touch or a button lights it for a
// moment (SLEEP_PEEK_MS). A firmware update's screen keeps it lit whatever
// the mode: its question has to be answered on the board, within seconds.

enum DisplaySleepMode {
    DISPLAY_SLEEP_OFF           = 0,
    DISPLAY_SLEEP_QUIET_HOURS   = 1,
    DISPLAY_SLEEP_WITH_COMPUTER = 2,
};

// A mode from the payload or NVS; anything unknown is off.
DisplaySleepMode display_sleep_mode_clamp(int v);

// The quiet hours as the app sends them: minutes until they next begin (`qs`)
// and next end (`qe`), each 1..QUIET_DAY_MIN. The device has no clock of its
// own, so it counts them down and repeats them every 24 hours until the app
// says otherwise. Zeroes mean the app hasn't said: never quiet.
#define QUIET_DAY_MIN 1440

struct QuietHours {
    int16_t begins_in_min;
    int16_t ends_in_min;
};

// `q` as parsed, or zeroes when either value is out of range.
QuietHours quiet_hours_clamp(int begins_in_min, int ends_in_min);

// Whether the quiet hours are running `elapsed_min` minutes after the app
// sent `q`.
bool quiet_hours_running(QuietHours q, uint32_t elapsed_min);
// And how many minutes from then they next begin and end. False: never quiet.
bool quiet_hours_next(QuietHours q, uint32_t elapsed_min, int* begins_in_min, int* ends_in_min);

struct DisplaySleepInputs {
    DisplaySleepMode mode;
    bool     idle_timeout_applies;  // on battery (or IDLE_SLEEP_WHEN_CHARGING)
    uint32_t idle_ms;               // since any sign of you: a touch, a press, a prompt, an alert
    uint32_t input_idle_ms;         // since a touch or a press on the device itself
    bool     quiet_hours;           // the quiet hours are running
    bool     computer_linked;       // the computer holds the BLE link
    uint32_t computer_gone_ms;      // how long the link has been down; unused while linked
    bool     update_on_screen;      // the firmware-update screen is up (ota_ui.h)
};

// Whether the panel should be dark.
bool display_sleep_wanted(const DisplaySleepInputs* in);
