#pragma once

#define BOARD_NAME           "Waveshare ePaper 1.54 (C6)"

// ---- Display geometry ----
#define LCD_WIDTH            200
#define LCD_HEIGHT           200

// ---- SSD1681 e-paper pins (SPI) ----
// From Waveshare's ESP32-C6-ePaper-1.54 demo (epaper_config.h) and the
// board schematic.
#define EPD_MOSI             5
#define EPD_SCLK             6
#define EPD_CS               7
#define EPD_DC               15
#define EPD_RST              11
#define EPD_BUSY             10    // HIGH = busy

// The microSD slot shares the panel's SPI bus.
#define SD_CS                3

// ---- I2C bus ----
#define IIC_SDA              18
#define IIC_SCL              8

// ---- IO expander (TCA9554) ----
#define XCA9554_ADDR         0x20
#define IOX_PIN_EPD_PWR      0     // EXIO0: panel buck regulator EN, active HIGH
#define IOX_PIN_AUDIO_PWR    1     // EXIO1: codec/amp buck EN, active HIGH, on from boot
#define IOX_PIN_PA_CTRL      3     // EXIO3: NS4150B amp enable, HIGH only while a ding plays
#define IOX_PIN_VBAT_LATCH   5     // EXIO5: battery power latch, active HIGH
// EXIO2 = RTC INT. EXIO4 = green LED (active LOW), left an input so it stays off.

// ---- Audio (ES8311 codec + NS4150B amp + speaker, I2S) ----
// Pins from Waveshare's C6_ePaper_1_54 codec_board config and the schematic.
// 11025 Hz keeps the ding buffer small in the C6's internal RAM (no PSRAM).
#define SND_I2S_MCLK         19
#define SND_I2S_BCLK         21
#define SND_I2S_WS           22     // LRCK
#define SND_I2S_DOUT         23     // ESP → ES8311 DSDIN (speaker)
#define SND_I2S_DIN          20     // ES8311 ASDOUT → ESP (mic; unused, set for STD mode)
#define SND_SAMPLE_RATE      11025
#define SND_ES8311_ADDR      0x18

// ---- Battery voltage sense (ADC) ----
#define VBAT_ADC_GPIO        0     // ADC1_CH0, behind a 200k/200k divider
#define VBAT_ADC_DIVIDER     2     // Vbat = pin_mV * divider

// ---- Buttons ----
#define BTN_BACK_GPIO        9     // BOOT: primary, Space (PTT)
#define BTN_PWR_GPIO         2     // PWR side-button, external 10k pull-up

// ---- Capability flags ----
#define BOARD_HAS_SECONDARY_BUTTON 0
#define BOARD_HAS_ROTATION         0
#define BOARD_HAS_IMU              0
#define BOARD_HAS_BATTERY          1
#define BOARD_HAS_IO_EXPANDER      1
