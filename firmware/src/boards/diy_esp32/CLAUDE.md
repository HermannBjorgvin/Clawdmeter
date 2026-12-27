# Custom ESP32 displays

The three DIY presets share this HAL and can run without PSRAM.
Each uses the 4 MiB layout with one 3 MiB app slot, even if the
module has more flash. Bluetooth carries usage data.
Setup and firmware updates require USB. BOOT is the PWR key for brightness
and hold-to-pair. There is no touch, battery monitor, motion sensor or audio.

| Preset ID | Setup port | BOOT |
| --- | --- | --- |
| `diy_esp32` | UART0 via USB bridge | GPIO 0 |
| `diy_esp32s3` | Native USB Serial/JTAG | GPIO 0 |
| `diy_esp32c6` | Native USB Serial/JTAG | GPIO 9 |

`catalog.def` supplies controller pin lists, defaults, stable panel IDs,
address windows and supported turns to both `profile.h` and the Rust
flasher. Append panel IDs and keep each macro on one line. USB installs a chip-specific shared
app and a `diy_*` preset sector. The separate `profile` command stores
the chosen panel and wiring in NVS. Keep that distinction when debugging
setup or reinstalling on another computer.

- SPI TFTs use 40 MHz write-only SPI. RST and active-high PWM backlight
  are optional. The 135×240 ST7789 supports only 0° and 180° since the
  layout needs more than 135 rows in landscape.
- JD9853 uses the LCD-1.47 vendor initialization from `common/jd9853.h`
  after ST7789 startup. For ILI9342 modules select C or E explicitly.
  Their gamma and VCOM settings differ, and the custom bus is write-only.
- QSPI AMOLEDs use four data lines, a reset GPIO and panel brightness
  commands. All are fixed upright with even-aligned writes and no rotation
  buffer. CO5300 466×466 starts at column 6 on the 1.32″ and 1.75″
  panels and at 0 on the 1.43″. CO5300 480×480 uses standard initialization
  as on the S3 AMOLED-2.16. The C6 kit's panel voltage sequence remains
  specific to that integrated board.
- Screen profiles describe standalone displays with their power supplied
  externally. Integrated board power rails, IO expanders and touch controllers
  belong to the stock board HALs.

`board_init` validates `clawdmeter/spi_profile` from NVS before any display
access. A missing or invalid value leaves the board waiting for USB setup.
If driver startup or PWM setup fails, the board stays in setup with a blank
revision and accepts a different profile. Write-only buses cannot verify
that the glass is connected.
Keep the [wire format](../../../../docs/protocol.md#custom-display-setup-over-usb)
compatible with existing installations. In particular the original
[WROOM wiring](https://github.com/HermannBjorgvin/Clawdmeter/pull/242)
uses `spi1-000612170f020420ab`. Avoid external pulls on classic GPIOs 2,
5 and 15 that change boot strapping.
