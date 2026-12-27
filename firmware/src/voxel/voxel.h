#pragma once
#include <stdint.h>
#include "../data.h"
#include "../signals.h"
#include "../hal/board_caps.h"

// Voxel World (`vw`, off by default): instead of the meters, Clawd's own
// little world, drawn live out of blocks (world.h), with the same numbers on
// the glass. Only on boards whose BoardCaps::voxel_world says so. The meters
// stay the fallback: they come back for the pairing hint, a firmware update,
// Codex and spend-capped accounts, and whenever the memory for it isn't there.

VoxelSupport voxel_support(void);  // BoardCaps::voxel_world, for INFO; VOXEL_NONE in the images without it
bool voxel_supported(void);        // it can be shown here, seen running or not: this firmware can send it to the panel, too
void voxel_set(bool on);          // apply; saved only when it changes
bool voxel_get(void);
// The weather over his home (`wx`): 0 clear, 1 its own from date and hour, 2
// snow. 3 and 4 are kept for rain and mist; what a firmware doesn't know is 0.
#define VOXEL_WEATHERS 3
static inline int voxel_weather_clamp(int v) { return v >= 0 && v < VOXEL_WEATHERS ? v : 0; }
void voxel_weather_set(int v);    // like voxel_set
int  voxel_weather_get(void);
// The town his home has grown into, as the app counts it (`tn`, `wn`:
// world_town.h). Below 0 is "not known" and leaves the last one there was.
void voxel_town_set(int town, int wear);
void voxel_init(void);            // after clawd_prefs_init(): the saved setting

// loop(): draws one picture if the world has the panel. False: the meters do.
bool voxel_tick(void);
bool voxel_shown(void);

// While the setting is on, a tap goes from one to the other in one movement
// (world_change.c), and so does the setting itself. On the way there and back
// this has the panel, and the meters stand still behind it.
bool voxel_tap(void);              // a tap on the meters at rest. False: it isn't on, or can't be shown: whatever a tap does otherwise
bool voxel_can_swap(void);         // the setting is on, and nothing keeps the world off the glass right now
void voxel_swap(void);             // a button in place of a tap, on either of the two; nothing while the setting is off
bool voxel_dismiss(void);          // a button in place of a tap on an alert the world shows. False: it shows none
bool voxel_changing(void);
bool voxel_handed_over(void);      // the meters have the panel back and are as it left them: nothing to build again

void voxel_on_payload(const UsageData* d, const SignalsUpdate* sig);
// An alert on the way takes the place of the word at the foot; he is called once
// the world is there. Numbers wait for the end, and so does a turn (main.cpp).
void voxel_alert(const char* message);
void voxel_alert_clear(void);
const char* voxel_alert_text(void);   // the one going on, "" if none
bool voxel_take_dismissed(void);  // an alert ended on the device since the last call
void voxel_touch(bool down, int x);   // every loop while shown: a press ends an alert, or goes to the meters

void voxel_unpaired(void);         // the pairing was cleared: the hint has the panel until there is data again

bool voxel_screenshot(uint16_t* out);  // the picture as LVGL's would be (RGB565, native byte order)
bool voxel_command(const char* arg);   // the `voxel ...` serial command
