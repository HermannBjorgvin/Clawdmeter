# Capability flags

Board capabilities keep hardware decisions out of shared UI code. Each
board declares compile-time facts in `board.h` and exposes runtime facts
through `caps.cpp`:

1. **`caps.cpp`**: copies them into the `BoardCaps` instance so shared
   code (`ui.cpp`, `main.cpp`) can query them at runtime via
   `board_caps()`.
2. **Per-board sources**: `#if BOARD_HAS_*` selects the implementation
   appropriate to that board.

Keep runtime fields consistent with board flags. For example:

```c
.button_count = (uint8_t)(1 + BOARD_HAS_SECONDARY_BUTTON),
.orient_turns = BOARD_ORIENT_TURNS,   // boards that turn the picture
.orient_auto  = BOARD_ORIENT_AUTO,
```

## Board flags

| Macro                          | Conventional value when absent | Purpose |
|--------------------------------|---------|---------------|
| `BOARD_HAS_SECONDARY_BUTTON`   | 0       | A second physical button (HID Shift+Tab on the reference ports). Use `caps.button_count = 1 + this` when a primary button exists, or zero with neither button. UI uses `caps.button_count >= 2` to decide whether to poll/handle the secondary button — there is no `#ifdef` in shared code. |
| `BOARD_ORIENT_TURNS`           | absent (0) | Bit n set: the display driver can show the picture n clockwise quarter turns from the board's upright (`BoardCaps.orient_turns`, see `orientation.h`). Advertise only turns the driver does natively (controller `setRotation`, an existing proven MADCTL mapping, or the CO5300 boards' CPU remap); the app offers exactly these, and the firmware ignores any `ro` outside them. `BoardCaps.width`/`height` stay the upright size; an odd turn swaps them live (`display_geometry.h`), so a portrait panel can show landscape without a separate image. 0: `display_hal_tick` is a no-op. |
| `BOARD_ORIENT_AUTO`            | absent (`ORIENT_AUTO_NONE`) | What turns the picture on `ro` -1: `ORIENT_AUTO_IMU` (an accelerometer), `ORIENT_AUTO_BUTTON` (the AMOLED 1.32's BOOT, one quarter turn per press) or `ORIENT_AUTO_NONE` (fixed turns only, like the CYDs). The app names the choice after it. |
| `BOARD_HAS_IMU`                | 0       | Whether the accelerometer is populated and initialized. Distinct from orientation support: the AMOLED-1.8 has the QMI8658 (so `BOARD_HAS_IMU=1`) but the kit's enclosure mounts the panel at a fixed orientation, so it advertises no turns. |
| `BOARD_HAS_BATTERY`            | 0       | Whether battery measurement is available on this board (PMU or ADC). UI hides the battery indicator when false. |
| `BOARD_HAS_IO_EXPANDER`        | 0       | Whether an IO expander gates display / touch reset lines. Doesn't directly gate any code path — but signals to the porter that `board_init()` must release the expander before `display_hal_init()`. |

## Runtime-only capabilities

Some `BoardCaps` fields have no `BOARD_HAS_*` macro because no per-board code
is compiled differently for them; set them directly in `caps.cpp`.

| Field | Typical setting | Purpose |
|----------------|---------|---------------|
| `round_panel` | `false` | The glass is a circle inscribed in `width` × `height` (round AMOLEDs). From 466 px on an S3's meters are rings (`ui_round.cpp`); on a smaller one the layout keeps the cards inside the circle (`layout.cpp`). `SIM_CIRCLE=1` sets the simulator capability and draws the corners as a bezel. |
| `corner_px` | `0` | The radius of the lit area's rounded corners in pixels, off the maker's dimension drawing; `0` is a square corner, and a `round_panel` leaves it out. Voxel World keeps its bars and words clear of the corners. |
| `voxel_world` | `VOXEL_NONE` | Whether the board can draw Voxel World: an S3 with 8 MB of PSRAM, no `minimal_ui`, a size `voxel/world_layouts.c` has, and a panel `display_hal_stream()` can stream to. `VOXEL_UNTRIED` for a board that should run it but where nobody has looked: INFO says `"vw":2` and the app doesn't offer it. `voxel 1` on the serial console turns it on, but only on a board with `display_hal_stream()`. How its owner tries it: [`docs/voxel-testing.md`](../voxel-testing.md). `VOXEL_SEEN` (`"vw":1`, offered in the app) only once somebody has seen it run there. |
| `minimal_ui` | `false` | Board-only minimal display: meters and a still corner Clawd, without performances, face, or lurk trips. Set `true` for e-ink or slow panels. `minimal_mode()` returns `board_caps().minimal_ui`; there is no NVS override, desktop setting, or serial toggle. Attention uses a held pointing frame and a non-scrolling message; a tap or the 2-minute device timeout dismisses it and notifies the app. `SIM_MINIMAL=1` sets the simulator capability. |
| `has_pwr_button` | `false` | A PWR-role button reaches the firmware (AXP PKEY, IO-expander pin or GPIO): brightness, hold ~3 s and release to pair. `false` when there is none (LCD-4, whose KEY/PWR is a hardware reset): the pairing hint then says to pair from the computer, and a 5 s touch hold on it clears the bonds (`pair_hold.h`). The `unpair` serial command clears them on every board. |
| `has_touch` | `false` without touch | The board has a touchscreen. `false` (a screen without a touch controller): a BOOT press (the PWR-role key when it is the only button, `button_count = 0`) first dismisses an active alert (`director_button`) and only then does its normal job (push to talk), since there is no tap to do it; while Voxel World can be shown, two quick presses go between it and the meters. A board with neither touch nor buttons lets the alert time out after 2 minutes. `SIM_NO_TOUCH=1` sets the simulator capability. |
| `rgb_panel` | `false` | An RGB parallel panel refreshed from a PSRAM frame buffer through SRAM bounce buffers (`Arduino_ESP32RGBPanel` with `bounce_buffer_size_px`: the LCD-4, LCD-2.1/2.8C, 4848S040, SenseCap D1L). An interrupt refills those buffers, and the prebuilt core leaves `CONFIG_LCD_RGB_ISR_IRAM_SAFE` off, so it can't run while flash is written. `true`: the board takes firmware over USB only, reporting an update slot of 0 in INFO (`ota.cpp`), until a Bluetooth update has been run on one and the picture held through it. |
| `mono_panel` | `false` | A 1-bit panel (e-paper) whose driver prints each pixel by the rule in `hal/mono_panel.h`: BT.601 luminance 64 or more is ink, darker is paper. `true`: the board keeps the default palette and ignores the app's colours (`th`), since most themes would turn bar tracks, cards or the background into ink. The meters adapt to 1 bit (`ui.cpp`): each bar gets a 2 px ink outline, because its track prints as paper; each pill is paper text on a fixed ink grey (`THEME_MONO_PILL`); the pace marker is ink with a 1 px paper edge on each side, so it reads over the fill, the track and the fill's end alike; and stale meters keep full strength, since faded text prints broken, so the status line holds "Stale" / "No data" as the only cue. Set it together with `minimal_ui`: a 1-bit panel is slow, and only minimal mode keeps the status line still. `SIM_MONO=1` sets the simulator capability and shows what the panel prints. |
| `pwr_button_is_boot` | `false` | The PWR-role button is labelled BOOT. |
| `ble_power_save` | `false` | Enables the C6 e-paper preset's low-power radio settings. |
| `legacy_gap_no_ppcp` | `false` | Only for the presets whose 2.9.x firmware had no preferred connection parameters in its GAP service. They still leave them out, so paired computers keep working after an update. Leave false for new ports. |
| `loop_ms` | `0` | The main loop's delay in ms (`board_loop_ms()`); 0 keeps the 5 ms default. A longer delay leaves idle time for automatic light sleep (the C6 ePaper-1.54 uses 50). The trade-offs: a second BLE write can replace the first before the loop parses it, and a button press shorter than one loop pass can fall between reads. |

## Memory and updates

`BOARD_HAS_PSRAM` describes the build's support for external memory.
The registry requires PSRAM for ESP32 and S3 presets above 4 MiB.
`main.cpp` uses the available heap to size buffers. Custom boards and
the 4 MiB CYDs can run on internal memory alone. C6 has no PSRAM.

Flash capacity and installed partition layout are separate from RAM.
See [flash and Bluetooth updates](adding-a-board.md#flash-and-bluetooth-updates).
The board's reported `ota` takes both the spare slot and `rgb_panel`
into account.

## Adding capabilities

Add a new flag when:

- A shared-code decision currently uses `if (caps.has_<thing>)` and
  you want to extend it (e.g. add `BOARD_HAS_HAPTIC` for vibration
  feedback).
- A per-board file conditionally compiles a block of code (e.g.
  audio amp init under `BOARD_HAS_AUDIO`).

Don't add a flag for a one-off detail. If only one board cares about it
and shared code never queries it, leave it as a constant in that board's
`board.h` and use it only in that board's `.cpp` files.

`button_count` counts primary and secondary input buttons, not the PWR
button handled by the power HAL. A product with three physical buttons
can therefore report `button_count = 2`.
