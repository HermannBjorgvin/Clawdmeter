# ESP32-2432S024C (CYD) — `esp32_2432s024c`

Hardware notes for this board. Shared firmware rules are in `firmware/CLAUDE.md`.

Sunton ESP32-2432S024C: classic ESP32-D0WD (4 MB flash, **no PSRAM**), 2.4" ST7789 240×320 over 4-wire SPI, **CST820 capacitive touch** on I2C (0x15; SDA 33, SCL 32, reset GPIO 25, no INT), CH340 USB-UART. One image, two orientations chosen live from the app (`ro`, `BOARD_ORIENT_TURNS` 0b0011): 0 portrait and 1 landscape (a clockwise quarter turn: 0xE8 against 0x88 maps portrait (x, y) to (y, 239 − x)), the retired `esp32_2432s024c_landscape` image's. `display.cpp` keeps that image's proven MADCTL values (0x88 portrait, 0xE8 landscape, written after `setRotation`) and `touch.cpp` its two proven touch maps, chosen by `rotation_transition_shown()`. **Unverified:** relative to that turn the shipped landscape touch map mirrors X, so one of the two maps is probably mirrored; a tap test decides, then use `orient_map_touch`. No sensor, so no Auto; turns 2 and 3 are not advertised (never shipped, would need new MADCTL values).

- **Memory**. This preset has no PSRAM. The shared ESP32 app detects that at boot, uses internal LVGL buffers and returns `SCREENSHOT_UNSUPPORTED`. Check static RAM after driver changes. The 4 MiB layout has one 3 MiB app slot, so firmware updates require USB. Bluetooth usage data still works.
- The sibling of the resistive ESP32-2432S028R (same SPI pins 14/13/12/15/2), but the controller is an ST7789 and touch is capacitive: no calibration constants. Backlight is on GPIO 27 (LEDC PWM; no brightness command).
- **One user button, BOOT (GPIO 0), takes the PWR role** (`power.cpp`: short → brightness, hold ~3 s and release → pair). No HID Space (PTT); `button_count = 0`.
- No battery circuit, no IMU. No chime path (`sound.cpp` no-ops).
