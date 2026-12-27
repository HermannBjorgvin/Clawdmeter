# AMOLED-1.43 — `waveshare_amoled_143`

Hardware notes for this board. Shared firmware rules are in `firmware/CLAUDE.md`.

Waveshare ESP32-S3-Touch-AMOLED-1.43 (466×466 **round** AMOLED over QSPI, 16 MB flash + 8 MB octal PSRAM). Preset `waveshare_amoled_143`. Round: `round_panel = true`, so the meters are two rings with Clawd on a line (`ui_round.cpp`, "Round panels" in `docs/clawd-director.md`).

- **Two panel revisions, detected at boot** (`board_rev()` in `board_init.cpp`, enum in `board_rev.h`), by which touch address answers: early = FT3168 touch (0x38), current = CST820 touch (0x15, shares the CST816 reader). One binary drives both. The touch says nothing about the display: units with either have a CO5300, which is what `display.cpp` drives. Only a genuine early SH8601 panel needs `DISPLAY_IS_SH8601` set to 1 there.
- The display reset is a direct GPIO (21), so there is no IO expander step in `board_init()`. Touch is polled (no INT pin wired); I2C is SDA 47 / SCL 48. The IMU and RTC sit on a separate bus the firmware doesn't use.
- **No PWR button reaches the firmware** (the other key is a hardware reset) and BOOT (GPIO 0) is push to talk, so `has_pwr_button = false`: pairing is cleared with the 5 s touch hold on the pairing hint. No battery or fuel gauge, no audio.
