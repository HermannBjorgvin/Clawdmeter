#pragma once

// Device settings from the app, kept in NVS so they apply from boot, before
// the app connects. The app sends them in every data payload.
//   liveliness       `lv`  1 No-nonsense .. 5 All-nonsense (clawd_policy.h)
//   attention anim   `aa`  seconds he points and waves for an alert; 0 = off
//   pace marker      `pm`  1 = pace marker on the usage bars (pace.h)
//   reset time       `rt`  countdown, time or both on the reset lines (reset_time.h)
//   screensaver      `ss`  minutes of quiet before Clawd's face comes up, 0 = never
//   tap face         `pk`  0 = a tap on the meters doesn't raise the face
//   display sleep    `ds`  when the panel goes dark on its own (display_sleep.h)
//   button actions   `k1` / `k2` / `k3`  what the primary, secondary and PWR
//                    buttons do (button_action.h)
//   palette          `th`  the UI colours (theme_palette.h)
//   Fable colour     `fc`  the Fable overlay in the weekly bar (fable.h)
//   rotation         `ro`  -1 = auto (BoardCaps::orient_auto), 0..3 = fixed quarter
//                    turns CW (BoardCaps::orient_turns); loaded by rotation_init()
#include <stdint.h>
#include "theme_palette.h"
#include "display_sleep.h"
#include "reset_time.h"

void theme_prefs_load(void);          // before ui_init(): the saved palette, so the UI is built in it
void clawd_prefs_init(void);          // after director_init(): load and apply the saved values
void liveliness_set(int level);       // apply; saved only when it changes
int  liveliness_get(void);
void attn_anim_set(int seconds);      // apply; saved only when it changes
int  attn_anim_get(void);
void pace_marker_set(bool on);      // apply; saved only when it changes
bool pace_marker_get(void);
void reset_time_set(ResetTimeMode mode);   // apply; saved only when it changes
ResetTimeMode reset_time_get(void);
void screensaver_set(int minutes);  // apply; saved only when it changes
int  screensaver_get(void);
void tap_face_set(bool on);         // apply; saved only when it changes
bool tap_face_get(void);
void display_sleep_set(DisplaySleepMode mode);  // apply; saved only when it changes
DisplaySleepMode display_sleep_get(void);
enum ButtonSlot { BTN_SLOT_PRIMARY, BTN_SLOT_SECONDARY, BTN_SLOT_PWR, BTN_SLOT_COUNT };
void    button_action_set(ButtonSlot slot, int32_t action);   // apply; saved only when it changes
int32_t button_action_get(ButtonSlot slot);
void theme_set(const uint32_t p[TH_COUNT]);   // repaint live; saved only when it changes
void fable_color_set(uint32_t rgb);           // repaint live; saved only when it changes

// Display rotation (`ro`). -1 = auto (BoardCaps::orient_auto: the IMU, or a
// button), 0..3 = fixed quarter turns clockwise from upright, only those in
// BoardCaps::orient_turns. Boards that rotate read display_rotation_quadrant()
// instead of imu_hal_rotation_quadrant(), and their flush and touch paths go
// through rotation_transition.h, so picture, touch and the LVGL size agree.
#define ROTATION_AUTO (-1)
void    rotation_init(void);                 // setup(), before the display: NVS or the board's default
bool    rotation_set(int8_t ro);             // false (and unchanged) if this board can't show it;
                                             // saved only when it changes; applied live
int8_t  rotation_get(void);
uint8_t display_rotation_quadrant(void);     // 0..3, the board's quadrant: the IMU's on auto,
                                             // else imu_hal_fixed_quadrant(ro)
uint8_t display_turn_of_quadrant(uint8_t q); // the turn from upright a quadrant shows
