# Desktop app

Rust workspace, edition 2021. MSRV 1.88 for the library crates, 1.90 for
`clawdmeter-app`. Run everything from `desktop/`.

## Commands

```bash
cargo fmt --all --check
cargo clippy --workspace --all-targets --locked -- -D warnings
cargo test --workspace --locked
cargo clippy -p clawdmeter-app --target x86_64-pc-windows-gnu -- -D warnings   # Windows cfg check from Linux
cargo run -p clawdmeter-app -- --once     # sanity: real usage (idle source) → payload, no BLE
```

Linux build deps: `.github/actions/linux-desktop-deps/action.yml`.

**Tests must never run a real `systemctl`, `launchctl` or `reg`** against the
developer's machine: use the injectable `autostart::disable_legacy_with`.
The same goes for the computer's power settings (`powercfg`, `pmset`,
`systemd-inhibit`, the power-plan and IOKit calls): `keep_awake` tests run
over the fakes of its `Backend`, `plan::Plan` and `clamshell::Lid` traits.
GPUI UI tests use `gpui`'s `test-support` (`#[gpui::test]`); flashing hardware
is faked behind `FlashHardware`.

## Crates

- `clawdmeter-core`: pure logic. `config` (the `key = value` file, edited in
  place), `usage` (runs and parses `claude --output-format json -p /usage`: `Current session/week`
  lines, `Spend limit:` lines, the overage header, reset dates with an
  optional year; fixtures in `tests/fixtures/` are real or derived from the
  CLI source), `probe` / `oauth` (usage sources), `cadence` (when to poll),
  `backoff`, `selector` (which account is shown), `events` (tails
  `events.log`), `attention`, `payload`, `buttons` (device button actions,
  their config spelling and `k1`–`k3` codes), `rate`, `town` (how far the
  town of Voxel World has grown, `tn`/`wn`: every number in `PACE`, days in
  local time, one town for all Claude accounts, Codex not counted) and `history`
  (the timestamps, and nothing else, of Claude Code's `history.jsonl`, for the
  days before the app counted), `engine` (I/O-free state
  machine: `next_write` / `mark_written`), `autostart` (systemd / XDG /
  LaunchAgent / Run key, legacy-daemon detection + `disable_legacy`),
  `launch`, `platform`, `keep_awake` (the tray's "Keep awake with the lid
  closed": `Mode` is the choice, `off`/`1h`/`3h`/`7h`/`claude`/`on`, and
  `Keeper::run` decides when to hold from what it asks (`Wish`), the
  clocks and the battery, floor 20 %, resume 25 %; a timer's deadline or
  30 minutes with no newer `EngineStatus::claude_work_at` ends in
  `Status::Ended`, for good until the wish changes; a `Backend` per OS does the holding; `plan` is
  the Windows power-plan edit and `clamshell` the macOS lid flag, both
  recorded in `<state>/keep-awake-restore.json` before the change and
  healed on the next start; `heal` is skipped when the first tick holds,
  because clearing the macOS flag with the lid shut sleeps the Mac; a
  release that fails is retried on every tick. `Backend::check` answers
  `Standing`, `Lost` or `Unknown`: only `Lost` releases and re-takes, and
  a check that failed keeps the hold, for the same reason. A lid action
  someone else changed is theirs: never written back, shown as the
  backend's `caveat`. Retry waits run on `Instant`, not the wall clock.
  A power reading that fails is `None` and goes through `Readings`: the
  last good one stands in for `PATIENCE` polls, then it counts as on
  battery with no charge, which pauses).
- `clawdmeter-ble`: btleplug link. The manager and adapter come from one
  `Bluetooth` handle per runtime (`bluetooth.rs`). Sharing avoids leaking
  D-Bus connections on Linux and restarting CoreBluetooth on each reconnect
  on macOS.
  On a failed `adapters()` a throwaway connection checks whether a new one
  would fare better; only then, and if a retry on the same connection fails
  too (bluetoothd may just have come back), is the manager replaced and the
  loss counted. An adapter reading off is relisted on Linux/Windows and
  replaced only by a different one. The watcher reopens on either. Each
  link's notification forwarder stops when its `DeviceLink` drops (each
  holds a match rule, capped at 512 per connection). Windows clears the
  adapter's peripherals before each attempt; macOS never does (its clear
  cancels every tracked connection). Connects only to OS-known
  devices (custom service, or HID + exact name), or on macOS and Windows
  to the bonded board named by the cache; address cache (a failed connect
  drops it, except on macOS, where only a stale bond does: the app's Forget
  clears it there), REQ subscription, zombie-write breaker (a zombie link is
  disconnected before it's dropped), BlueZ trust, macOS stale-bond unpair
  via `blueutil`, bonded fallbacks (macOS: the cached CoreBluetooth
  identifier, a pending connect that completes once the board advertises;
  Windows: PnP / `CLAWDMETER_BLE_ADDRESS`).
  Each connect reads INFO (`DeviceInfo`: env, version, update slot), and the
  link check goes on asking for one that couldn't be read (`late_info`). `ota`
  has the update frames, replies and the sender's window (`Sender`);
  `Updater` (from `DeviceLink::updater`) sends an image over the link, its
  replies routed from TX by the forwarder; a write without response that
  stalls with the link up (CoreBluetooth stops signalling it may send) makes
  it send the rest with response. `--example ota -- <dist-dir> [env] [--with-response]`
  verifies a local release and confirms the boot without the app for hardware testing. After BEGIN the board answers
  CONFIRM and waits for a tap or press (`UpdateProgress::Confirming`,
  status `confirming`, the Flash step says "Allow the update on the board").
  `shot` and `Shooter` (from `DeviceLink::shooter`, when INFO's `shot`
  matches) fetch a screenshot the same way, its replies routed by the same
  forwarder, asking again when one arrives damaged (`--example shot --
  out.png` with the app quit).
- `clawdmeter-flash` reads `manifest-v3.json` (schema 2) and builds the preset
  list from firmware's `board_presets.def` and `legacy_boards.def`.
  The stable board ID selects a family application and USB preset.
  A blank board is matched by chip and available flash. Exact sizes rank
  first, and DIY stays in explicit custom setup. Respect the
  [preset layout](../docs/porting/adding-a-board.md#flash-and-bluetooth-updates)
  and the live BLE INFO slot. Extra physical flash cannot turn a
  single-slot layout into an OTA-capable device.
  `delivery::Firmware` checks asset sizes, SHA-256, chip, application marker
  and embedded digest. For USB it also checks the partition table and preset
  record. espflash writes the boot prefix around NVS, the application at
  0x10000 and the preset sector, leaving the spare slot untouched.
  The release catalog is trusted via the configured GitHub repository or
  explicit local selection. Checksums verify integrity, not publisher identity.
- `clawdmeter-app`: the `clawdmeter` binary. Tray (`tray/`, ksni on Linux;
  on macOS the menu is one AppKit panel, `tray/mac_menu.rs`, put into
  muda's NSMenu: the device's home screen, a reload button in its corner,
  and a footer with Open Clawdmeter and icons for an update (`tray::
  update_offer`: while the app is behind, its update, to the Update page,
  when the sidebar would announce it, else nothing; once the app is current,
  the board's firmware, to Flash; the Linux/Windows item does the same), the computer's chime (switches `desktop_chime` like
  the Overview; the Linux/Windows item "Chime on this computer" is the
  same switch), Settings
  and Quit. The panel's buttons set
  `mac_menu::take_actions` flags for the tick; the panel itself isn't
  clickable. Its content is `tray/header.rs`, and `--example tray_header --
  <dir>` renders it to PNGs. Icons are the window's bundled Lucide SVGs,
  through resvg, as template images. Linux and Windows list native items;
  muda inserts and removes by position, so the tray never edits the item
  set but builds a new menu when `tray::MenuShape` changes; their ids are
  fixed strings (`"open"`, `"quit"`, …), so a click still matches after a
  rebuild. `Items` is per platform: on macOS the menu and the panel, plus
  the one native part, the "Show on device" submenu between the panel's
  body and its footer (muda appends it, then `MenuHeader::install` puts the
  body at index 0 and the footer at the end; muda never inserts or removes
  there, since it counts positions without the panel, so a change in the
  accounts builds the whole menu again). That submenu (`device_menu`,
  `device_choices`, ids `device-auto` / `device-<index>` into
  `Settings::accounts`, title "Show on device: <choice>") is on every
  platform with two or more accounts (`MenuShape::device_accounts` on
  Linux/Windows); a pick saves `device_account` through `write_settings`,
  like the chime. "Keep awake with the lid closed" (id `keep-awake`) is a
  native submenu built the same way on every platform (on macOS the second
  native part, after that one): one check item per `keep_awake::Mode`,
  ids `keep-awake-<config value>`. A pick saves `keep_awake`, and for a
  timed choice `keep_awake_until`, the same way. Its title is the choice
  plus `Status::note` and `Left::note` ("…: For 3 hours (paused, battery
  at 18%, 2 h 41 min left)"). `sync_keep_awake` runs every tick: it hands
  the thread `EngineStatus::claude_work_at` (the newest sign of Claude
  working: now while a turn runs, else the last prompt or tool event or
  usage rise; any change of it is work, and a point of a rise for each
  probe since the last reading is the probe's own, `UsageMark`), and saves `off` once the thread reports
  `Ended`. A pick of the choice already on starts it over
  (`Handle::pick`). The
  engine is only read: keep awake adds no poll or probe and moves no
  cadence (`a_keep_awake_change_polls_nothing`). A choice that can't be
  saved still stands for the run (`keep_awake_after_reload`).
  `StatusSnapshot::spend` marks a spend-capped account, drawn as one Spend
  meter in the panel, the rows and the Overview),
  window (`ui/`), `daemon.rs` (drives the engine on its own thread: 0.5 s
  tick, config re-read every 5 s and on `Command::ReloadSettings`; saves
  the board's INFO as the firmware record on connect; runs a Bluetooth
  update on `Command::UpdateFirmware`, with no payload writes while it
  streams. Reconnect is pinned to the original peripheral key.
  `confirm_restart` checks INFO for the expected preset and version before
  sending ACCEPT (0x05 and the board ID) to the encrypted OTA characteristic.
  It retries lost replies for up to 180 seconds. The update completes only
  on ACCEPTED (0x87), after the board commits the profile and boot slot. A
  board that already ran that version also needs explicit acceptance
  before the Flash page reports a reinstall),
  `hooks/` (`clawdmeter hook alert|clear|event` and the settings.json
  installer), `ipc.rs` (single-instance lock, status file, command queues,
  window lock), `onboarding.rs`, `boards.rs` (names, buy links,
  illustrations), `chime.rs`, `keep_awake/` (the thread that runs the core
  `Keeper`, owned by the tray, so `--daemon` has none; one backend per OS
  behind `cfg`: `linux.rs` a logind `handle-lid-switch` lock plus the
  desktop's suspend inhibitor, `windows.rs` the power plan through powrprof,
  a power request and a hidden window that restores on `WM_ENDSESSION`,
  `macos.rs` the root domain's `kPMSetClamshellSleepState`, an idle
  assertion and an `atexit` hook for AppKit's own exit. On Windows and
  macOS each hold also starts a guard, `clawdmeter keep-awake-guard <run>`:
  a child in its own process group that waits on a stdin pipe and restores
  when the app dies without dismissing it, if the restore record still
  names that run (`Backend::heal_for`: the owner is read with the record
  it acts on). The app's heal, hold and release and a guard's restore
  each run under `<state>/keep-awake-restore.lock` (a bounded wait, so a
  stuck holder can't hang quit); the macOS renew re-saving its own run's
  marker doesn't need it. The Windows and macOS halves can't be run from Linux, so
  check them on hardware when changing them; the macOS half can at least be
  clippy-checked from Linux in a scratch crate that copies the `keep_awake`
  modules, since only ring's C build stops the real cross-check).

## Running

- Modes: no args = tray app (logs to `<state>/daemon.log`); `--daemon`
  headless; `--once` (poll + print payload, no BLE); `--window [PAGE]
  [--manifest PATH]`; `--ports`; `--info PORT`; `hook MODE [event]`;
  `screenshot [OUT]` (appends `screenshot <id>` to `app-commands`; the
  tray hands it to the daemon as `Command::Screenshot`, which saves the
  board's screen as `<state>/screenshot-<id>.png` (`ipc::shot_file`: the
  app writes only in its own dir) and reports under `screenshots` in the
  status file, where the command waits for its id, then moves the PNG to
  OUT; payload writes wait for its first 10 s; a developer tool for checking
  UI without a cable).
- Env: `CLAWDMETER_LOG`, `CLAWDMETER_NO_TRAY`, `POLL_INTERVAL`,
  `CLAUDE_CONFIG_DIR` (default account), `CODEX_HOME` (the default Codex
  account), `CLAWDMETER_BLE_ADDRESS`,
  `CLAWDMETER_DECORATIONS`, `CLAWDMETER_BUTTON_LAYOUT`,
  `CLAWDMETER_DEMO_FIRMWARE_UPDATE` (debug builds: pretend that firmware
  release is out and the board older, for the tray's update icon),
  `CLAWDMETER_DEMO_USAGE=1` (debug builds: the tray shows made-up usage,
  the same on every OS; with the pace marker on, `--example tray_header`'s
  `compare` render matches it, for side-by-side screenshots).
- State lives in one dir, `~/.config/clawdmeter/` (Windows:
  `%LOCALAPPDATA%\Clawdmeter\`): `config`, `events.log`, `attention`,
  `clear-<sid>`, `ble-address`, `daemon.log`, `usage-blocks.json`,
  `town.json` (written only when the town changes, from the first board that
  can draw it on, and only while the `Date` of the usage endpoint's answers is
  within a day of this computer's; while `voxel_world` is off neither it nor
  Claude Code's `history.jsonl` is opened, `KeptTown::follow`; a damaged one is
  kept as `town.json.damaged`, a later version's is left alone),
  `firmware-update.json` (the window's Bluetooth update request), app
  state and locks.
- Config keys: `config_dirs`, `codex_dirs` (Codex homes; absent = the
  discovered default, empty = none: `Settings::apply_codex_default`),
  `device_account` (the account the device shows, from the Overview's
  drop-down, `ui/overview.rs` `account_control`, or the tray's "Show on
  device" submenu, or a board button set to `next-account`; both menus
  list `Settings::accounts` and show with two or more; absent or `auto` =
  the selector's pick, "Most recent". Removing the account on the
  Accounts page clears it. With two or more accounts every data payload
  names the shown account as `an` (`payload::account_name`, `~/…` under
  `Engine::set_home`) and marks the selector's pick `al:1`, so the board
  shows it ("Auto: …") after a switch and every few verbs, and starts its
  rate math over on another account's real numbers. `Engine::shown_choice` uses it while it's a listed folder with a
  reading (a dead Codex sign-in drops it) whose last 3 polls didn't all
  miss, else the selector's pick (which
  keeps running underneath, and can be the chosen account itself). A miss
  or two never moves it, as a miss never moves the automatic choice. A switch
  to numbers read earlier goes out at once as an `rp:1` replay, even while
  stale (once, so the board shows the app's account), and so does a
  reconnect's resend of an account the board last had only as a replay
  (`polled_account`); a switch made by that account's own fresh poll is a
  poll, as automatic switches always were. A change of `al` alone (the
  same account picked another way) goes out like a device setting, never
  while stale (`mode_changed`; the next poll or alert carries it). The app's rate tracker starts
  over on another Claude account's numbers (`rate_account`), and the board
  does the same from `an`; firmware without `an` still reads another Claude
  account's next real poll as a reset (a drop over 5 points) or heavy use,
  as automatic switches always did there. Known gap: the shown account's cadence follows every account's
  prompts, so a chosen account with a window running is probed as often as
  every 2 min while another account works),
  `poll_interval`, `heartbeat_interval`,
  `reset_chime` and `alert_chime` (device chimes; the old `chime` / `beep`
  keys are read when these are absent), `desktop_chime` (the same ding on
  this computer via rodio, ALSA on Linux), `keep_awake` (`off`/`1h`/`3h`/`7h`/`claude`/`on`,
  default off: the tray's submenu, read by the tray only; `on` is Forever)
  and `keep_awake_until` (a timed choice's end, unix seconds, written with
  it and removed under any other choice), `clock`, `liveliness` (1–5,
  default 3: the Device page's Animation silliness slider, sent as `lv`),
  `attention_anim` (`off`/`10s`/`30s`/`2m`, default `2m`, sent as `aa`
  seconds), `pace_marker` (default off, sent as `pm`), `voxel_world`
  (`true`/`false`, default false, sent as `vw`, and only to a board whose INFO
  has `vw:1`: `Engine::set_voxel_board`; `2`, a board nobody has tried it on,
  counts as none. The Device page offers it only for such
  a board, live from `StatusSnapshot::device_voxel`, else from
  `FirmwareRecord::voxel`; its label is `ui/voxel_world.rs`), `voxel_weather`
  (`off`/`random`/`snow`, default `random`, sent as `wx` 0–2 to the
  same boards; on the Device page while Voxel World is on), `reset_time`
  (`countdown`/`time`/`both`, default `countdown`, sent as `rt` 0–2; with
  `clock` off and `rt` 1 or 2, or a board that can draw Voxel World (on or off, so the time
  isn't gone while he leaves it), the time goes as `lt` with the host's `tf`,
  not `t`, so the title stays "Usage"; a daylight-saving change before a
  reset goes as `so`/`wo`, the minutes the clock moves), `screensaver`
  (`off`/`2m`/`5m`/`10m`/`30m`, default `10m`, sent as `ss` minutes) and
  `tap_face` (default on, sent as `pk`), both on the Device page,
  `display_sleep` (`off`/`quiet`/`computer`, default off, sent as `ds` 0–2:
  when the device's panel goes dark on its own) with `quiet_from` and
  `quiet_to` (`HH:MM`, default `23:00` and `07:00`: the quiet hours, sent
  with `ds:1` as `qs`/`qe`, the minutes until they next begin and end in
  the host's local time, `payload::quiet_countdown`, counted afresh on
  every write; on the Device page each end is an hour and a minute field,
  typed or stepped with their arrows, the minute by 5),
  `rotation` (`auto` or
  `0`–`3`, unset by default, sent as `ro` = -1 or the quarter turns only once set,
  so an unset app never overrides the board; the Device page offers exactly the
  board's `BoardInfo::orientation` (turns mask + Auto source, checked against
  `board.h` by `orientation_matches_the_firmware`) and says when the saved value
  isn't one of them), `menu_bar_usage`
  (default off; macOS only: the higher of the session and weekly
  percentages as the status item's title, `tray::menu_bar_title`, then
  Fable's % under `StatusSnapshot::fable_label`'s rule, without its name,
  "91% · 100%"),
  `button_primary`
  (default `space`), `button_secondary` (default `shift-tab`) and
  `button_pwr` (default `brightness`): `none`, `space`, `shift-tab`, `tab`,
  `enter`, `escape`, `brightness`, `next-account` (code 7: the board sends
  `{"next":true}` on TX, `DeviceEvent::NextAccount`; the daemon reads the
  config, saves `Engine::next_device_account` (the next of the drop-down's
  choices, most recent first, passing over an unreadable account and one
  the device would show the same, `an` and `al`, or only `an` while stale)
  through `write_settings`
  and reloads at once, so it works headless too), `world-meters` (code 8:
  the board goes between Voxel World and the meters by itself; offered while
  `voxel_world` is on for a board that can draw it), a media key (`play-pause`,
  `previous-track`, `next-track`, `volume-down`, `volume-up`, `mute`) or a
  shortcut, modifiers and a key joined by `+` with an optional `hold`
  (`ctrl+shift+m`, `super+alt+k`, `ctrl+space hold`; `tap` marks one
  that would read as a preset, `space tap`). `clawdmeter_core::buttons` has
  the grammar, the key table and the keystroke→HID mapping; sent as
  `k1`/`k2`/`k3`. The Device page's Controls field draws a keycap per button
  the board has, in the order and under the names in `BoardInfo.buttons`
  (checked against the firmware's `caps.cpp`, as is `pwr_button`); a
  keycap opens its editor underneath, which records a shortcut from the
  next key press.
  `theme` (`system`, the
  default, or `solarized`: the OS-following themes in `themes::FOLLOWING`; a
  preset id from `themes::PRESETS`; or `custom`; the old default
  `clawd` and unknown values read as `system`) and `color_<token>`
  (`rrggbb`, no `#`; the custom theme's colours, all twelve written once it
  has been chosen, which is how it knows not to start from the current theme
  again); the chosen palette's
  first eleven colours are sent as `th` and the twelfth, `color_fable` (the
  Fable overlay; each preset has its scheme's own purple), as `fc`
  (`Settings::colors`; System resolves to
  Dark or Light, Solarized to Solarized Dark or Light, by the OS appearance,
  `platform::AppearanceWatch`: the xdg-desktop-portal `color-scheme` over
  D-Bus, macOS `AppleInterfaceStyle`,
  Windows `AppsUseLightTheme`; portal "no preference" is GNOME's light
  default, unreadable = Dark. A background thread keeps it (Linux: one read,
  then the portal's `SettingChanged` signal; macOS polls every 10 s, Windows
  every 2 s), so neither the daemon's runtime nor the UI thread blocks; the
  window watches only while the Device page shows; the
  daemon hands changes to `Engine::set_appearance`, which sends them like any
  device setting), `claude_path`,
  `release_repo`, `update_check`, `skipped_update` (the app release tag the
  Update page was told to skip), `skipped_firmware` (the firmware release
  the Overview's "Skip this update" quiets: no nudge there and no Flash
  badge; the Device page and the tray menu still offer it. Only a plain
  version, `release_tag`, is nudged about or saved, since it comes from the
  release's manifest), `onboarding_done`, `alert_on` (alert kinds
  the daemon lets through: the hook records `k` from `hook_event_name` /
  `notification_type` and `engine.on_attention` drops the rest; default all
  but `idle`).
- Launch paths (`clawdmeter-core::launch`): hooks and Start at login write a
  stable path (`$APPIMAGE`, the Nix profile link, else `current_exe`). Under
  an AppImage, hooks run a copy extracted to `<state>/appimage/` (renewed when
  the AppImage changes) so hook events don't FUSE-mount it; Start at login
  keeps `$APPIMAGE`. Installs refuse paths that won't survive (macOS disk
  image or AppTranslocation, Windows temp/zip folders), and existing entries
  pointing there show as stale.

## Usage sources

Per account (`probe.rs`, `oauth.rs`):

- **Probe**, only while the account's 5-hour window is known to be running:
  `claude -p --model haiku --output-format stream-json --verbose
  --no-session-persistence --strict-mcp-config --tools ""`, hooks and auto
  memory off, cwd = state dir. It reads the `rate_limit_event` headers.
- **Idle source** otherwise, and on a probe miss unless backing off:
  `GET https://api.anthropic.com/api/oauth/usage` with the account's OAuth
  token, read-only, User-Agent `clawdmeter/<version>`. Token lookup: on macOS
  the Keychain first (`Claude Code-credentials`, plus
  `-<sha256(config dir)[..8]>` for a non-default dir, as Claude Code names
  it), then `<config dir>/.credentials.json`; the first unexpired token wins.
- **Clawdmeter never refreshes the token.** On an expired or rejected token,
  or none readable, it falls back to `claude -p /usage` (Claude Code
  refreshes its own token, and that doesn't start a window), under the same
  backoff. Neither `claude` call runs in a listed folder that doesn't exist
  (the CLI would create it; `probe::cli_may_run`, `~/.claude` exempt): the
  daemon tells the engine (`set_missing_folders`), which plans the idle
  source for it, on its cadence and backoff. The endpoint still answers from
  a Keychain token; an expired or refused one stays that error (a refused one
  backs off), and none reads as signed out. A relative folder in the config
  is under home.
- **The probe must never start a window** (owner's rule). `choose_source`
  allows it only when the last known five-hour reset is more than 5 min away,
  or a prompt/tool event from that account came after it, within 5 h
  (events.log carries the config dir, from the hook input's
  `transcript_path`). A window that ends with no activity since becomes
  "not started" with no call. Anything uncertain (first run, unattributed
  activity, near a reset) uses the idle source, which sends no message.
  Spend-capped accounts always use the idle source, and so do accounts with
  no 5-hour limit.
- **No 5-hour limit** (e.g. verified Ultra, formerly Max 20x): the endpoint
  answers `"five_hour": null`, where an account with the limit and no window
  running gets `{"utilization": 0, "resets_at": null}` (`usage::SessionLimit`).
  Only the endpoint can tell: a probe answer without `five_hour` makes the
  same poll ask the endpoint, never `/usage` (while it's backing off, has no
  readable or unexpired token, or misses, the answer is kept as not started,
  so the probe waits for the next prompt; any miss, a refused token included,
  still backs the account off), and `/usage` drops the session line when no window runs,
  so it leaves `Unknown` and `AccountState::record` keeps the last answer. A
  missing `five_hour` key is `Unknown` too; `record` makes a reading with a
  session window `Applies` (the parsers leave it). An `Absent` answer while
  the last reading's window still runs is taken as `Applies` once: the next
  answer confirms it, so verifying an account costs one poll. The payload is
  `acct:"week"` with `s`/`sr` left "not started" for older firmware; the
  Overview, tray and device drop the session meter, `session_pct()` is the
  week (the selector follows it; before any rise it compares it with other
  accounts' session %, as it does spend %), and the weekly reset wakes the
  account.
  When `meter_kind()` changes (session, week, spend) the selector forgets
  that account's last value, and the rate tracker starts over if it's the
  shown one, so the jump is never a rise.
  The plan name (`planDisplayName`, `rate_limit_tier`) isn't used: an
  unverified Ultra account still has a temporary 5-hour limit.
- **Fable's weekly window** (`UsageReading::fable`, sent as `wf`): the
  endpoint's `limits[]` `weekly_scoped` row scoped to the model named
  Fable, the `/usage` line `Current week (Fable)`, or the probe's
  `seven_day_overage_included` window (Claude Code's "Fable limit"; Haiku
  answers rarely carry it). A probe reading without it keeps the last one
  (`probe::carry_models`, rolled over like `not_started`'s weeks); nothing
  asks the endpoint for it. Its number shows under one rule,
  `StatusSnapshot::fable_label` (beside a weekly reading, a real 0 %
  included; never Codex or spend): the Overview's Weekly reset line, with an
  (i) whose hover explains the strip (`overview::FABLE_TIP`), the macOS
  panel's (no hover text), the Linux/Windows Weekly row, the tray icon's
  tooltip and, with `menu_bar_usage`, the menu-bar title.
- `claude` is found via `claude_path` → `PATH` / install dirs → the newest
  Claude-desktop-bundled build (`<userData>/claude-code/<version>/<hash>/claude`;
  verified on Linux, the macOS/Windows paths come from the desktop app's code
  and Electron's userData locations). With no `claude` there's no probe: the
  endpoint is polled every 12 min, window or not.

## Codex accounts (a trial)

`clawdmeter-core::codex`. A Codex home (`$CODEX_HOME` or `~/.codex` with an
`auth.json`, found by `Settings::load`; others added on the Accounts page,
whose picker sorts a folder with `auth.json` into `codex_dirs`) is an account
keyed by its path, beside the Claude config dirs. Without one nothing Codex
runs or shows (bar the Accounts page's trial note).

- **Source**: `GET chatgpt.com/backend-api/wham/usage` with
  `tokens.access_token` / `tokens.account_id` from `auth.json`, 30 s
  timeout (the endpoint is slow; a short one hands every poll to the
  fallback). **Never refreshed**: an expired JWT (`exp`) isn't sent
  (`TokenExpired`), a 401/403 is `TokenRejected` (backs off on the ladder);
  both are no data, never the log. A 429 parks it for its `retry-after`,
  saved with the Claude blocks ("paused by OpenAI").
- **Account limit only**: the top-level `rate_limit`, never
  `additional_rate_limits` (per-model buckets such as Spark). Windows are
  classified by length (`codex::classify`: 4–6 h session, 6–8 days week),
  never by `primary`/`secondary`. No 5-hour window = `SessionLimit::Absent`
  (`acct:"week"`).
- **Session-log fallback** on a transient miss: the newest
  `limit_id:"codex"` `rate_limits` record in the two newest
  `sessions/YYYY/MM/DD/` folders, refused when over an hour old or when a
  window has reset since, or not newer than the endpoint's last answer
  (`codex::reading_from_log`; `CodexCache` remembers it). It rides as a
  `Polled` with `idle: false` and the miss in `idle_miss`, so the endpoint
  still backs off.
- **Reset credits**: `rate_limit_reset_credits.available_count` is the count
  held. `wham/rate-limit-reset-credits` (expiries of `available` ones) gives
  their dates, fetched hourly or when the count changes (`CodexCache`, carried through the daemon's Codex
  task). Read-only; nothing ever consumes a credit. A credit that expires
  after the endpoint's last answer leaves the dates and the count, on a
  kept reading (`ResetCredits::at`, in the payload and the status
  snapshot) and on a session-log reading (`CodexCache::last_known`). A
  board already showing stale gets no writes, so it keeps its last dates
  until data returns. Every surface shows them under one rule,
  `StatusSnapshot::shown_resets`.
- **Engine**: `begin_codex_poll` / `on_codex_results`, a track of its own
  (`codex::due_at`: shown 5 min, others 10 min, a reset or refresh sooner,
  never within 2 min, backoff honoured) on its own blocking task, so a slow
  call never holds up Claude's poll; Claude's plan, probe rules and cadence
  never see a Codex dir. The results join `PlanSelector`, but through
  `choose_preferring`: before any rise a Claude account is shown over a
  Codex one whatever the %, so Codex takes the device only when its own
  meter rises (or it's the `device_account`). Codex readings never feed the rate tracker (the mood is
  Claude's). A Codex sign-in failure (none, expired, refused) drops that
  account's reading, so it leaves the choice, and counts toward "every
  account logged out" (`codex_signed_out`).
- **Payload**: `Provider::Codex` adds `pv:"codex"`, `rc` and `rx` (each
  held credit's local expiry date, ≤ 10; both absent when unknown; a write
  over 500 bytes drops the dates past the six the device shows,
  `payload::RX_DEVICE_MAX`, then `tn` with `wn`, `wx` and `vw`, before the alert text), and
  never `wf` or `fc` (Fable is Claude's; `Payload::from_reading_in`,
  `Engine::next_write`), so no Fable strip on a Codex screen. The
  Overview and tray label the main meter "Codex" and draw it neutral; the
  Overview's Resets expire card lists the dates as chips, like the device
  (`ui/overview.rs` `resets_card`, at most two rows), and so does the macOS
  tray panel in the second meter's place (`tray::header::Resets`, one row
  of `RESET_CHIPS` through the same `reset_chips`); the Linux/Windows menu
  has one `resets_row` line.

## Cadence and backoff

- With a window known to be running: a prompt on the shown account polls now,
  then every 3 min while working; ~10 s after a Stop; 5 min with no hooks, or
  between a Stop and 10 quiet min; 15 min after that. Other accounts every
  10 min (`cadence.rs`).
- With no window known (or before the first reading, or without `claude`):
  the idle source every 12 min, not sped up by prompts; a known reset wakes
  the account once.
- No account is polled twice within 2 min, whatever asked (prompt, Stop,
  device REQ, tray "Refresh now").
- Backoff (`backoff.rs`, idle source only): a 429 parks the account for
  exactly its `retry-after`; other transient misses (no 429 header, offline,
  `/usage` printing no `Current …` lines, timeouts) park it 10 → 20 → 30 min,
  reset when the idle source answers. Nothing bypasses it (Refresh now, device
  REQ and prompts included); the probe is a separate path and stays allowed.
  Its answers don't end a pause that's still running; once it has run out
  they clear its strikes, unless the endpoint missed again in that poll.
- Calls during a block make the server lengthen it (589 → 1353 → 2721 →
  3600 s seen), so blocks are saved to `<state>/usage-blocks.json` and
  restored at start-up (`--once` honours them too). Only 429-type misses
  persist (`Backoff::throttled`), until they run out or the idle source
  answers; probe misses and answers don't touch them. The Overview and
  Accounts pages say "Usage paused by Anthropic until HH:MM"; a parked shown
  account keeps its last values.
- Heartbeat replays (`rp:1`) every `heartbeat_interval` (60 s) keep the
  firmware's 90 s `DATA_FRESH_MS` open and stop after 3 consecutive misses,
  so the device shows stale. **A failed poll is never a zero.**

## Window and UI

- **One window, one process.** GPUI 0.2.2 ends its event loop when the last
  window closes on Linux/Windows, so the tray process never runs GPUI: the
  window is a `clawdmeter --window [PAGE]` child process.
- `ui/app.rs` is the root: a sidebar (Overview, Device, Flash, Accounts,
  Hooks, Settings) or the setup wizard (`ui/setup.rs`) filling the window.
  `Page::Update` has no sidebar item: the "Update available" pill
  (`widgets::update_pill`) in the footer and beside the Settings heading
  opens it.
  Pages are `crate::Page`; `Page::parse` also accepts the old
  `background`/`flasher`/`status`/`alerts` names.
- The window saves settings through `ui::settings::write_settings`, which
  also queues `settings-changed` on `<state>/app-commands`; the tray (it
  takes the queue every 200 ms) forwards it as `Command::ReloadSettings`, so
  a device setting goes out within about a second. `Engine::next_write` sends
  a changed `lv`/`aa`/`pm`/`vw`/`wx`/`rt`/`ss`/`pk`/`ds`/`ro`/`k1`–`k3`/`th`/`fc`, new quiet hours or clock format (`tf`, off
  included) at once, unless the numbers are stale (then it waits for the
  next good poll).
  The 5 s re-read stays for hand edits and `--daemon` without a tray.
- Only one window process runs (`<state>/window.lock`). The tray, or a second
  `--window` launch, appends `show <page>` to `<state>/window-commands`; the
  window switches page and raises itself. Child views ask for another page by
  emitting `ui::Navigate`.
- Nothing competes for the serial port: the flasher (`ui/flasher.rs`) touches
  USB only while on screen (`set_active`), the Device page probes only while
  shown, and the sidebar locks while a board is being written.
- App updates (`ui/update.rs`, `Page::Update`): when the update check's tag
  (every 6 h, an hour after one that couldn't reach GitHub:
  `release::UpdateCheck`;
  `StatusSnapshot::app_update`, or the check's cache file with no tray) is
  newer than a release build's version, the sidebar footer shows "Update
  available" until that release is skipped (`skipped_update`; a later one
  is announced again). It opens the Update page, which the same pill
  beside the Settings heading opens too, a skipped release included:
  the notes of every release up to the new one (`release::release_notes`,
  Markdown drawn as headings, bullets and text), the download, "Skip this
  update" and a link to the release page. The download takes this install's
  package to `~/Downloads` (`release::fetch_app_package`; the package only
  where installing it replaces the running copy, `AppPackage::for_install`:
  `.dmg` from `/Applications/Clawdmeter.app`, `.msi` from its install
  folder, `.deb` for a `/usr/bin/clawdmeter` that dpkg lists as its
  package's, AppImage under `$APPIMAGE`; on x86_64 Linux the button is a
  menu of the `.deb` and AppImage instead, `AppPackage::for_linux`, with the
  detected one marked "This install"), fetched in 2 MB range requests
  that are asked for again from the byte reached when one fails or stalls
  (ureq has no idle timeout, only a cap per body), checks it against the
  release's `SHA256SUMS`, marks it as
  downloaded (macOS quarantine, Windows `Zone.Identifier`) and opens the
  installer (a `.deb` or AppImage is shown in the file manager). The mark
  makes Gatekeeper and SmartScreen treat it like a browser download: the
  builds aren't notarized or signed, so the user approves each update (Open
  Anyway / Run anyway). A verified copy already in the folder is reused as
  it is. Other installs get a button to the release page. Builds without
  `CLAWDMETER_VERSION` are never offered one, nor is a prerelease whose own
  tag is published (the check stores that tag), and with `update_check` off
  nothing is announced. Off screen the page re-reads the status and config
  every 5 s, not every tick. The demo's `--app-update`
  shows each download state with made-up notes (`linux`, `linux-menu`: the
  Linux menu closed or open); clicking Download there fetches for real.
- Bluetooth updates on the Flash page: with a connected board whose INFO
  says it takes updates (`StatusSnapshot::device_ota`) and an image for its
  env, the Connect step leads with "Update over Bluetooth" ("Update your
  board", USB second; Page mode only).
  Its button offers an update or a reinstall (`release_offer`); a board
  running something newer than the release, or a local build (`dev`), gets
  no button, only a line pointing to USB (an older release may predate
  Bluetooth updates).
  Bluetooth requires the exact preset slot size and an eligible v2.9.0,
  v2.9.1, v2.9.2 or shared v3 source. Both the window and tray check the target,
  and reconnection must report the expected board and firmware version.
  Only the unchanged application is downloaded for `Via::Bluetooth`.
  Install writes the app image to
  `<cache>/firmware-update/` (emptied first: one image at a time), leaves
  `firmware-update.json` (with an `id`) and
  sends `firmware-update`; the tray hands it to the daemon. The Flash step
  follows `StatusSnapshot::firmware_update` for that `id` (Cancel, until the
  board is checking the image, sends `cancel-firmware-update`) and says so if
  nothing picks it up within 15 s (`--daemon` reads no commands) or the
  update vanishes from the status for 45 s. A window opened mid-update
  follows the running one (`adopt_running_update`). A board with a slot
  but a newer `otav` (`device_ota_slot`) is told to update the app first.
  Older firmware (no INFO) gets a line
  about installing over USB once; a single-slot board, "USB only". The
  Device page names the board and version from INFO while it's connected
  (not "last detected") and adds an "Updates over Bluetooth" pill; its
  Update firmware button opens the Flash page. A failed install shows its
  reason on the Flash step (USB or Bluetooth).
- The wizard reuses the flasher (`FlashMode::Setup`: no step header,
  up-to-date boards can skip) and the Hooks page
  (`SettingsView::show(Page::Hooks, embedded)`). First run = no
  `onboarding_done` and no cached BLE address; the tray then opens the window
  on `setup`.
- Look: neutral greys in the Claude desktop app's family (`ui/theme.rs`);
  Clawd orange only for Clawd and primary actions; notices are neutral unless
  they report a problem.
- Window frames (`ui/decorations.rs`): native wherever the platform draws one
  (macOS/Windows, X11 WM, Wayland xdg-decoration on KDE/Sway/…). On a Wayland
  compositor without xdg-decoration (GNOME) the app asks for client
  decorations and `ui::chrome` draws an Adwaita-style header bar. gpui 0.2.2
  reports "server" even with no decoration manager, so
  `decorations::wanted()` probes the Wayland registry itself.
  `CLAWDMETER_DECORATIONS=client|server` overrides. The bar's minimize,
  maximize/restore and close buttons follow GNOME's `button-layout` (sides
  and order), live: `platform::SettingWatch` follows it on a background
  thread (one read, then `SettingChanged`, misses retried like the
  appearance watch's), started before GPUI for client decorations or any
  Wayland compositor (one offering server decorations may still answer
  client-side); a window asking for client decorations waits up to 250 ms
  for the first answer, else opens with GTK's default,
  `menu:minimize,maximize,close`, and the root's 500 ms poll redraws when
  it changes. `CLAWDMETER_BUTTON_LAYOUT=<layout>` overrides it (reference
  screenshots; empty = unset, `:` = no buttons).
- Board art is bundled by `ui::Assets` and drawn with
  `img(board.illustration())`. Use `img()`, not `svg()`: `svg()` renders a
  monochrome mask, `img()` renders the SVG through resvg in full colour.
  `boards::tests` checks the board table and asset registration. New boards:
  `porting-a-board` skill.
- `ui/voxel_world.rs` is the Voxel World checkbox: a stone block to tick, the
  name and a picture that goes from a board's flat screen to Clawd's block
  world and back. `scene.rs` under it draws one instant, with no GPUI and no
  clock: `Moment::at` runs from 0 (off) to `LONG` (on), unticking runs it
  backwards, so a click halfway turns round without a jump. The block has its
  own `tick`, as a checkbox must answer at once. `raster.rs` fills quads with a
  depth for every pixel (in up to four bands at once: about 6 ms at two pixels
  to a point), `art.rs` reads `art.txt`, which
  `tools/voxel/switch_art.py` takes from the renderer's drawings (Clawd: the
  official happy jump, nothing drawn here; `--check` says whether it is up to
  date). The view asks for frames only while it changes and is on screen; the hen
  steps on the redraws the page's own tick makes, in the active window only.
  Each picture is a `RenderImage`, and the old one goes two frames later: GPUI's
  atlas uploads as it presents and panics when a picture was dropped before that.
- **GPUI gotcha:** don't `observe_window_appearance` on X11 (0.2.2 redraws
  inside the portal callback and panics); the root polls the appearance.
- UI work without hardware: `cargo run -p clawdmeter-app --example demo --
  --page device` opens the window with a fake board, live status and local
  release. Point `HOME`/`XDG_CACHE_HOME` at a scratch dir (it writes there).
  Screenshots: `capturing-desktop-screenshots` skill.
