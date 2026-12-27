# Add a board

## Choose what to add

Check the exact model, chip, flash capacity, PSRAM, display bus and pinout
against the schematic. Check existing presets and open pull requests first.

| Hardware | Where to work |
| --- | --- |
| Board with an integrated display, buttons, sensors or power circuitry | Add a stock preset and its hardware drivers below. |
| Separate SPI or QSPI panel connected to a supported controller | Start with [custom displays](#custom-displays). A new wiring combination usually needs no code. |
| Unrecognized USB device | Check the port, USB bridge, chip and serial `info` first. A blank board has no saved identity. |
| New chip family or unsupported memory layout | Check bootloader, memory, USB detection and migration support before proposing a new binary. |

A release has three applications, one each for ESP32, ESP32-S3 and ESP32-C6.
Stock and DIY presets on the same chip run identical application bytes.
Keep the preset ID stable across releases. It identifies the hardware in
serial and Bluetooth `env`, the desktop catalog and the USB preset sector.

## Flash and Bluetooth updates

An **app slot** is a flash partition that holds one executable. A Bluetooth
update writes the spare slot while the running firmware stays available for
rollback. The preset determines the layout. A larger physical flash chip
alone cannot add a second slot.

| Preset layout | App slots | Capacity per slot | Bluetooth firmware updates |
| --- | ---: | ---: | --- |
| 4 MiB | 1 | 3,072 KiB | No spare slot. Use USB. |
| 8 MiB | 2 | 3,264 KiB | Eligible if the checks below pass |
| 16 MiB | 2 | 6,400 KiB | Eligible if the checks below pass |
| 32 MiB | 2 | 12,800 KiB | Eligible if the checks below pass |

- **Build budget.** Every family supports a 4 MiB preset, so the final raw
  `firmware.bin` must fit **3,145,728 bytes** even when adding a 32 MiB
  board. Compare actual file sizes before and after adding drivers or
  assets. Leave room for growth. The single-slot layout lets the app grow
  beyond 2 MiB. All DIY controllers use this layout, even on larger modules.
- **USB only.** Both Sunton CYDs and the non-touch C6 LCD 1.47 use one
  slot. RGB parallel panels set `BoardCaps.rgb_panel` because flash writes
  can interrupt display refresh. They advertise zero update space even
  with two slots. Bluetooth usage data still works on USB-only boards.
- **Bluetooth eligibility.** In BLE INFO, `ota` gives spare bytes (zero
  means USB only) and `otav` gives the protocol version. The desktop checks
  the protocol, exact slot size, source version and target size. Verify
  the user can approve by touch or a double button press. A board without
  either needs a USB path.
- **First installation.** Use USB for blank boards and new presets. The
  Bluetooth bridge covers eligible official v2.9.0, v2.9.1 and v2.9.2 builds.
  Unknown builds need USB. A new board has no legacy fingerprint. Keep
  the historical entries in `firmware/src/legacy_boards.def` and the
  legacy catalog unchanged.

[Packaging](../../tools/ci/merge_firmware.py) defines the layout.
[Boot validation](../../firmware/src/profile_store.cpp) and the
[desktop installer](../../desktop/crates/clawdmeter-flash/src/delivery.rs)
check it independently. Changing partition boundaries requires a migration
plan because Bluetooth writes only the application.

## Choose a reference

Choose a reference with the same chip, memory and display bus. Use the
[registry](../../firmware/src/board_presets.def) for supported combinations.

| Hardware | Reference |
| --- | --- |
| Classic ESP32 without PSRAM | `esp32_2432s024c`, `esp32_2432s028r` |
| Classic ESP32 with PSRAM | `m5stack_core2`, `m5stack_fire` |
| QSPI AMOLED with software rotation | `waveshare_amoled_216` |
| Two panel revisions and an IO expander | `waveshare_amoled_18` |
| C6 without PSRAM | `waveshare_amoled_216_c6`, `waveshare_amoled_18_c6` |
| Watch-size panel and direct reset GPIOs | `waveshare_amoled_206` |
| SPI TFT, PWM backlight, ADC battery | `waveshare_lcd_154` |
| RGB parallel panel and expander backlight | `waveshare_lcd_4` |

Declare the actual controls in `caps.cpp`. Use `button_count = 0` for
no primary or secondary buttons and set `has_pwr_button` separately.
Set `has_touch = false` for non-touch panels. Provide no-op implementations
of required [HAL functions](hal-contract.md) for absent peripherals.

## Implement the port

1. Copy `firmware/src/boards/template` to `firmware/src/boards/my_board`.
   Use a unique lowercase C++ identifier of at most 40 ASCII characters
   (letters, digits and underscores). Reserve `diy_` for custom controllers.
2. Fill in `board.h`: pins, I2C addresses, display dimensions, and flags.
   Keep these local to the board. In `caps.cpp`, set `round_panel = true`
   if the glass is round (see [the meters layout](#the-meters-layout)), or
   `corner_px` to the radius of the lit area's corners if they are rounded.
3. Implement `board_init.cpp` and the display, touch, input, power, IMU,
   sound, and capability sources. Release reset lines and enable power
   rails before initializing the display or touch controller.
4. Add `PRESET(esp32s3, my_board, 16)` to the matching chip section of
   `firmware/src/board_presets.def`, using the real chip and flash size in MiB.
   Keep the row on its own line with the spacing shown. Register the same
   ID in [the app and release catalog](#include-the-board-in-the-app-and-docs).
5. Run the [port checks](#verify-a-port) and package the family using the
   [local USB instructions](../development.md#build-from-source).
   Use `shared_esp32s3` as the build target and `my_board` as the USB preset
   in this example.

## Hardware profiles

The family build includes all its HAL folders. `firmware/hardware_profile.py`
sets `CLAWD_BOARD` to the preset ID for each folder. Put includes before
`namespace CLAWD_BOARD` and implement the HAL functions inside it. Keep
`board.h` private to the preset. Defer hardware access and expensive driver
construction until the preset is selected. A global constructor runs on
every board in the family. Check static RAM as well as flash consumption.

`profile_store.cpp` validates the layout and `board_registry.cpp` checks
memory before the first HAL call. ESP32 and S3 presets above 4 MiB currently
require PSRAM. C6 uses internal RAM. Use `device_console()` for diagnostic
output because the serial route depends on the board.

USB provisions the preset and preserves NVS. On a v2.9.x Bluetooth upgrade,
the first shared boot identifies the previous app by its verified digest.
The desktop checks the original device, ID and version before sending
ACCEPT. Firmware on the legacy layout saves the preset per slot and reads
it back before confirming. See [boot and rollback](../protocol.md#selecting-the-board-on-boot).

## Custom displays

Use [Flash → Set up a custom board](../user-guide.md#wire-your-own-display)
to try a supported controller and panel first. The app saves the wiring
on the board. A new cable layout or rotation needs no additional binary.

For a new standalone panel, extend the
[shared catalog](../../firmware/src/boards/diy_esp32/catalog.def).
Append a single `PANEL(...)` line with the next sequential ID. Existing IDs
are stored on devices. Check the bus, driver initialization, dimensions,
address offsets, round mask and valid turns. Check `display.cpp` and
`profile.h` in the same folder, plus `clawdmeter-flash/src/diy.rs`.
The desktop generates its catalog in `clawdmeter-flash/build.rs`.

For a controller change, verify the `PINS` and `CONTROLLER` rows against
the pinout. Protect flash, PSRAM, USB, UART, BOOT and input-only pins.
Check boot strapping and the default wiring. See the [DIY hardware notes](../../firmware/src/boards/diy_esp32/CLAUDE.md).
Changes to this shared driver can affect all three chip families.

## Verify a port

Run these checks from the repository root, replacing the build target
with the affected family. Build all three for shared code or asset changes.

```bash
pio run -d firmware -e shared_esp32s3
wc -c firmware/.pio/build/shared_esp32s3/firmware.bin
pio test -d firmware -e native
python3 firmware/test/registry/run.py
python3 -m unittest discover -s tools/ci/tests
(cd desktop && cargo test --locked -p clawdmeter-flash)
(cd desktop && cargo test --locked -p clawdmeter-app boards)
```

Check the application byte count against the [flash budget](#flash-and-bluetooth-updates).
Use [the offline catalog verifier](../development.md#build-from-source)
on the packaged files before installing them.

The host registry test exercises preset dispatch and migration with fake
peripherals and storage. Check new panel sizes in `firmware/test/test_layout`
and add the board to the matching cell in `tools/simgrid/profiles.py`.
Compare the new board with an existing preset on the same family.

On hardware, check identification before and after flashing, battery
startup, display alignment, touch, buttons, sensors, brightness, pairing,
sound and supported rotations. Check DIY wiring survives reinstall.
For eligible devices test a successful Bluetooth update and a reset
before acceptance, then verify the previous version, preset, pairing
and settings survive rollback. Boards with `legacy_gap_no_ppcp` also need
a reconnect check on a Windows PC paired before the update, because their
Bluetooth service handles must not move.
Report which checks ran on physical boards and which remain outstanding.

## The meters layout

A board gets its layout from its shape alone: `layout_compute()` in
`firmware/src/layout.cpp` takes `BoardCaps.width`, `height` and
`round_panel` and places the header, the two cards, the status line and
the pairing hint. There is no per-board layout code, and `ui.cpp` only
draws what the layout says.

Four tuned designs set the type and spacing: large (480×480), compact
(368×448), medium (320×480: Styrene 32 numbers, Styrene 18 pills and reset
lines, a Tiempos 44 clock, a 36 px battery and a mono 24 status line) and
small (240×240). A panel takes the largest one whose cards, title and
status line fit, measured with the real fonts (the medium one only where
its Tiempos 44 clock fits). Then, by shape:

- **Narrow** (cards too narrow for their rows): short pill labels ("5h",
  "7d"), tighter margins, smaller pill and reset text, then smaller
  numbers. The title steps down a size, or hides where the header has no
  room for it; the pairing hint wraps.
- **Tall**: height beyond a comfortable band under the cards goes to taller
  cards, a wider gap and a lower start.
- **Short** (under the small design's 240 px): the status line, cards and
  gaps squeeze.
- **Landscape strip** (wider than tall, and stacking doesn't fit): the cards
  sit side by side, taller or squeezed to the strip's height like the
  stacked ones.
- **Round** (`round_panel`): from 466 px on there are no cards but two rings with
  the clock between their ends, two columns and a floor with Clawd on it (`ui_round.cpp`), at the places the size
  has in `voxel/world_layouts.c`. A smaller circle gets the cards, centred and
  as wide as it allows at their corners, with the header right above them and
  the status line right under them (the small header when the large one doesn't
  fit the chord).

Any text that might not fit is planned for: the 12-hour clock and the
spend-capped period line take a smaller size when their widest string
doesn't fit, and status-line verbs too wide for the panel are skipped. The
strings the layout sizes for live in `firmware/src/ui_text.h`.

To check a new size, add it to `PANELS` in
`firmware/test/test_layout/test_main.cpp` and run
`pio test -d firmware -e native -f test_layout`. The test fails on anything
off the glass, overlapping, or too wide for its slot. Then capture it in the
simulator (`SIM_LCD_W` / `SIM_LCD_H`, plus `SIM_CIRCLE=1` for a round
panel) and look at the meters, the pairing hint, a spend-capped account,
stale data, attention and minimal mode.

Add a rule to `layout.cpp` only when a whole class of panel looks wrong and
the test can say why. Key it on shape (narrow, short, aspect, round), never
on exact dimensions or a board name, and add a `PANELS` entry that needs it.

## Include the board in the app and docs

A new port must include:

- An original SVG at
  `desktop/crates/clawdmeter-app/assets/boards/<env>.svg`. Draw the real
  product in a 3/4 view, matching the existing illustrations. Use product
  photos as reference, not as copied or embedded artwork.
- An entry with the display name and buy link in
  `desktop/crates/clawdmeter-app/src/boards.rs`, plus the SVG registration
  in `desktop/crates/clawdmeter-app/src/ui/mod.rs`. Match the chip, dimensions,
  button roles and supported orientations to the firmware capabilities.
- An entry with the display name and buy link in the README's
  **Experimental** table, under **Other supported boards** (a report in the
  "Board support reports" discussion moves it to Stable).
  Waveshare product links must include
  `?aff_id=149786` (or `&aff_id=149786` when a query already exists).
  Other vendors use a plain product link to the maker's own store. When
  the maker has no store of its own, a marketplace listing (Amazon,
  AliExpress) is fine. Apply this to the app entry too.
- A display-name entry in `tools/ci/make_manifest.py`'s `DISPLAY_NAMES`.
  Catalog generation fails if the preset IDs and display names differ.
  Update the expected stock, preset and boot-layout counts in
  `tools/ci/tests/test_ci_scripts.py` where the new hardware changes them.
  Keep the three-application assertion and the historical migration counts.

In the PR, include the buy link and preferably a photo of the actual board
running Clawdmeter. If no photo is available, say so. State the exact board
and revision tested on hardware and what you verified; simulator captures
are not hardware testing. Use the PR template for the hardware-testing and
human-involvement notes.

## Common failures

| Symptom | Check |
| --- | --- |
| Black screen | Required PSRAM settings on S3, enabled power rails, expander state before `gfx->begin()`, reset sequence, and driver support. C6 must use internal-memory paths. |
| Vertical strip at a CO5300 panel edge | Verify the controller's column offset. Current references use 0 on S3 2.16, 16 on the CO5300 S3 1.8 revision, and 23 on S3 2.06. Do not assume one value fits every panel. |
| Incorrect touch position | Apply coordinate swap and mirroring in `touch.cpp`. Read the controller in one place so competing I2C reads cannot consume the same event. |
| RGB tearing or crash | Follow the LCD-4 bounce-buffer setup. Do not create a second RGB panel by calling `getFrameBuffer()` after initialization. |
| Battery brownout on LCD-1.54 | Drive its power-hold line HIGH early in board initialization. |
| Wrong implementation linked | Check the preset, its chip section and the HAL namespace. |
| Text clipped or overlapping | Add the panel to `test_layout`'s `PANELS`; the failure names the element. Fix it with a shape rule in `layout.cpp`, not a board check. |

Choose drivers compatible with the project's dependency policy. A small
independently implemented I2C reader may be appropriate when no suitable
library is available; copying a driver's code does not remove its license.
