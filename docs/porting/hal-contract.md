# HAL contract

Each board implements the interfaces in `firmware/src/hal/`. Shared code
uses these interfaces for hardware access. Initialization order, bounded
I2C work, and edge-triggered input are part of the contract.

## Preset dispatch

`firmware/src/board_registry.cpp` binds the functions in `HAL_METHODS`
for each preset in the family. Include the public headers outside
`namespace CLAWD_BOARD` and implement the functions inside it. Use
ordinary C++ linkage for the preset's `board_init()`. Only the shared
dispatcher exports the entry point called by `main.cpp`.

Keep constructors that touch pins, start buses or allocate buffers out
of global scope. Initialize only after preset selection. A missing required
hook breaks the entire family build. For an absent peripheral implement
a safe stub and declare the capability accurately.

## `board_caps.h`

Runtime description of the board. Provided by your `caps.cpp` as a
single `const BoardCaps` instance returned from `board_caps()`. The UI
queries this at startup and gates optional features (battery indicator,
secondary-button HID mapping) by what's true here. Keep the struct in
sync with the compile-time `BOARD_HAS_*` flags in `board.h`.

## `display_hal.h`

| Function                    | Responsibility |
|-----------------------------|----------------|
| `display_hal_init`          | Construct the display bus and driver (QSPI, SPI, or RGB). Must run AFTER `board_init()` so any IO expander has released the LCD reset line. |
| `display_hal_begin`         | `gfx->begin()`, clear screen, set default brightness. Allocate any rotation buffers needed by `display_hal_draw_bitmap`. |
| `display_hal_set_brightness`| Pass-through to the driver. Driver-defined scale (typically 0..255). |
| `display_hal_draw_bitmap`   | Push a w×h RGB565 strip at (x, y). If the panel can't rotate natively, apply CPU rotation here before pushing, by `rotation_transition_shown()` (`rotation_transition.h`): the orientation the panel shows, which only `display_hal_tick` changes. Read it here and in touch, never the IMU directly, or `ro` is ignored and strips can land in a half-switched frame. **Must complete inside LVGL's render budget** (a few ms at typical strip sizes). |
| `display_hal_tick`          | Per-loop housekeeping. Rotating boards call `rotation_transition_tick(display_rotation_quadrant(), apply)` here: it blanks, switches (`apply`, or nullptr for CPU rotation), redraws and ramps the brightness back. `display_rotation_quadrant()` (`clawd_prefs.h`) is the IMU's quadrant on auto, else the app's fixed `ro`. No-op on boards without rotation. When the turn's size differs (an odd turn on a non-square panel), the transition calls `display_geometry_apply_turn()`: LVGL's resolution changes and the UI, face, mascot and performer are rebuilt at the new size while the panel is dark (`ui_relayout`, `director_relayout`). The driver's own rotation (`setRotation`) must therefore change its addressable width and height too; never reboot to apply one. |
| `display_hal_round_area`    | LVGL invalidate-area hook. Most QSPI AMOLED drivers expect even-aligned flush regions; apply `& ~1` / `| 1` to coordinates. |

## `touch_hal.h`

| Function          | Responsibility |
|-------------------|----------------|
| `touch_hal_init`  | Initialize the controller and configure interrupts or polling. Configure axis swap / mirror so coordinates returned in `touch_hal_read` match the panel's pixel coordinates after any rotation. Boards that turn map native coordinates with `orient_map_touch(rotation_transition_shown(), …)` (`orientation.h`), so touch and picture always agree. |
| `touch_hal_read`  | Return the latest sample. **Hard requirement: complete in well under 5 ms** — LVGL polls this every screen refresh and any I2C burst longer than a screen tick will visibly stutter. |

Follow the project dependency policy when choosing a driver. The
AMOLED-1.8 port includes a small I2C reader as an implementation reference.

## `input_hal.h`

| Function          | Responsibility |
|-------------------|----------------|
| `input_hal_init`  | `pinMode()` for the physical button GPIOs. |
| `input_hal_is_held` | Return true while the button is held. Active-low pull-up GPIOs are typical. Boards lacking a secondary button must return `false` for `INPUT_BTN_SECONDARY`. |

PWR belongs to `power_hal`, whether its input comes from a PMU, IO
expander, or GPIO. The LCD-4 hardware reset key is not a software PWR input.

## `power_hal.h`

| Function                | Responsibility |
|-------------------------|----------------|
| `power_hal_init`        | Bring up the PMU (if any). Configure battery measurement. Subscribe to the PWR button source (PMU IRQ or IO expander polling). |
| `power_hal_tick`        | Refresh battery % and charging state at sensible intervals (the reference ports use 2s / 500 ms). Poll the PWR button if it's not interrupt-driven. |
| `power_hal_battery_pct` | 0..100, or `-1` when battery info isn't available. |
| `power_hal_is_charging` | Bool, false on no-battery boards. |
| `power_hal_pwr_pressed` | **Edge-triggered**: returns true once per short-press, then clears. Shared code calls this every loop and expects one true per press. |

Absent features need no-op implementations. Return `-1` for unavailable
battery data and `false` for absent button events. Set `has_battery` false
to hide the battery indicator. USB power detection is independent of
battery presence.

Also implement `power_hal_is_vbus_in()` for USB power status,
`power_hal_pwr_long_pressed()` for a one-shot long-press event, and
`power_hal_pwr_released()` for a one-shot release event. The pairing gesture
uses the long-press and release edges; a held level is not a substitute.

## `sound_hal.h`

Implement `sound_hal_init()`, `sound_hal_tick()`, `sound_hal_chime()`,
and `sound_hal_tune(gain, volume)`. Playback must return promptly and
advance during ticks. `sound_hal_tune` backs the `chime <gain> [volume]`
serial command, which sets the level until reboot. Use it to tune a new
board's speaker by ear, then set that board's defaults in its `sound.cpp`.
Boards without an implemented audio output use no-ops. A fitted codec
alone does not mean the firmware supports sound. A board whose buzzer
is a plain on/off switch (no pitch) can't play the ding: its `sound.cpp`
passes a `bool set(bool on)` for the pin to `buzzer.h`, which plays
three short beeps per chime and one at boot (in place of the boot ding)
without blocking, and retries a failed "off", to avoid leaving the buzzer on.
Its `sound_hal_tune` has nothing to tune and beeps like a bare `chime`.
There is no sound capability flag: what a board plays (the ding, beeps, or
nothing) is decided in its own `sound.cpp`, and shared code only calls the HAL.

## `imu_hal.h`

| Function                     | Responsibility |
|------------------------------|----------------|
| `imu_hal_init`               | Bring up the accelerometer. |
| `imu_hal_tick`               | Sample the accelerometer at a low rate (~10 Hz) and update the rotation state with hysteresis. |
| `imu_hal_rotation_quadrant`  | Current rotation, 0..3 (quarter turns CW). The "auto" source behind `display_rotation_quadrant()`, which display and touch read instead. Boards without rotation always return 0. |
| `imu_hal_fixed_quadrant`     | Optional. The quadrant showing the picture `n` quarter turns clockwise from upright, for a fixed `ro`. Default: `n`; override where quadrant 0 isn't upright or the quadrants count the other way (AMOLED 2.16 C6, LCD 1.54). |

## `panel_stream.h` (optional)

| Function         | Responsibility |
|------------------|----------------|
| `display_hal_stream` | How Voxel World gets its strips to the panel, past the GFX driver: a `struct PanelStream`, whose fields the header explains. Without it (`nullptr`) the board has no Voxel World. Take every number from what the board's own driver is built with. |

There is a `voxel/voxel_wire.cpp` implementation for four kinds of bus:

| `wire` | GFX bus | How the world sends | The board's `bus` |
|--------|---------|---------------------|-------------------|
| `QSPI` | `Arduino_ESP32QSPI` | a second device on the same bus | `LentQspi` |
| `SPI` | `Arduino_ESP32SPI` | SPI3, connected to the display's clock and data pins | `LentSpi` |
| `I80` | `Arduino_ESP32LCD8` | the GFX driver's own `esp_lcd` device | as it is |
| `RGB` | `Arduino_ESP32RGBPanel` | copies into the frame buffer the panel is refreshed from, behind the reading | as it is |

`LentQspi` and `LentSpi` (`boards/common/lent_bus.h`) do on the wire just
what the GFX class does until the world comes. For an RGB panel `rgb_stream()`
(`boards/common/rgb_stream.h`) fills in the whole struct. It needs bounce buffers of ten lines,
low byte first, and `mounted` if the board turns every picture itself (LCD 4, SenseCAP; a quarter turn costs two more strips of internal memory). What
such a panel leaves of the PSRAM: [`tools/voxel/README.md`](../../tools/voxel/README.md#rgb-panels).

Add the board to `RUNS` in `tools/voxel/wires.py` and run it: it plays the
board's `display.cpp` and the world against an emulated controller and compares
the picture, pixel for pixel. Then it needs somebody with the board
([`docs/voxel-testing.md`](../voxel-testing.md)).

## `board_info_hal.h` (optional)

The registry supplies defaults for optional hooks. Provide an override
inside the preset namespace when the hardware needs it.

| Function         | Responsibility |
|------------------|----------------|
| `board_serial_command` | Handle preset-specific commands and return true when consumed. The default returns false. DIY uses this for wiring setup. |
| `board_hal_rev`  | Short, stable hardware-revision token for the `info` serial command (`{"env","ver","rev","link"}`), which the desktop flasher uses to identify a board before re-flashing. Default `""`. Valid after `board_init()`; return a static string. AMOLED-1.8 returns `sh8601_ft3168` or `co5300_cst816` from its boot-time probe. |

## Serial console commands

Use `device_console()` from `hal/console.h` for diagnostics. The 4848S040
and the SenseCAP Indicator use UART0, which their USB serial chip is on. See `check_serial_cmd()`
in `main.cpp` for commands at 115200 baud, newline-terminated.

| Command                   | Reply |
|---------------------------|-------|
| `screenshot`              | `SCREENSHOT_START w h bytes`, raw RGB565, `SCREENSHOT_END` (`SCREENSHOT_UNSUPPORTED` without PSRAM) |
| `chime` (or `buzz`)       | plays the ding (no reply) |
| `chime <gain> [volume]`   | tunes a board's speaker until reboot (gain 0..1, volume 0..100: the ES8311's volume, or on a board with no codec a scale on the samples) and plays the ding. Replies `{"chime":{"gain":0.70,"volume":77}}`. |
| `unpair`                  | clears every BLE bond and re-advertises. Replies `{"unpair":true}`. |
| `ble`                     | `BLE status:` lines: state, bond count, owner, then each connected peer's address, identity address, encryption and bond flags. |
| `disconnect`              | drops every BLE connection (no reply); the board re-advertises. |
| `perf`                    | prints the redraw cost (refreshes, time, pixels sent, longest gap) of the last face rise, settle, drop and performance. |
| `slow`                    | with PSRAM: the last 16 rounds of `loop()` that took longer than 80 ms, one JSON line each: when, how long, how much of it went into drawing, touch, BLE, power, IMU, sound and the display, and what was on the glass. `slow clear` forgets them. |
| `voxel`                   | with `display_hal_stream()`: how Voxel World runs since the last `voxel`, one JSON line: pictures a second, the milliseconds of each step, free memory. `voxel 1` and `voxel 0` switch it on and off; the rest is in [Trying Voxel World](../voxel-testing.md#what-to-type) and under "Voxel World" in `docs/clawd-director.md`. |
| `info`                    | one JSON line: `{"env":"waveshare_amoled_18","ver":"v1.9.0","rev":"co5300_cst816","link":"ble"}`. `env` comes from `CLAWD_ENV` (the public board ID selected in `board_registry.cpp` by the [hardware profile](adding-a-board.md#hardware-profiles)), `ver` from `-DCLAWD_VERSION` (defaults to `dev`; CI sets `PLATFORMIO_BUILD_FLAGS='-DCLAWD_VERSION=\"vX.Y.Z\"'`), `rev` from `board_hal_rev()`. |
| `clawd <beat>`            | starts a Clawd beat now, for `screenshot` QA without waiting for the situation: `show`, `screensaver`, `attention`, `joy`, `lurk` (a lurk trip, PSRAM boards), `peek [x]` (curious face), `home` (return home). Replies `{"clawd":"show","ok":true}`. See `docs/clawd-director.md`. |

## Layout and visual checks

The meters layout comes from `BoardCaps.width`, `height` and `round_panel`
(`layout.cpp`, described in [Add a board](adding-a-board.md#the-meters-layout)).
Add the panel's size to `test_layout` to check that every label fits.

Clawd's full-size performances use a grid of 60 rows, and as many columns as span the width
(60 on a square panel), with cell size derived from `min(width, height) / 60`. Corner Clawd has a separate seat and scale.
Check meters, spend-only accounts, pairing, stale data, attention, the
face, and minimal display on the new panel. Use `perf` to inspect redraw
costs and [the simulator guide](../simulator.md) for scripted captures.
