---
name: capturing-device-screenshots
description: Captures a Clawdmeter board's screen as a PNG over USB serial or Bluetooth, with the bundled screenshot.py (the firmware's `screenshot` framebuffer dump, decoded; over Bluetooth through the running app's `clawdmeter screenshot`). Use when asked to screenshot a board or the device, to check UI on real hardware, or to attach device output to a PR.
---

# Capturing device screenshots

```bash
python3 ${CLAUDE_SKILL_DIR}/scripts/screenshot.py /path/out.png
```

Inspect the PNG at panel size. Write it outside the repo unless it belongs
in the PR.

- **Port**. Auto-selection checks `/dev/ttyACM*` and `/dev/cu.usbmodem*`.
  Pass `--port` for USB bridges, Windows COM ports or multiple devices.
  Close any `pio device monitor` first so the port is available.
- **pyserial missing**: run it with `~/.platformio/penv/bin/python`.
- **Bluetooth**: with no board on USB (or `--ble`) the script runs
  `clawdmeter screenshot <out>`, and the running Clawdmeter app fetches the
  same picture over its link. Both the app and the board's firmware need
  screenshots over Bluetooth (INFO's `shot`); until a release has them, run
  this branch's app (`--app desktop/target/debug/clawdmeter`, with that build
  running as the tray). `clawdmeter --daemon` takes no commands.
- **Snapshots need PSRAM.** C6, both Sunton CYDs and other boards without
  usable PSRAM return `SCREENSHOT_UNSUPPORTED` over USB and refuse over
  Bluetooth. Check the physical panel
  and use `verifying-firmware-ui` for a simulated capture at its resolution.
- **A specific state**: force it over serial first (`clawd show`, `clawd
  attention`, … via the `flashing-and-probing-boards` skill), then capture.

Device captures show what the firmware drew, not the panel's colours or
offsets; a photo is still the proof for those.
