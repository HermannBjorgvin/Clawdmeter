# Waveshare ESP32-C6-LCD-1.47 (non-touch)

Experimental port for the non-touch board (SKU 28563 / 30381),
not the similarly named C6-Touch model. The ST7789 is 172×320 with a
34-column offset; it is used in landscape (320×172). There is no touch,
battery gauge, IMU or speaker. BOOT on GPIO9 controls brightness and opens
the pairing window when held for about three seconds and released.

The Waveshare documentation recommends no more than 50% backlight; the HAL
scales brightness accordingly. Preset `waveshare_lcd_147_c6_nontouch` uses the 4 MiB
layout with one 3 MiB application slot, even on 8 MiB units. Update over USB.
The touch model has a different preset and layout.

The RGB LED and SD card are unused. SD CS is held high because the card
shares the display SPI bus. On a contributor-reported non-touch unit with ESP32-C6FH8 and 8 MB flash,
startup, BOOT pairing gesture, color appearance and BLE connection were checked.
Full UI validation is still needed; the official documentation lists 4 MB.

Sources: https://docs.waveshare.com/ESP32-C6-LCD-1.47/ and the linked
Waveshare Arduino example package.
