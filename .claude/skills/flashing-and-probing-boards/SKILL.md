---
name: flashing-and-probing-boards
description: Verify a Clawdmeter v3 package, install a board preset over USB, test an eligible Bluetooth update or probe a device using serial commands. Use for flashing, identity checks, pairing diagnostics and hardware QA.
---

# Flashing and probing boards

Flash only an attached board the user has asked you to update. Start with
read-only checks. Commands such as `unpair`, `disconnect`, `profile` and
`ota_allow` can change settings, disrupt a link or authorize installation.

## Identify the hardware

Read serial `info` when available. The reported `env` is a preset ID such
as `waveshare_amoled_216`. Confirm the chip, board revision and flash
capacity. A chip and memory match alone cannot identify the panel or pins.
For a blank stock board, use Flash to select the exact model. For separate
displays use **Set up a custom board** or **Update a configured board**.

## Verify before flashing

Use an extracted **shared-catalog** CI artifact or the complete local
release directory. From the repository root, this checks the files offline
without opening a port.

```bash
dist=/absolute/path/to/catalog
(cd desktop && cargo run --locked -p clawdmeter-flash --example flash_local -- "$dist" --verify)
```

Use `manifest-v3.json` with the v3 desktop. The unversioned
`manifest.json` belongs to legacy installers.

## USB

For releases use the desktop Flash page. For a stock board built locally,
follow [Build from source](../../../docs/development.md#build-from-source).
Pass the family to `--env` and the exact board ID to `--usb-preset`. Check
the port and preset before running the printed command. It provisions
the boot prefix, app and preset while skipping NVS. Direct PlatformIO
upload is blocked. Never write a raw `shared_*.bin` at address zero.
Read `info` after restart and verify the model, version and revision.

## Bluetooth firmware updates

Read the [flash limits](../../../docs/porting/adding-a-board.md#flash-and-bluetooth-updates).
BLE INFO includes `ota` (spare bytes, zero means USB only) and `otav`
(protocol). All 4 MiB layouts, DIY controllers and RGB panels use USB
for updates. A board can receive usage data over Bluetooth
while requiring USB for updates.

Use the desktop Flash page for a supported board. For an authorized
hardware test with a local catalog, quit the tray and run this from
the repository root with the directory above and the actual board ID.

```bash
(cd desktop && cargo run --locked -p clawdmeter-ble --example ota -- "$dist" waveshare_amoled_216)
```

The test installs firmware. Approve on the board, keep the updater
running through reboot and check the final result. A transfer ending
in DONE still needs [boot confirmation](../../../docs/protocol.md#firmware-updates).
The desktop verifies the peripheral, preset and version, sends ACCEPT
and waits for ACCEPTED. A reset before acceptance or a three-minute
timeout triggers rollback. Verify the running version before retrying.
For a 2.9.x migration use eligible official 2.9.0, 2.9.1 or 2.9.2 firmware.
Only 2.9.2 shows the desktop upgrade reminder on boot. Check the 15-second
timeout, early dismissal and that a real update takes precedence.
Unknown builds require USB.

## Serial commands

Send one and print the reply:

```bash
python3 ${CLAUDE_SKILL_DIR}/scripts/serial_cmd.py info
python3 ${CLAUDE_SKILL_DIR}/scripts/serial_cmd.py clawd show --port /dev/ttyACM1
```

Auto-selection checks `/dev/ttyACM*` and `/dev/cu.usbmodem*` only.
Pass `--port` explicitly for USB bridges such as `/dev/ttyUSB0`, Windows
COM ports or multiple devices. If
`pyserial` is missing, run it with `~/.platformio/penv/bin/python`. Close any
`pio device monitor` first; it holds the port.

| Command | Reply / effect |
| --- | --- |
| `info` | JSON with `env`, `ver`, `rev` and `link`. DIY reports `setup` until wiring is valid. |
| `profile <value>` | DIY only. Persists wiring and restarts on success. Prefer the desktop wiring editor. |
| `ble` | Link state, bonds, paired computers, peers |
| `perf` | Redraw cost of the last face rise / settle / drop / performance |
| `clawd <show\|screensaver\|attention\|joy\|lurk\|home>` | Force a director beat |
| `clawd peek <x>` | The peek beat, as a tap at x would |
| `liveliness [1-5]` | Print or set Clawd's liveliness (kept in NVS) until the app sends its own `lv` |
| `attention_anim [seconds]` | Print or set how long Clawd points and waves for an alert (0 = off; kept in NVS) until the app sends its own `aa` |
| `buttons` | JSON: the primary, secondary and PWR actions (`k1`..`k3`) |
| `pace_marker [0\|1]` | Print or set the pace marker on the usage bars (kept in NVS) until the app sends its own `pm` |
| `reset_time [0-2]` | Print or set the reset lines: 0 countdown, 1 time, 2 both (kept in NVS) until the app sends its own `rt` |
| `ota_ui <0-100\|confirm\|off>` | Show the firmware-update screen at a percentage or its "Update firmware?" question, or hide it (ignored while a real update runs) |
| `ota_allow` | Allow a Bluetooth firmware update waiting on the board, as a tap or button press does |
| `chime` (`buzz` is an alias) | Play the ding |
| `chime <gain> [volume]` | Tune the speaker until reboot: gain 0..1, ES8311 volume 0..100. The 2.16 ships 0.7 / 77 (tuned by ear); the 1.8, LCD-1.54 and C6 2.16 ship 0.7 / 75 (not tuned by ear); the M5StickS3 ships 0.7 / 65 |
| `unpair` | Clear bonds and re-advertise; replies `{"unpair":true}` |
| `disconnect` | Drop every BLE link |
| `screenshot` | Binary framebuffer dump; use the `capturing-device-screenshots` skill for a PNG |

The authoritative list is the command parser in `firmware/src/main.cpp`
(search `cmd_buf`); director beats are in `director_debug()` in
`firmware/src/clawd_director.cpp`.

For UI work, force a beat here, then capture it with the
`capturing-device-screenshots` skill.
