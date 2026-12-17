---
name: porting-a-board
description: Add or review an integrated ESP32 board preset or a standalone SPI/QSPI screen profile in Clawdmeter. Covers the shared firmware registry, flash and Bluetooth update limits, drivers, desktop support, packaging and port checks.
---

# Porting a board

Start with [Add a board](../../../docs/porting/adding-a-board.md). Check the
schematic, exact chip, flash, PSRAM, screen bus and USB route. Search
`gh pr list --state all --search "<board name>"` before duplicating a port.

## Pick the right path

- **Integrated board** — use the stock checklist below. An existing board
  revision with a safe hardware probe may fit its current preset.
- **Standalone display** — try the controller and screen in Flash first.
  For a new panel follow [custom displays](../../../docs/porting/adding-a-board.md#custom-displays).
  Append its wire ID in `firmware/src/boards/diy_esp32/catalog.def` and keep
  existing IDs stable. Verify pin constraints, driver, offsets, turns,
  saved wiring and reinstall. Test all affected controllers. Skip the stock
  catalog, board art and new build target for a wiring combination.
- **Detection failure** — check serial `info`, the USB adapter and the
  existing catalog first. A blank device reports no preset.

## Flash budget and update path

Each chip family has one application. Use `shared_esp32`, `shared_esp32s3`
or `shared_esp32c6` with PlatformIO. Use the stable preset ID as `env`
in the registry, USB packaging and desktop. Review the
[layout table](../../../docs/porting/adding-a-board.md#flash-and-bluetooth-updates)
before choosing the preset size.

Every family must fit its smallest **3 MiB app slot**. Compare the raw
application size and RAM use before and after the change. Document any
need for another binary and discuss the tradeoff before splitting a family.
A 4 MiB layout has a single slot. DIY and RGB parallel panels also update
over USB only. Check BLE INFO for the actual spare slot and protocol.
New presets start over USB and have no 2.9.x migration entry.

## Stock board checklist

```
Port progress:
- [ ] Reference board chosen (same SoC and display bus)
- [ ] firmware/src/boards/<env>/ copied from boards/template and filled in
- [ ] PRESET(chip, <env>, flash_mb) in firmware/src/board_presets.def
- [ ] firmware/src/boards/<env>/CLAUDE.md with pins and hardware gotchas
- [ ] Row for the board in the root CLAUDE.md "Boards" table
- [ ] Set round_panel for round glass and keep layout rules in layout.cpp
- [ ] Set rgb_panel on RGB parallel panels and verify BLE INFO reports ota = 0
- [ ] Panel shape in firmware/test/test_layout and matching tools/simgrid/profiles.py cell
- [ ] Registry boot tests pass for the family and existing presets
- [ ] Family build and native tests pass. Record application size and remaining slot space.
- [ ] desktop/crates/clawdmeter-app/assets/boards/<env>.svg (original art)
- [ ] boards.rs matches chip, dimensions, controls and orientation. Register SVG in ui/mod.rs
- [ ] README "Experimental" row
- [ ] DISPLAY_NAMES in tools/ci/make_manifest.py and expected counts in tools/ci/tests/test_ci_scripts.py
- [ ] UI checked at the panel's native size (verifying-firmware-ui skill)
- [ ] PR body: buy link, photo or "no photo", exact hardware tested
```

## Firmware

- Copy the template into `firmware/src/boards/<env>/`. Keep the
  [HAL](../../../docs/porting/hal-contract.md) inside `namespace CLAWD_BOARD`
  with includes outside it. Initialize hardware only after preset selection.
  Every board in the family runs any global constructors.
- Set [capabilities](../../../docs/porting/capability-flags.md) explicitly.
  Disable absent controls and remove unused GPIO initialization.
- Shared code never gets `#ifdef BOARD_*`. If the board needs different
  behaviour, add a `BoardCaps` field or extend the HAL.
- The meters layout comes from `BoardCaps` width, height and `round_panel`
  (`layout.cpp`); a port never edits `ui.cpp` or `layout.cpp` for its size.
  Add a new panel shape to `PANELS` in `firmware/test/test_layout` and run
  it; if something fails, fix it with a shape rule (narrow, short, round …),
  never a board check. See "The meters layout" in the porting guide.
- `board_init()` must release reset lines, power rails and IO expanders before
  `display_hal_init()` / `touch_hal_init()`, or the panel and touch silently
  fail to probe.
- Read `firmware/CLAUDE.md` "Critical gotchas" before debugging a dark panel,
  edge strip or wrong touch coordinates: most of them came from ports.
- The board's `CLAUDE.md` holds what isn't obvious from `board.h`: pins that
  differ from the vendor wiki, required init order, column offsets, button
  edges. Use an existing board's file as the model
  (`firmware/src/boards/waveshare_amoled_18/CLAUDE.md`).

## Desktop app, README and release manifest

- Art: an original SVG at `desktop/crates/clawdmeter-app/assets/boards/<env>.svg`,
  a 3/4 view drawn from the real product and matching the existing
  illustrations. Product photos are reference material, never artwork to copy
  or embed.
- `desktop/crates/clawdmeter-app/src/boards.rs`: display name and buy link.
  Register the SVG in `desktop/crates/clawdmeter-app/src/ui/mod.rs`.
  `boards::tests` fails if an env, its art or its shop link is missing.
- README **Experimental** table, under **Other supported boards**: the same
  display name and buy link. A board moves to Stable once someone reports it
  working in the "Board support reports" discussion (env name, firmware
  version, a photo).
- Keep `tools/ci/make_manifest.py`'s `DISPLAY_NAMES` in sync with the registry.
  A missing or extra ID fails catalog generation. Keep the legacy catalog
  and the three-family count unchanged.
- Buy links: Waveshare links carry `?aff_id=149786` (`&aff_id=149786` when the
  URL already has a query); other vendors use a plain product link to the
  maker's own store, or a marketplace listing (Amazon, AliExpress) when the
  maker has none. Same link in the app and the README.

## Verifying

Run the [port checks](../../../docs/porting/adding-a-board.md#verify-a-port)
and inspect simulated screens with `verifying-firmware-ui`. The host tests
simulate hardware. With an attached board and approval to flash, use
`flashing-and-probing-boards` to check startup, controls, pairing and the
supported update path. Record untested hardware explicitly.

## Pull request

Use `.github/pull_request_template.md` and fill its **New board** section:

- the buy link;
- preferably a photo of the actual board running Clawdmeter, or say none is
  available;
- **Hardware testing**: the exact board and revision and what was verified,
  or "not tested on hardware";
- **Human involvement**: only what the human confirmed they did.

Its **Agent review** section follows the rule in CLAUDE.md's Pull requests
section.
