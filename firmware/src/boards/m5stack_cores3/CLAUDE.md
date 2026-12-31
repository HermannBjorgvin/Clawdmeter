# M5Stack CoreS3 SE: `m5stack_cores3`

Hardware notes for this board. Shared firmware rules are in `firmware/CLAUDE.md`.

ESP32-S3, 16 MB flash, 8 MB quad PSRAM, the Core2's ILI9342 320×240 panel and FT6336U touch. USB is the S3's own. Tested on a CoreS3 SE (ILI9342C): picture, touch, power button, pairing, chime, and a Bluetooth update with rollback.

- **Quad PSRAM**, so it builds as `shared_esp32s3_quad`. The `shared_esp32s3` app (octal) can't detect it.
- **Resets are on the AW9523B (0x58)**: P0_0 touch, P0_2 speaker amplifier, P1_0 camera, P1_1 panel. `board_init()` releases them before `display_hal_init()`. P0_1, P0_5 and P1_7 switch 5 V rails and are left alone.
- **Backlight is the AXP2101's DLDO1** (0x99, enable 0x90 b7), 2.5 to 3.3 V. There is no PWM pin.
- **Panel: ILI9342C or ILI9342E**, probed at boot as on the Core2 (`boards/common/ili9342_m5.inc`). GPIO 35 is both the panel's DC and the microSD's MISO, so the panel is write-only and the card's CS (GPIO 4) is held high.
- **The power button is the only button** (AXP2101 power key, PWR role). The other key is the hardware reset. The touch panel ends with the screen, so there is no A/B/C strip.
- **Speaker**: AW88298 I2S amplifier (0x36; BCLK 34, WS 33, DOUT 13). Its registers are lost in reset, so `sound.cpp` sets it up before each ding, from the chime task: writes only, since a read there would clobber the loop's I2C reads. Register 0x06 holds the sample rate: change it together with `SND_SAMPLE_RATE`.
- No IMU or camera. The battery is optional: the AXP2101 reports its charge, or none.
