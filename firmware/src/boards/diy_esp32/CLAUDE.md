# Custom ESP32-WROOM with an SPI display

The `diy_esp32` image uses a classic ESP32 with at least 4 MB flash, no
PSRAM, 40 MHz write-only VSPI and a single 3 MB app slot. Firmware updates
require USB. Bluetooth carries normal data. GPIO 0 (BOOT) has the PWR role.
No touch, battery monitor, motion sensor or audio.

| Example | SCK | MOSI | CS | DC | RST | BL | Orientation |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Editor defaults | 18 | 23 | 27 | 26 | 4 | 32 | 0° |
| uPesy 1.9″ | 18 | 23 | 15 | 2 | 4 | 32 | 180° |

The second row shows [alexscemo’s WROOM build](https://github.com/HermannBjorgvin/Clawdmeter/pull/242).
The ST7789 170×320 window starts at column 35. The 240×240 glass
has 80 hidden rows. Also supports ST7789 and ILI9341 at 240×320.
All four rotations use the shared live layout. Backlight PWM is active high.

`board_init` reads `clawdmeter/spi_profile` from NVS before any display
access. A missing or invalid value leaves the board waiting for USB setup.
Keep `profile.h` and `desktop/crates/clawdmeter-flash/src/diy.rs` in sync
with the [wire format](../../../../docs/protocol.md#custom-display-setup-over-usb).
No arbitrary init scripts. Reserve UART, flash, PSRAM, BOOT, GPIO 12 and
input-only pins. When wiring boot strapping pins, avoid external pulls
that change boot mode.
