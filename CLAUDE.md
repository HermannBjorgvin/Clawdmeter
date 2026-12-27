# Clawdmeter

A desk-side Claude Code usage monitor. ESP32, ESP32-S3 and ESP32-C6 firmware
(`firmware/`) shows usage meters and Clawd, Anthropic's pixel mascot; a Rust
desktop app (`desktop/`) reads usage, follows Claude Code hook events and
writes them to the device over BLE.

## Repo map

- `firmware/`: PlatformIO firmware. Read `firmware/CLAUDE.md`; each board's
  pins and hardware gotchas are in `firmware/src/boards/<env>/CLAUDE.md`.
- `desktop/`: Rust workspace (tray, window, daemon, hooks, flasher). Read
  `desktop/CLAUDE.md`.
- `docs/`: `protocol.md` (BLE payload), `clawd-director.md` (everything Clawd
  does), `porting/`, `fonts.md`, `development.md`, `user-guide.md`,
  `daemon-parity.md` (the removed bash/Python daemons → the app).
- `tools/`: asset converters, `ci/` (release and manifest scripts, with
  unittests), `packaging/`. `research/clawd-official/`: the official Clawd
  animation archive.
- `tools/voxel/`: Voxel World's renderer on a laptop: previews, checks and
  the generator of its data.
- `docs/simulator.md`: simulator manual; `docs/sim-grid.md`: every panel at
  once (`tools/simgrid/`).

Nested `CLAUDE.md` files load when you read or edit a file in their folder.

## Boards

Build a chip family with `shared_esp32`, `shared_esp32s3` or `shared_esp32c6`.
The IDs below are presets in `firmware/src/board_presets.def`. Use those IDs
for serial and BLE `env`, desktop lookup and USB `--usb-preset`.
Every family has a 3 MiB application limit. Single-slot layouts, DIY
and RGB parallel presets update over USB only. Check the
[flash and Bluetooth rules](docs/porting/adding-a-board.md#flash-and-bluetooth-updates)
before adding a board, driver or large asset.

| Preset or host target | Board | Notes |
| --- | --- | --- |
| `waveshare_amoled_216` | Waveshare ESP32-S3-Touch-AMOLED-2.16 | CO5300 480×480, CST9220 touch, IMU rotation |
| `waveshare_amoled_18` | Waveshare ESP32-S3-Touch-AMOLED-1.8 | 368×448; two panel revisions, detected at boot |
| `waveshare_amoled_216_c6` | Waveshare ESP32-C6-Touch-AMOLED-2.16 | C6 (no PSRAM), CO5300 480×480 |
| `waveshare_amoled_18_c6` | Waveshare ESP32-C6-Touch-AMOLED-1.8 | C6 (no PSRAM), SH8601 368×448 |
| `waveshare_amoled_206` | Waveshare ESP32-S3-Touch-AMOLED-2.06 | CO5300 410×502 watch, 32 MB flash |
| `waveshare_lcd_154` | Waveshare ESP32-S3-Touch-LCD-1.54 | ST7789 SPI TFT 240×240, no PMU |
| `waveshare_lcd_147` | Waveshare ESP32-S3-Touch-LCD-1.47 | JD9853 SPI TFT 320×172 landscape, no PMU, BOOT-as-PWR |
| `waveshare_lcd_147_c6` | Waveshare ESP32-C6-Touch-LCD-1.47 | C6 (no PSRAM), JD9853 SPI TFT 320×172 landscape, BOOT (GPIO 9) as PWR |
| `waveshare_lcd_147_c6_nontouch` | Waveshare ESP32-C6-LCD-1.47 (non-touch) | ST7789 320×172 landscape, BOOT only, 4 MiB layout, USB firmware updates |
| `waveshare_lcd_4` | Waveshare ESP32-S3-Touch-LCD-4 | ST7701 RGB 480×480, one button; CH32V003 expander (V4.0: buzzer, opt-in battery via `BOARD_HAS_BATTERY`) or TCA9554 (earlier) |
| `waveshare_lcd_21` | Waveshare ESP32-S3-Touch-LCD-2.1 / 2.1B | ST7701S RGB 480×480 round, CST820 touch, TCA9554, one button |
| `waveshare_lcd_28c` | Waveshare ESP32-S3-Touch-LCD-2.8C | ST7701S RGB 480×480 round, GT911 touch, TCA9554, one button |
| `lilygo_t4s3` | LILYGO T4-S3 | RM690B0 AMOLED 450×600, CST226SE touch, SY6970 charger |
| `waveshare_lcd_183` | Waveshare ESP32-S3-Touch-LCD-1.83 | ST7789P SPI 240×284, CST816 touch, AXP2101 |
| `waveshare_lcd_35_c` | Waveshare ESP32-S3-Touch-LCD-3.5-C | ST7796 SPI 320×480, FT6336 touch, AXP2101, QMI8658, ES8311 |
| `esp32_s3_4848s040` | Guition-style ESP32-S3 4848S040 | ST7701S RGB 480×480, GT911 touch, no buttons readable |
| `waveshare_amoled_143` | Waveshare ESP32-S3-Touch-AMOLED-1.43 | CO5300/SH8601 466×466 round, two revisions detected at boot, no PWR button |
| `waveshare_amoled_132` | Waveshare ESP32-S3-Touch-AMOLED-1.32 | CO5300 466×466 round, CST820 touch, BOOT rotates the UI |
| `waveshare_amoled_175c` | Waveshare ESP32-S3-Touch-AMOLED-1.75C | CO5300 466×466 round, CST9217 touch, AXP2101 |
| `waveshare_amoled_175` | Waveshare ESP32-S3-Touch-AMOLED-1.75 / 1.75-B | CO5300 466×466 round, CST9217 touch, AXP2101, IMU rotation, 16 MB flash |
| `esp32_2432s024c` | Sunton ESP32-2432S024C | classic ESP32, no PSRAM, ST7789 SPI 240×320, CST820 touch; portrait or landscape live (`ro` 0 / 1) |
| `esp32_2432s028r` | Sunton ESP32-2432S028R (CYD) | classic ESP32, no PSRAM, ILI9341 SPI 240×320, resistive XPT2046 touch; portrait or landscape live (`ro` 0 / 1) |
| `diy_esp32`, `diy_esp32s3`, `diy_esp32c6` | ESP32, S3 or C6 with a separate display | 4 MB minimum, no PSRAM required. SPI and QSPI profiles in `firmware/src/boards/diy_esp32/catalog.def`. USB setup and updates, no touch. |
| `m5sticks3` | M5Stack M5StickS3 | ST7789P3 SPI 135×240, no touch, M5PM1 PMIC, ES8311 chime |
| `m5stack_fire` | M5Stack FIRE | ESP32 (classic, no S3), ILI9342C SPI 320×240, no touch, 3 buttons, IP5306 |
| `m5stack_core2` | M5Stack Core2 (v1.0 / v1.1) | ESP32 (classic), ILI9342C SPI 320×240, FT6336U touch + 3 touch buttons, AXP192 or AXP2101 detected at boot, NS4168 I2S speaker |
| `lilygo_t_display_s3` | LILYGO T-Display S3 (non-touch) | ST7789 i80 parallel 170×320, BOOT + a PWR-role key |
| `waveshare_lcd_2` | Waveshare ESP32-S3-Touch-LCD-2 | ST7789T3 SPI 240×320, CST816D touch, no usable buttons |
| `waveshare_epaper_154` | Waveshare ESP32-S3-ePaper-1.54 | SSD1681 e-paper 200×200, no touch, `minimal_ui` |
| `waveshare_epaper_154_c6` | Waveshare ESP32-C6-ePaper-1.54 | C6 (no PSRAM), SSD1681 e-paper 200×200, panel power and battery latch on a TCA9554, ES8311 chime, `minimal_ui` |
| `xingzhi_cube_183` | Xingzhi Cube 1.83 TFT WiFi | ST7789-type SPI 284×240 landscape, no touch, 3 buttons, battery ADC |
| `freenove_s3_display_nontouch` | Freenove ESP32-S3 Display (FNK0104A, non-touch) | ILI9341 SPI 240×320, minimal UI, BOOT is the only button |
| `sensecap_indicator_d1l` | Seeed SenseCap Indicator D1L | ST7701S RGB 480×480, FT6x36 touch, PCA9535; GPIO 38 key is the PWR role |
| `spotpear_s3_154` | SpotPear ESP32-S3-LCD-1.54 MUMA | ST7789 SPI 240×240, CST816 touch, no PMU, BOOT only |
| `sim` | SDL2 desktop simulator | `platform = native`, 480×480 by default |
| `native` | Host unit tests | |

Use `porting-a-board` for integrated boards and standalone displays.
The latter share `firmware/src/boards/diy_esp32/catalog.def` with the desktop.

## Build and test

```bash
pio run -d firmware                                  # three families and the simulator
pio run -d firmware -e shared_esp32s3                # all S3 presets
pio test -d firmware -e native                       # host tests; always pass -e native
pio run -d firmware -e sim && (cd firmware && .pio/build/sim/program)   # simulator (SDL2 dev files)
python3 firmware/test/registry/run.py                 # simulated preset selection and migration
python3 tools/simgrid/simgrid.py serve               # every panel at once (docs/sim-grid.md)
(cd desktop && cargo test --workspace --locked)      # fmt/clippy/Windows check: desktop/CLAUDE.md
python3 -m unittest discover -s tools/ci/tests        # release/manifest scripts
```

One test: `pio test -d firmware -e native -f test_layout` (a `firmware/test/`
folder name), `(cd desktop && cargo test -p clawdmeter-core <name>)`. The
`native` env compiles only the Arduino-free sources listed in its
`build_src_filter`; add a new pure source file there before testing it.

A bare `pio test` runs every default env, hardware included. If `pio` isn't on
PATH, use `~/.platformio/penv/bin/pio` (or `brew install platformio`). On
Linux, `nix develop` gives Rust, PlatformIO and SDL2. Flashing and serial
commands: `flashing-and-probing-boards` skill.

## Device protocol

The app writes one complete JSON object per write to RX
(`4c41555a-…-0002`); the firmware buffer is 512 B and the app caps writes at
500. Every write is a full update. Fields and UUIDs: `docs/protocol.md`.

- Usage: `s sr w wr wf st acct tp pd rd t tf lt so wo c ok` (`lt`: the time
  for the reset lines and Voxel World, sent instead of `t` while the clock is off;
  `so`/`wo`: minutes the clock moves before each reset, daylight saving). `sr`/`wr` = -1 means not
  started or unknown. `wf` is Fable's weekly % of its own limit, drawn
  inside the weekly bar at half its width (`FABLE_WEEKLY_SHARE_PCT` on both
  sides), and from 1 % as a dot in `fc` and the number at the right end of
  that card's reset line, in its font, where it fits (`layout_fable_fits`,
  never the name or a smaller size); absent = unknown, never 0. `acct:"ent"` is a spend-capped
  account: `s` is spend %, `tp/pd/rd` the billing period. `acct:"week"` has no 5-hour limit (verified
  Ultra, the endpoint's `five_hour: null`): `s`/`sr` stay 0/-1 for older
  firmware, and the device shows `w`/`wr` alone as its main meter.
  `{"ok":false}` means no data.
- Account, with two or more: `an` names the shown account (`~/.codex`,
  ASCII, ≤ 24) and `al:1` marks it as the most recent one ("Auto: …").
  The device shows the name for 3 s when either changes and in place of
  every third verb (never over an alert, stale or minimal), and starts its
  rate math over when a real sample comes from another account, so a switch
  isn't a reset or a rise (unless two names come out the same after the
  24-byte ASCII cut); a name appearing or going (an account added or
  removed) starts it over too. Absent = one account or an older app.
- Codex (a trial): `pv:"codex"` marks a Codex account's numbers (same usage
  keys; the device draws its Codex screen and keeps them out of Clawd's rate
  math), `rc`/`rx` its reset credits held and each held one's expiry date
  (≤ 10; absent = unknown). Fable is Claude's: `wf`/`fc` are never sent
  with `pv`, and the Codex screen never draws the strip.
- Attention: `b` (alert chime), `m` (ASCII message), `x` (clear).
- Fast clock: `a` (activity 0–3), `e` + `es` (event `p`/`s`/`b` and its
  sequence), `n` (active sessions). `rp:1` marks the usage numbers as a replay
  (heartbeats and writes between polls): the rate math and reset detector skip
  them, but a new `es` in the same write still fires. `sl:1` marks them as stale
  (the app missed its last polls): the device dims them, however recent the
  write, and treats them as a replay with or without `rp`.
- Device settings, on every data payload: `k1`/`k2`/`k3` (what the
  primary, secondary and PWR buttons do: presets 0–8, keyboard shortcuts
  and media keys as bit fields, `button_action.h`), `lv` (liveliness 1–5), `aa`
  (attention animation seconds: 120, 30, 10, 0 = off; only his animation,
  not the alert), `pm` (pace marker on the usage bars, `pace.h`), `vw` (Voxel
  World, the block-world look, 1 or 0: sent only to a board whose INFO has `vw:1`;
  a tap, button preset 8 or, without touch, a double press goes between it and
  the meters), `wx` (the weather there, sent with `vw`: 0 clear, 1 random from
  the date and hour, 2 snow; `world_weather.c`), `tn` and `wn` (the town there, 0–5999, century *
  1000 + how far it is built towards the next, and how much it has crumbled,
  0–100: counted by the app from the work done with Claude, only shown by the
  device, which keeps the last; absent = not known, never 0;
  `world_town.h`), `rt`
  (the reset lines: countdown, time or both, `reset_time.h`), `ss`
  (screensaver quiet minutes, 0 = never), `pk` (face on tap), `ds` (display
  sleep: 0 never, 1 through the quiet hours, 2 with the computer; with 1,
  `qs`/`qe`, the minutes until the quiet hours next begin and end, which the
  device counts down and never stores, `display_sleep.h`), `ro` (display
  orientation: -1 auto via the IMU (the AMOLED 1.32: its BOOT button), 0–3 fixed quarter turns, only the
  values a board advertises in `orient_turns`/`orient_auto` (`orientation.h`); applied live, an odd turn
  on a non-square panel resizes LVGL and rebuilds the UI (`display_geometry.h`), never a restart;
  `rotation_transition_shown()` feeds flush and touch), `th`
  (the palette, 11 hex colours run together, `theme_palette.h`; never any
  other length, or older firmware drops it) and `fc` (the Fable overlay's
  colour, 6 hex digits, `fable.h`). The device keeps them in NVS
  (`clawd_prefs.cpp`) so they apply from boot.
- Firmware updates over Bluetooth: INFO (`…-0005`, read: JSON `env ver rev
  ota otav shot`, `ota` the update slot's bytes, 0 = USB only; `vw:1` on a board that
  can draw Voxel World, `2` on one that should but where nobody has seen it, absent on others) and OTA (`…-0006`,
  binary frames, the owner only); replies go on TX with a first byte ≥ 0x80.
  `docs/protocol.md` "Firmware updates", `firmware/src/ota*.cpp`,
  `clawdmeter-ble`'s `ota.rs`. Nothing is written until someone taps the
  board or double-presses a button (CONFIRM, 30 s, `OtaGate`: one
  connection's question, a 1 s settle, a 30 s pause after an unanswered one;
  pairing alone isn't trusted to install code). A new image stays pending until
  the desktop verifies the board ID and version and sends ACCEPT. A reset
  or three minutes without confirmation rolls it back.
- Screenshots over Bluetooth (a developer tool, for checking UI without a
  cable): SHOT (`0x10`) on OTA, the owner only; the board sends the serial
  `screenshot`'s picture, run-length encoded, on TX to that connection
  (`0x90`–`0x92`; INFO's `shot` says it can). `docs/protocol.md`
  "Screenshots", `firmware/src/shot*.cpp` and `screenshot.cpp`,
  `clawdmeter-ble`'s `shot.rs`. `clawdmeter screenshot out.png` asks the
  running app; the `capturing-device-screenshots` skill falls back to it
  with no board on USB. Boards without PSRAM can't take one either way.
- Device → app: `0x01` on REQ (`…-0004`) when it has no data yet; on TX, after
  each write, `{"ack":true}`, or `{"err":true}` when it couldn't parse it (the
  app then sends everything again, at most three times in a row);
  `{"dismiss":true}` on TX (`…-0003`) when a tap or the 2-minute timeout ends
  an alert; `{"next":true}` on TX when a Next account button (preset 7) is
  pressed, and the app saves the next `device_account`. The app clears its own alert and doesn't echo a clear back. Alerts
  nobody clears expire in the app after 2 minutes (a test alert after 30 s);
  if the device still shows one, the app sends `x`.

Adding or renaming a key means changing both sides: `clawdmeter-core`'s
`keys_match_firmware_parser` test cross-checks the app's keys against
`doc["…"]` in `firmware/src/*.cpp`.

## Hard rules

- **No `#ifdef BOARD_*` in shared firmware code.** Use `BoardCaps`, the HAL
  or a per-board file.
- **One Clawd on screen, ever** (`firmware/CLAUDE.md` gotcha 2). In Voxel World
  there is still one *him*; the other Clawds there are extras: the band and the
  dancers of the jazz club, and the small ones who build the town, play ball
  with him in the first ages and fill the stands of the track, the pitch and the
  court.
- **No data is never a zero.** The firmware feeds only `ok && !rp` payloads to
  the rate math and reset detector; in the app a failed poll is never a 0 %
  reading.
- **The usage probe must never start a 5-hour window** (owner's rule; how
  `choose_source` enforces it is in `desktop/CLAUDE.md`).
- **Tests never run a real `systemctl`, `launchctl` or `reg`** on the
  developer's machine.
- **The chime is described only by its note and envelope** (C#5, 554.5 Hz,
  attack/strike/ring) in code, docs, commits and PRs. Never name or hint at
  what inspired it, and add no credit line for it.
- **Clawd sprite art comes only from the official animations** in
  `research/clawd-official/`; never draw or retouch sprite frames.
  One exception, for Voxel World only: new movements in `tools/voxel/moves/`, made
  from official drawings, with a new pose only where no official one exists, in
  the official proportions and colours. They never go into `firmware/art/clawd/`
  or onto the meters. The extras there are official drawings too, the small ones
  the Micro Painter (`painter()` in `town_kit.py`), who may wear a hat and hold a
  tool but is never changed himself. The
  palette's Clawd colour swaps his body orange at draw time
  (`theme_clawd_art`) and leaves the frames as published. The large
  screensaver face is the exception: it's built from LVGL shapes and may be
  embellished. Board illustrations are original SVGs, never copied photos.
- **Check UI changes yourself** before handing over: the
  `verifying-firmware-ui` and `capturing-desktop-screenshots` skills.
  Simulator captures don't count as hardware testing.
- Lint `.github/` changes with `actionlint` (and `shellcheck`) before pushing.

## Pull requests

Use `.github/pull_request_template.md` and write for a reviewer seeing the
change for the first time.

- Describe the end state: behaviour, structure and file paths. Leave out the
  session history, abandoned approaches and checks CI already gates. Keep it
  proportional to the change.
- Add screenshots or photos when UI or device output changes (device output:
  the `capturing-device-screenshots` skill, or photos). Label simulator captures as such.
  Add a Mermaid diagram when it clarifies flow, state or architecture.
- **Hardware testing**: the exact boards and revisions tested on real
  hardware and what was verified, or "not tested on hardware".
- **Agent review**: before opening the PR, have a subagent on a frontier
  model such as Opus review everything the PR will contain (committed and
  uncommitted). Ask for findings with a concrete failure scenario, fix what
  holds up, and re-run the review if the fixes change the diff substantially.
  Then tick the template's box and list only the findings left unfixed, with
  why. If no subagent review could run, leave the box unticked and say why.
  It is not human review.
- **Human involvement**: how much the human author reviewed and QA'd, e.g.
  "Agent-written; human reviewed the diff and tested pairing and touch on an
  ESP32-S3-Touch-AMOLED-2.16." If none, "not reviewed by a human". Report
  only confirmed involvement; approval to proceed is not review.
- A new board also needs its buy link and preferably a photo of it running
  Clawdmeter (say if there is none). A marketplace link (Amazon, AliExpress)
  is fine when the maker has no store of its own. Its SVG and catalog entries
  are part of the port, not follow-up work.

## CI

Workflows in `.github/workflows/`:

- `firmware.yml` builds one app per family, packages the USB layouts and
  presets, and verifies the `shared-catalog` artifact. It runs native,
  registry and packaging tests, the quick checks of Voxel World on four panels
  (`tools/voxel/`), and captures a headless simulator screenshot.
- `desktop.yml`: fmt, clippy and workspace tests on Linux; core tests on
  macOS and Windows, plus workspace clippy on macOS.
- `release.yml`: runs on `v*` tags; see the `cutting-a-release` skill.

## Skills

Project skills in `.claude/skills/`:

- `porting-a-board`: add a board end to end, including app, README, manifest and PR requirements.
- `verifying-firmware-ui`: simulator screenshots and on-device `clawd <beat>` QA.
- `capturing-device-screenshots`: a board's screen as a PNG over USB or Bluetooth (bundled `screenshot.py`).
- `flashing-and-probing-boards`: flash a board and run serial commands (bundled `serial_cmd.py`).
- `capturing-desktop-screenshots`: demo window screenshots under X11 (bundled `capture.sh`).
- `cutting-a-release`: tags, what the release builds, pre-tag and packaging checks.
- `regenerating-firmware-assets`: fonts, RGB565A8 icons, the Clawd animations.
- `hunting-clawd-animations`: find and archive new official Clawd animations.
