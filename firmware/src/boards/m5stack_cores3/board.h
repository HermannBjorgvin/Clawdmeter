#pragma once

// M5Stack CoreS3 SE: ESP32-S3, 16 MB flash, the Core2's 320x240
// ILI9342 panel and FT6336U touch, with an AXP2101 power chip and an AW9523B
// IO expander. The 8 MB PSRAM is quad SPI: built as
// shared_esp32s3_quad.

#define BOARD_NAME           "M5Stack CoreS3 SE"

// ---- Display geometry (ILI9342 is natively 320x240 landscape) ----
#define LCD_WIDTH            320
#define LCD_HEIGHT           240

// ---- SPI display pins (bus shared with the microSD slot) ----
#define LCD_CS               3
#define LCD_SCLK             36
#define LCD_MOSI             37
#define LCD_DC               35    // also the microSD's MISO: the panel is write-only
#define SD_CS                4     // held high so the card never answers the panel's traffic

// ---- I2C bus (power chip, IO expander, amplifier, touch) ----
#define IIC_SDA              12
#define IIC_SCL              11
#define AXP2101_ADDR         0x34
#define AW9523_ADDR          0x58
#define AW88298_ADDR         0x36
#define TOUCH_ADDR           0x38

// ---- Speaker: AW88298 I2S amplifier (no codec: chime.h's es8311_addr 0) ----
#define SND_I2S_BCLK         34
#define SND_I2S_WS           33
#define SND_I2S_DOUT         13
#define SND_SAMPLE_RATE      16000 // matches AW88298 register 0x06 (sound.cpp)
#define SND_VOLUME           30    // % of the ding's level (no codec volume)

// ---- Capability flags ----
#define BOARD_HAS_SECONDARY_BUTTON 0
#define BOARD_HAS_IMU              0    // none on this board
#define BOARD_HAS_BATTERY          1    // optional on the SE; without one the plug icon shows
#define BOARD_HAS_IO_EXPANDER      1
