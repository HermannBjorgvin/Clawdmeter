# ESP32-2432S028R (CYD) — `esp32_2432s028r`

Hardware notes for this board. Shared firmware rules are in `firmware/CLAUDE.md`.

Sunton ESP32-2432S028R, the "Cheap Yellow Display": classic ESP32-D0WD (dual-core Xtensa, 4 MB flash, **no PSRAM**), 2.8" ILI9341 240×320 over 4-wire SPI, XPT2046 *resistive* touch on its own SPI bus, CH340 USB-UART. One image, two orientations chosen live from the app (`ro`, `BOARD_ORIENT_TURNS` 0b0011): 0 portrait (USB edge at the bottom) and 1 landscape, `gfx->setRotation(1)`, the rotation the retired `esp32_2432s028r_landscape` image used. `LCD_WIDTH`/`LCD_HEIGHT` are the native 240×320; the shared transition resizes LVGL and rebuilds the UI on a change (no restart). No sensor, so no Auto. Turns 2 and 3 are not advertised: never shipped, unverified.

- **Memory**. This preset has no PSRAM. The shared ESP32 app detects that at boot, uses internal LVGL buffers and returns `SCREENSHOT_UNSUPPORTED`. Check static RAM after driver changes. The 4 MiB layout has one 3 MiB app slot, so firmware updates require USB. Bluetooth usage data still works.
- Several silicon revisions ship under this name. The original micro-USB unit is ILI9341; later "R2"/USB-C units have been seen with ST7789 panels or a different init gamma (see `display.cpp`).
- The XPT2046 returns raw 12-bit counts that need per-unit calibration: `TP_RAW_*` are the community defaults; build with `-DTOUCH_DEBUG` to log raw samples and retune. Calibration is in the native portrait frame (`TP_SWAP_XY`/`TP_INVERT_*` 0); `touch.cpp` then maps to the shown orientation with `orient_map_touch` (host-tested against the old landscape image's mapping in `test_orientation`). Pressure gate `TP_PRESSURE_MIN`.
- Backlight is LEDC PWM on GPIO 21 (no brightness command). The display SPI is capped at 40 MHz (80 is unreliable on CYD wiring).
- **One user button, BOOT (GPIO 0), takes the PWR role** (`power.cpp`: short → brightness, hold ~3 s and release → pair) so pairing and brightness stay reachable with an uncalibrated touch panel. Cost: no HID Space (PTT). `button_count = 0`. The other key is a hardware RST.
- No battery circuit, no IMU. GPIO 26 drives an amplified speaker, but the chime engine is ES8311/I2S, so `sound.cpp` no-ops.
