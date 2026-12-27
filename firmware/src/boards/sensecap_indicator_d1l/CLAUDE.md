# SenseCap Indicator D1L — `sensecap_indicator_d1l`

Hardware notes for this board. Shared firmware rules are in `firmware/CLAUDE.md`.

Seeed Studio SenseCap Indicator D1L (ST7701S 480×480 RGB parallel, FT6x36 touch @ **0x48**, PCA9535 IO expander @ 0x20, ESP32-S3 with octal PSRAM). Preset `sensecap_indicator_d1l`. The RP2040 co-processor and its sensors are not used.

- The PCB routes ESP32-S3 GPIO n to LCD data bus D[15-n] (bit reversal), so the RGB pin list in `board.h` looks scrambled on purpose.
- The PCA9535 gates the panel's SPI chip select (P04) and the touch reset (P07). `io_expander_init()` runs before the panel and touch init; the ST7701S init is sent over 3-wire SPI (SCK 41, MOSI 48) with CS on the expander.
- Backlight is GPIO 45; the panel has no brightness command.
- **The only button is the GPIO 38 user key**, wired as the PWR role (short → brightness, hold ~3 s and release → pair). There is no BOOT/primary button, so `input_hal_is_held()` is always false and there is no push to talk.
- No PMU, battery, IMU or audio path.
- Use `device_console()` for diagnostics. The USB port's CH340 is on UART0 (GPIO 43/44). Native S3 USB on GPIO 19/20 goes to the RP2040, so a computer never sees it.
- Voxel World (`VOXEL_UNTRIED`, on with `voxel 1` over serial): `display_hal_stream()` hands it the frame buffer (`common/rgb_stream.h`), `mounted` 2: the panel is upside down. It has only run against an emulated panel (`tools/voxel/wires.py`).
