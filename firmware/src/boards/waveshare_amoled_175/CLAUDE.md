# AMOLED-1.75 — `waveshare_amoled_175`

Waveshare ESP32-S3-Touch-AMOLED-1.75 / 1.75-B (SKU 31261 / 31262): 466×466
round CO5300, CST9217 touch, AXP2101, 16 MB flash and 8 MB octal PSRAM. Ported
from `waveshare_amoled_175c`; see `firmware/CLAUDE.md` for shared rules.

- Differs from the 1.75C in three pins (Waveshare `pin_config.h` and BSP):
  display reset GPIO 39, touch reset GPIO 40, ES8311 MCLK GPIO 42. GPIO 1/2/3
  are the TF card here, not resets. 16 MB flash, not 32 MB.
- CO5300 column offset 6, I2C SDA 15 / SCL 14, touch 0x5A mirrored on both
  axes (BSP `mirror_x = mirror_y = 1`).
- A TCA9554 at 0x20 carries only interrupt inputs (RTC, PWR state, AXP IRQ,
  IMU INT1) and the -G GPS reset; nothing here needs it, so it is left alone.
- BOOT is the primary button; AXP2101 PKEY is PWR. ES8311 BCLK 9, LRCK 45,
  DOUT 8, DIN 10, amplifier enable 46; the 1.75 and 1.75-B ship without a
  speaker (MX1.25 2-pin connector).
- The QMI8658 (0x6B) is fitted but unused; orientation is fixed, as on the
  1.75C (the CO5300 cannot rotate in hardware).
