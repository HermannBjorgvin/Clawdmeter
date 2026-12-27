---
name: capturing-desktop-screenshots
description: Captures screenshots of the Clawdmeter desktop app (GPUI window) without hardware, using the demo example with fake board and status data under X11, and regenerates the reference set in desktop/docs/screenshots/. Use when checking a desktop UI change visually, when a desktop PR needs screenshots, or when asked to refresh the app's screenshots.
---

# Capturing desktop screenshots

The demo example (`desktop/crates/clawdmeter-app/examples/demo.rs`) opens the
real window with a fake board, a fake live status and a local release. The
bundled script runs it from a throwaway `HOME`, captures the window and
closes it:

```bash
.claude/skills/capturing-desktop-screenshots/scripts/capture.sh /tmp/device.png --page device
```

Then Read the PNG. It builds the demo first if
`desktop/target/debug/examples/demo` is missing (set `DEMO_BIN` to use
another build). It needs an X server or XWayland on `DISPLAY` (default `:0`),
`xwininfo` and ImageMagick's `import`. The window opens on the user's desktop
for a few seconds.

Why the script does what it does: the demo writes a status file, config and
release folder into `HOME`; the binary is copied into that `HOME` so hook
commands in the Hooks preview show no personal paths; it waits 5 s (`WAIT`)
because on X11 the dark appearance arrives from the portal after the first
frames.

## Demo flags

| Flag | Shows |
| --- | --- |
| `--page overview\|device\|flash\|accounts\|hooks\|settings` | A sidebar page |
| `--setup welcome\|board\|flash\|pair\|hooks\|done` | A setup-wizard step |
| `--board none\|fresh\|current\|old\|custom` | No USB board, blank board, current firmware, old firmware or a fresh custom setup |
| `--env ENV` | Stable preset ID. Use `--board old --env diy_esp32` for a configured custom board. |
| `--flash-to identify\|controller\|ports\|wiring\|firmware\|flash\|done` | Walk Flash to the requested screen |
| `--panel N` | With `--board custom --env diy_esp32s3 --flash-to wiring`, select a panel by its ID in `firmware/src/boards/diy_esp32/catalog.def` |
| `--bluetooth on\|same\|newer\|usb-only\|old` | Use with `--page flash --board none` to compare update, reinstall, newer firmware, single-slot and pre-OTA states. The transfer is simulated. |
| `--status off` | The daemon not running |
| `--accounts retrying` | A second, rate-limited account |
| `--refresh wait\|checking` | Overview refresh button waiting out the gap / mid-check |
| `--session idle\|week` | Session not started / no 5-hour limit (weekly meter only) |
| `--codex week\|5h\|listed` | A Codex account (`~/.codex`): shown weekly-only with reset credits / shown with a 5-hour window / listed while Claude is shown |
| `--account-menu` | The Overview's account drop-down open (needs two or more accounts, e.g. `--codex week`) |
| `--status searching` | No board over Bluetooth: the Overview's "Searching" header and the Device page's pill |
| `--resets N` | How many reset credits the `--codex week` account holds (default 3; past ten, the rest have no date) |
| `--fable PCT` | A Fable weekly window at PCT % of its limit: the purple strip in the Overview's weekly meter (half the bar at 100) |
| `--week PCT` | The weekly meter at PCT % (default 62) |
| `--hooks-preview`, `--shop`, `--advanced` | Hooks file preview, board shop links, advanced settings |
| `--buttons custom`, `--edit primary\|secondary\|pwr`, `--record` | A held shortcut on the secondary button and a media key on PWR; a button's editor open; it listening for a shortcut |
| `--voxel off\|on\|snow` | The connected board can draw Voxel World, so the Device page offers its switch, off or on, or on with Snow as its weather |
| `--firmware-skipped` | The fake firmware release skipped, as the Overview's "Skip this update" does: no Overview nudge or Flash badge, the Device page still offers it |
| `--width PX`, `--height PX` | A wider or narrower window (default 880, at least 720), or a taller one (default 640) so a long page fits one capture |

`demo.rs`'s header comment is the source of truth if these drift.

## Reference set

`desktop/docs/screenshots/` is made with this script. File names map to the
flags (`setup-2-board-shop.png` = `--setup board --shop`,
`overview-refresh-wait.png` = `--refresh wait`, …). `device.png` is taken
with `--height 1300` so the settings down to Colors show.
`overview-gnome-header.png` is the client-drawn Adwaita header bar: run with
`CLAWDMETER_DECORATIONS=client CLAWDMETER_BUTTON_LAYOUT=:minimize,maximize,close`
in the environment. Without the second variable the buttons follow the
capturing desktop's GNOME `button-layout`.

## README images

The README's app screenshots show a release build: build the demo with
`CLAWDMETER_VERSION` set to the latest tag (the footer shows it, and the
sidebar's "Update available" pill only appears for a release older than the
demo's fake one, v2.6.0), then:

- `docs/images/app-overview.png`: `--page overview --app-update download --firmware-skipped`
- `docs/images/app-device.png`: `--page device --app-update download --firmware-skipped`

Don't add `observe_window_appearance` while working on the UI: on X11, GPUI
0.2.2 redraws inside the portal callback and panics. The root polls the
appearance instead.
