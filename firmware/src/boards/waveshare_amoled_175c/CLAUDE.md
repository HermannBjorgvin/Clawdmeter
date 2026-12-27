# AMOLED-1.75C — `waveshare_amoled_175c`

Waveshare ESP32-S3-Touch-AMOLED-1.75C: 466×466 round CO5300, CST9217 touch,
AXP2101, 32 MB flash and 8 MB octal PSRAM. The meters are the round panels'
(`ui_round.cpp`). See `firmware/CLAUDE.md` for shared rules.

- Vendor examples use CO5300 column offset 6, display reset GPIO 1, touch reset
  GPIO 2, I2C SDA 15 / SCL 14 and touch address 0x5A. Touch mirrors both axes.
- BOOT is the primary button; AXP2101 PKEY is PWR. The ES8311 uses MCLK 16,
  BCLK 9, LRCK 45, DOUT 8 and amplifier enable 46.
- Auto-rotation from the QMI8658 (0x6B), in 90° steps, with the 2.16's axes
  (the regular 1.75 has its Y axis the other way round). `display.cpp` turns
  the strips on the CPU and `touch.cpp` maps touches back. At gain 0.7 and
  volume 70, the serial-triggered chime and a startup chime after restart
  were heard on hardware; the startup chime was not heard after flashing.
