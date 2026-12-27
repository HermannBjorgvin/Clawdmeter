#pragma once
#include <stdint.h>

// Voxel World on a board. The numbers are what INFO reports as `vw`
// (docs/protocol.md): never renumber them.
enum VoxelSupport : uint8_t {
    VOXEL_NONE    = 0,   // it can't
    VOXEL_SEEN    = 1,   // somebody has seen it run on this board: the app offers it
    VOXEL_UNTRIED = 2,   // it should run, but nobody has looked: the app doesn't offer
                         // it, and only `voxel 1` on the serial console turns it on,
                         // once the firmware can send it to the panel
};

// Runtime board description consumed by board-agnostic code (UI, main loop).
// Each board provides a single BoardCaps instance via board_caps().
//
// Compile-time-only facts (pin numbers, library choice) belong in
// boards/<name>/board.h and never leak into shared code. Anything the UI or
// main loop needs at runtime — display size, optional-feature presence —
// goes here so shared code stays free of #ifdef BOARD_*.
struct BoardCaps {
    const char* name;        // human-readable, e.g. "Waveshare AMOLED 2.16"

    int16_t width;           // display width in pixels, upright (turn 0)
    int16_t height;          // display height in pixels, upright (turn 0).
                             // The size LVGL draws at right now is
                             // display_geometry() (display_geometry.h): a
                             // quarter turn on a non-square panel swaps them.
    bool    round_panel;     // the visible panel is a circle inscribed in
                             // width x height (round AMOLEDs); the meters
                             // keep inside it (layout.h)
    int16_t corner_px;       // radius of the lit area's rounded corners, in
                             // pixels, 0 = square. The voxel world keeps its
                             // bars and words out of them (voxel/world_glass.c).
                             // Not for a round_panel.

    uint8_t button_count;    // 0 = no primary/secondary: the PWR-role key is the
                             // only button (or there is none); 1 = primary
                             // (BOOT) only; 2 = primary + secondary
    uint8_t orient_turns;    // ORIENT_TURN_BIT(n) for each fixed orientation
                             // the board can show: n clockwise quarter turns
                             // from upright (`ro` n). 0 = it never turns.
    uint8_t orient_auto;     // what turns it on `ro` -1 (OrientAuto): nothing,
                             // a motion sensor, or a button
    bool    has_battery;     // AXP2101 battery measurement is meaningful
    bool    has_imu;         // QMI8658 (or compatible) is populated
    bool    minimal_ui;      // minimal mode: meters + a still corner Clawd,
                             // nothing else animates (e-ink, slow panels).
                             // Shared code reads it through minimal_mode().
    bool    has_pwr_button;  // a PWR-role button reaches the firmware (AXP PKEY,
                             // expander pin or GPIO): brightness and
                             // hold-to-pair. Without one (LCD-4: KEY/PWR is a
                             // hardware reset) a 5 s touch hold on the pairing
                             // hint clears the bonds instead (pair_hold.h).
    bool    has_touch;       // a touchscreen. Without one BOOT (the only
                             // button when button_count is 0) dismisses an
                             // active alert before it does anything else
                             // (director_button).
    bool    mono_panel;      // a 1-bit panel (e-paper) that prints by the
                             // hal/mono_panel.h rule (luminance >= 64 is ink).
                             // It keeps the default palette and ignores `th`
                             // (clawd_prefs.cpp); the meters outline the bars,
                             // invert the pills and don't dim stale data,
                             // leaving "Stale" in the status line (ui.cpp).
                             // Set with minimal_ui.
    bool    pwr_button_is_boot; // PWR-role key is labelled BOOT on the board
    bool    rgb_panel;       // an RGB parallel panel refreshed from a PSRAM
                             // frame buffer through SRAM bounce buffers,
                             // which an interrupt refills; that interrupt
                             // can't run while flash is written. Such boards
                             // take firmware over USB only for now (ota.cpp).
    bool    legacy_gap_no_ppcp; // 2.9.x left the preferred connection parameters
                             // out of the GAP service. Still left out, so a
                             // paired host's cached handles stay valid (ble.cpp).
    bool    ble_power_save;  // request idle radio latency and lower TX power
    VoxelSupport voxel_world; // whether it can draw the voxel world (voxel/voxel.h):
                             // it needs an S3 with 8 MB of PSRAM, no minimal_ui, a
                             // size voxel/world_layouts.c has and a panel
                             // display_hal_stream() can stream to. Without the last
                             // one nothing turns it on (voxel_supported()).
    uint16_t loop_ms;        // the main loop's delay in ms; 0 = the 5 ms default
};

inline uint16_t board_loop_ms(const BoardCaps& c) { return c.loop_ms ? c.loop_ms : 5; }

// The source behind Auto (`ro` -1), shown by the app so it never implies a
// sensor a board doesn't have.
enum OrientAuto : uint8_t {
    ORIENT_AUTO_NONE   = 0,   // no Auto: fixed orientations only
    ORIENT_AUTO_IMU    = 1,   // the accelerometer follows the board
    ORIENT_AUTO_BUTTON = 2,   // a button turns it a quarter turn per press
};
#define ORIENT_TURN_BIT(n) ((uint8_t)(1u << ((n) & 3)))

const BoardCaps& board_caps(void);
