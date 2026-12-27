# Firmware

PlatformIO project for the device; build and test commands are in the root
`CLAUDE.md`. Every board folder `src/boards/<env>/` has a `CLAUDE.md` with its
pins and hardware gotchas, which loads when you work in that folder.

## Structure

- **Shared code** (`src/*.cpp`) is board-independent. It calls the HAL in
  `src/hal/` (display, touch, input, power, IMU, sound, board info) and reads
  `BoardCaps` at runtime. Keep `BOARD_HAS_*` decisions local to each HAL.
  Contract:
  `docs/porting/hal-contract.md`; flags: `docs/porting/capability-flags.md`.
- **Board folders** hold `board.h` (pins, I2C addresses, `BOARD_HAS_*`),
  `board_init.cpp` (Wire, IO expanders, power rails), the HAL sources,
  `caps.cpp` (the `BoardCaps` instance), private drivers and `CLAUDE.md`.
  Each chip builds all its presets from `src/board_presets.def` into one app.
  `hardware_profile.py` assigns a namespace per HAL. `profile_store.cpp` and
  `board_registry.cpp` select the preset before hardware initialization. See
  [the porting guide](../docs/porting/adding-a-board.md). Use
  `src/boards/template/` for stock presets and `src/boards/diy_esp32/catalog.def`
  for standalone display profiles. `src/boards/sim/` is the
  SDL2 simulator (HAL against SDL2, Arduino shims in `shim/`, BLE playback
  from `firmware/sim/*.jsonl`).
- **Data path** (`main.cpp`): BLE payload → `payload.cpp` (JSON → `UsageData`)
  → `signals.cpp` (fast clock: activity, events, sessions; feeds
  `usage_rate.cpp`, the slow clock that turns a 15-min window of real samples
  into Idle/Normal/Active/Heavy) → the director. Buttons and serial commands
  are in `main.cpp` too.
- **Clawd**: `clawd_director.cpp` owns the rooms and runs the beats;
  `clawd_policy.cpp` holds the pure rules and every timing (`ClawdTuning`,
  `clawd_tuning_fast()` under `SIM_FAST`). There is no separate stage:
  `performer.cpp` plays the full-size scenes on the meters, in front of the
  panels (PSRAM boards; C6 plays corner acts instead). On a round panel
  `mascot_line.cpp` is all of him: one size, where he stands, on every chip.
  Liveliness (`lv`, 1 No-nonsense … 5 All-nonsense, kept in NVS by
  `clawd_prefs.cpp`) acts only through `clawd_tuning_scaled()`; add new behaviour to the tuning
  rather than checking the level elsewhere. The module map, every beat, the
  tunables and the C6 differences are in `docs/clawd-director.md`: read it
  before changing what Clawd does, and update it with the change.
- **Voxel World** (`src/voxel/`, the `vw` setting, off by default; S3 boards
  with `BoardCaps::voxel_world`, `VOXEL_SEEN` only where somebody has watched
  it run, else `VOXEL_UNTRIED`: INFO's `vw` 1 and 2): `voxel.cpp` decides when
  the world has the panel and feeds it the numbers, `voxel_panel.cpp` paints
  its strips, `voxel_wire.cpp` gets them to the panel over whatever bus the
  board's `display_hal_stream()` names (after a change to either, or to a
  board's `display.cpp`: `tools/voxel/wires.py`), and LVGL and the director stand still meanwhile. On a
  `VOXEL_UNTRIED` board `voxel_trial.cpp` (pure) switches the setting off at a
  start that finds the last one ended before the world had been shown for 10 s,
  so that a hang there isn't one for ever. A tap
  goes between it and the meters (`world_change*.c`, drawn from the widgets as
  `ui_measure()` finds them); so do button action 8 and, without touch, a
  double press of the main button (`voxel_swap()`, `main_press()`). The
  panel is only sent the strips it doesn't have yet (`world_sent.c`): whatever
  else draws on it while the world has it must call
  `voxel_panel_background()`, or a stripe of it stays for up to two seconds.
  With the setting off nothing may differ from a board without it. What Clawd does there
  is in `docs/clawd-director.md`. The renderer, `world*.c`, is plain C behind
  `world.h` and draws every pixel itself; `world_internal.h` is its map: one
  picture, step by step, and which file does what. What goes where on each size
  of glass is one table, `world_layouts.c` (the camera, the lines, how high the
  glow of the sky goes); the corners are `BoardCaps::corner_px`. The world writes
  no percentage: how much is used say the bars and rings, an empty track is 0 %
  and a use nobody knows has no track. Its clock is that of
  the meters, same font and place, so it doesn't move on a tap, and there is
  nothing under it. The sun and the moon each keep to a
  lane, and what is over each place (the sky of the hour, a hall's faint light,
  or nothing) is in its row of `PLACES` in `world_places.c`, with everything else
  there is to know of a place. Each place has a file (`world_home.c`,
  `world_city.c` …); how to add one, or a movement, a thing or a rule, is in
  `tools/voxel/README.md`. Every place leaves by one rule, said once above
  `stage_over()` in `world_internal.h` (what stands goes first, the furthest
  first, and only then the sky): no place has one of its own, and
  `tools/voxel/leaving.c` holds all of them to it. `world_scenes.c` has what happens at home on some laps: the concert,
  the ducks that follow him and the bug. One scene at a time, everybody walks in
  and out, and an alert ends it at once. `world_weather.c` has the snow (`wx`),
  `world_winter.c` what it makes of everything that stands there.
  `world_town.h` is the town his home grows into (`tn`, `wn`: `vg_town`,
  `vg_wear`) and the one place that says what is on its sign (`town_sign()`);
  the app counts, and `voxel_town.h` (pure) keeps the last in NVS, at most once
  an hour unless a century changes or good order does.
  `world_body.c` gives a Clawd his body, him (`world_clawd.c`) and the guests of
  the jazz club: it reads his side, his arms and his legs out of the official
  drawing, so an animation `gen.py` adds has its body without anybody drawing one.
  `world_sea.c` is the sea and what his ship does to it (the hull is never out of
  it), `world_clouds.c` the land and the heaps of cloud he flies over.
  The change between the two is one movement: `world_change.c` is what every
  such change has (the clock, Clawd, the land), `world_change_cards.c` how
  cards and bars go, `world_change_rings.c` how a round panel's columns do.
  Each thing is on one spring from the tap on: what is on both screens flies to
  its place there, what is on one only grows or shrinks where it stands. The
  numbers, which the world doesn't have, sink into the end of the fill they
  stand for (`sinks()` in `world_change_words.c`), on a round panel out to
  their ring and along it (`to_its_ring()`).
  Everything else waits for its end. An alert
  (`world_call.c`) has a clock of its own: the clock shrinks out of its way
  and grows back (on a round glass it stays), nothing in the world fades. After any change to what is drawn
  run `tools/voxel/matrix.py`, every panel in every state, and look at its
  pictures. What both cores touch for every pixel or block is `IRAM_ATTR`, and
  its large buffers come from `vg_alloc`, none are static. Its data
  (`world_data`, `world_town_data`) is made by the build out of the readable
  sources in [`tools/voxel/`](../tools/voxel/README.md), which also previews it
  and proves that a clean-up draws the same pixels.
- **Panel sleep**: `idle.cpp` owns the panel's brightness and fades it; when
  it is dark is decided by the pure rules in `display_sleep.cpp` (the idle
  timeout on battery, plus the app's `ds`: quiet hours counted down from
  `qs`/`qe`, or the BLE link gone for a while). Timings are in `idle_cfg.h`.
- **Meters**: `ui.cpp` draws only the meters, where `layout.cpp` says.
  `layout_compute()` derives every position and font from `BoardCaps`'
  width, height and `round_panel`: the largest of four tuned designs that
  fits, then shape rules (narrow, tall, short, round). Strings it sizes for
  are in `ui_text.h`. Never branch on a board or exact size; add a shape rule
  and a `test_layout` panel (`docs/porting/adding-a-board.md`).
- **Round meters** (S3 and simulator: `ROUND_SCREEN`, `ui_round.h`): a round
  panel from 466 px on has no cards. `ui_round.cpp`
  draws its two rings with the clock between their ends, two columns, battery, floor and word, `round_facts.cpp`
  (pure, `test_round_facts`) says what they show, and `ui.cpp` calls them where
  it would fill the cards. The places are `vg_dial()` in `voxel/world_dial.h`,
  the ones Voxel World uses, and the rings, the clock, the floor (`world_floor.c`) and the word are painted
  by the world's own code on every chip, so a tap between the two moves no
  pixel. After a change to either run `tools/voxel/round_meters.py`: 0 pixels
  may differ. Clawd may hide no text there: `round_room.cpp` moves the columns
  aside for his tall scenes and leaves out those that don't fit. Nothing is kept
  as a picture; invalidate only what changed, and
  no more than 32 places at once or LVGL draws the whole panel.
- **Codex (a trial)**: a `pv:"codex"` payload draws the Codex screen in
  `ui.cpp` (white bars, "Codex" pill); the Resets card is all in
  `draw_resets_card()`, its grid sized by `layout.cpp` `fit_resets()`. `signals` treats its numbers as a replay, so Clawd
  never reacts to them.
- **Flash budget**. The shared app must fit the family's smallest slot
  (3 MiB). A 4 MiB layout has one slot. DIY uses that layout on every
  controller. RGB panels disable Bluetooth updates even with two slots.
  Read [flash and Bluetooth limits](../docs/porting/adding-a-board.md#flash-and-bluetooth-updates)
  before changing a partition table or adding a driver. Use the packaged
  USB preset for initial setup. A raw family app cannot select hardware.
- **Updates over Bluetooth**. `ota_proto.cpp` handles frames, the receive
  window and ring (native `test_ota`). `ota.cpp` asks on the board
  first (CONFIRMING, decided by the pure `OtaGate` in `ota_proto`: a tap via
  `ota_ui_take_tap`, or a double press through `ota_button_press()` in
  `main.cpp`'s button handling, which takes every press while the question
  is up; `ask()` plays the chime outside the quiet hours),
  then does the flash work on
  the loop task (the BLE callback only fills the ring and asks for resends)
  and overrides `verifyRollbackLater`, so a new image stays pending until the
  owner's computer checks the board ID and version and sends ACCEPT
  within three minutes; `ota_ui.cpp` is the progress screen on
  `lv_layer_top` (serial `ota_ui <pct>|confirm|off` shows it, `ota_allow`
  allows a waiting update; in the sim too, which
  stubs `ota.h` in `boards/sim/ota_sim.cpp`). While the screen is up it
  takes every tap and button press (the director, both re-pair holds and
  the button actions skip them), stays
  in front of the screensaver face (`ota_ui_tick`) and keeps the panel lit
  through display sleep. `BoardCaps::rgb_panel` boards report no update slot
  (USB only) until one has been tested. Protocol: `docs/protocol.md`.
  A change to the GATT table bumps `GATT_REVISION` in `ble.cpp`.
- **Screenshots**: `screenshot.cpp` takes the snapshot for both the serial
  `screenshot` and Bluetooth. Over Bluetooth, the owner's SHOT frame on the
  OTA characteristic (`ble.cpp` routes `shot_is_op` frames) reaches
  `shot.cpp`, which encodes it (`shot_proto.cpp`, pure, native `test_shot`)
  and streams it from `shot_tick()` on the loop, adding no frame once
  `QUEUED_BLOCKS_MAX` of NimBLE's shared buffers are queued (the board's
  write answers and one-shot sends need the rest); the sim stubs it
  (`boards/sim/shot_sim.cpp`). Protocol: `docs/protocol.md` "Screenshots".
- **Sound**: `ding.cpp` synthesizes the one sound (a C#5 ding, mirrored by
  the desktop's `chime.rs`), played for an alert, a session reset, the
  update question and at boot; `chime.cpp` streams it through the ES8311, or
  straight to a plain I2S amp on a board with no codec (`es8311_addr` 0, the
  Core2), which can also pick the softer `DING_SOFT` envelope.
- **Clawd's frames** are text, one file per animation in `art/clawd/` (format
  in its README). `pack_clawd.py`, a pre-build script of every environment,
  packs them into `splash_animations.h` in the build folder; only
  `clawd_anim.cpp` includes it. They are the official frames: never draw or
  retouch one. Voxel World alone also has new movements, in `tools/voxel/moves/`,
  made from official drawings, with a new pose only where no official one exists,
  in the official proportions and colours; they never go into `art/clawd/` or
  onto the meters.
- **Generated, never hand-edited**: `font_*.c`. Regenerate with the
  `regenerating-firmware-assets` skill. The Voxel
  World's tables aren't in the repository: `pack_voxel.py`, also a pre-build
  script, has `tools/voxel/gen.py` make them in the build folder.
- **Tests**: `firmware/test/test_*`, native, run with
  `pio test -d firmware -e native`. Keep pure logic (parsing, signals,
  policy, geometry, synthesis) out of LVGL/Arduino code so it stays testable
  there.

**Check PSRAM at runtime.** `BOARD_HAS_PSRAM` enables family support.
`main.cpp` checks the available heap before allocating LVGL buffers, and
`screenshot.cpp` before taking a screenshot. C6 and the Sunton CYDs use internal memory. Boards
without PSRAM respond to `screenshot` with `SCREENSHOT_UNSUPPORTED`.

UI changes: check them yourself with the `verifying-firmware-ui` skill. The
simulator grid (`tools/simgrid/`, `docs/sim-grid.md`) shows every panel at
once from one script; the sim's controller mode behind it is
`src/boards/sim/sim_ctrl.cpp`.

## Critical gotchas

1. **No `#ifdef BOARD_*` in shared code.** Add a `BoardCaps` field, a HAL
   function or a per-board file instead (`docs/porting/capability-flags.md`).
2. **One Clawd on screen, ever.** Corner sprite, full-size sprite, performer,
   the round panels' Clawd on the line and the face are never visible
   together; beats wait for `mascot_away()` / `performer_visible()` / the
   face's drop before the next appears. `test/test_director` fuzzes the real
   director against fake actors and fails on any tick with two
   (`test/test_line`: with the real one of the round panels). Don't add a
   second creature (stale data dims the meters instead). In Voxel World there is
   still one *him* (`world_clawd.c`); the other Clawds there are extras: the band
   and the dancers of the jazz club, and the small ones who build the town, play
   ball with him in the first ages and fill the stands.
3. **"No data" is not a 0 % sample.** `signals` feeds only `ok && !rp`
   payloads to the rate ring and the reset detector; anything else makes the
   reset chime fire falsely.
4. **`board_init()` runs before `display_hal_init()`.** It brings up `Wire`
   and releases any IO expander or power rail gating the panel and touch.
   Skip it and they silently fail to probe (AMOLED-1.8, LCD-4, C6 1.8).
5. **Touch is read in one place**: each board's `touch.cpp`, through
   `touch_hal_read()`, called once per loop from `my_touch_cb`; the board owns
   the latched `touch_pressed/x/y`. Never read the controller elsewhere: a
   read is a full I2C transaction and concurrent readers consume each
   other's events.
6. **Touch axis swap/mirror is per board**, applied in that board's
   `touch_hal_init()`.
7. **Flush regions are even-aligned** by each board's `display_hal_round_area`
   (called from `rounder_cb`). Required on CO5300, harmless on SH8601.
8. **CO5300 cannot rotate in hardware.** Its MADCTL only flips axes; it can't
   exchange rows and columns. The AMOLED-2.16 rotates by CPU pixel remapping
   in `display_hal_draw_bitmap` (PARTIAL render mode, 480×40 strips) and
   forces a redraw on a rotation change (`display_hal_tick`).
9. **S3 memory**. Keep `board_build.arduino.memory_type = qio_opi` for
   stock S3 boards. The DIY S3 preset also supports modules without PSRAM.
10. **pioarduino platform, pinned** (`pioarduino/platform-espressif32`
    55.03.38-1): GFX Library for Arduino needs Arduino Core 3.x
    (`esp32-hal-periman.h`), which stock `espressif32` doesn't ship.
11. **Fonts need an LVGL 9 patch** after `lv_font_conv`, or they compile and
    render invisible (`regenerating-firmware-assets` skill).
12. **LVGL RGB565A8 is planar**: `w*h` RGB565 pixels, then `w*h` alpha bytes
    (`data_size = w*h*3`, `stride = w*2`). Icons over non-uniform
    backgrounds use it via `init_icon_dsc_rgb565a8()`; Lucide PNGs must be
    tinted white or they render invisible.
13. **RGB parallel panels need SRAM bounce buffers** (LCD-4):
    `Arduino_RGB_Display` DMA-scans PSRAM, so pass
    `bounce_buffer_size_px = LCD_WIDTH * 10`, and never call
    `getFrameBuffer()` after `gfx->begin()` (it builds a second panel and
    crashes). Voxel World writes into the frame buffer behind the panel's
    reading and counts on ten lines and one buffer (`Rgb` in `voxel_wire.cpp`). Set `rgb_panel` in its `caps.cpp`: the bounce-buffer refills
    stop while flash is written, so such boards take updates over USB only
    until a Bluetooth update has been tested on one.
