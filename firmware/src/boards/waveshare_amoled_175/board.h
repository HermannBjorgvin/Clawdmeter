#pragma once

#define BOARD_NAME "Waveshare AMOLED 1.75"
#define LCD_WIDTH 466
#define LCD_HEIGHT 466
#define BOARD_ORIENT_TURNS         0x0F
#define BOARD_ORIENT_AUTO          ORIENT_AUTO_IMU
#define LCD_CS 12
#define LCD_SCLK 38
#define LCD_SDIO0 4
#define LCD_SDIO1 5
#define LCD_SDIO2 6
#define LCD_SDIO3 7
#define LCD_RESET 39
#define CO5300_COL_OFFSET 6
#define IIC_SDA 15
#define IIC_SCL 14
#define TP_RST 40
#define TP_INT 11
#define CST9220_ADDR 0x5A
#define AXP2101_ADDR 0x34
#define BTN_BACK_GPIO 0

#define SND_I2S_MCLK 42
#define SND_I2S_BCLK 9
#define SND_I2S_WS 45
#define SND_I2S_DOUT 8
#define SND_I2S_DIN 10
#define SND_PA_PIN 46
#define SND_SAMPLE_RATE 44100
#define SND_ES8311_ADDR 0x18

#define BOARD_HAS_SECONDARY_BUTTON 0
#define BOARD_HAS_ROTATION 1
#define BOARD_HAS_IMU 1
#define BOARD_HAS_BATTERY 1
#define BOARD_HAS_IO_EXPANDER 0
