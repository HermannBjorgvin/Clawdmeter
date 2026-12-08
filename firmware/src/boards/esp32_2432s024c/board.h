#pragma once

#define BOARD_NAME "ESP32-2432S024C"

// One image, portrait 240x320 upright. Landscape (`ro` 3) is applied live
// from the app, with the same rotation, MADCTL and touch map the old
// _landscape image was built with (display.cpp, touch.cpp).
#define LCD_NATIVE_WIDTH 240
#define LCD_NATIVE_HEIGHT 320
#define LCD_WIDTH LCD_NATIVE_WIDTH     // upright (BoardCaps)
#define LCD_HEIGHT LCD_NATIVE_HEIGHT
#define LCD_ROTATION_LANDSCAPE 3

#define LCD_SCLK 14
#define LCD_MOSI 13
#define LCD_MISO 12
#define LCD_CS 15
#define LCD_DC 2
#define LCD_RESET -1
#define LCD_BACKLIGHT 27

#define IIC_SDA 33
#define IIC_SCL 32

#define TP_INT -1
#define TP_RESET 25
#define TP_ADDR 0x15

#define BTN_PWR_GPIO 0

#define BOARD_HAS_SECONDARY_BUTTON 0
// Orientation (BoardCaps::orient_turns / orient_auto, `ro`): portrait (0) and the landscape the old _landscape image used (3, its proven MADCTL); no sensor.
#define BOARD_ORIENT_TURNS         0x09
#define BOARD_ORIENT_AUTO          ORIENT_AUTO_NONE
#define BOARD_HAS_IMU 0
#define BOARD_HAS_BATTERY 0
#define BOARD_HAS_IO_EXPANDER 0
