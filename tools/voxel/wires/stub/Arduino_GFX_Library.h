// The library's own drivers, but only those the boards of wires.py use. The
// one of the SPI bus works registers and is played (databus/Arduino_ESP32SPI.h).
#pragma once
#include "Arduino_DataBus.h"
#include "databus/Arduino_ESP32SPI.h"
#include "databus/Arduino_ESP32QSPI.h"
#include "databus/Arduino_ESP32LCD8.h"
#include "Arduino_GFX.h"
#include "Arduino_TFT.h"
#include "Arduino_OLED.h"
#include "display/Arduino_CO5300.h"
#include "display/Arduino_RM690B0.h"
#include "display/Arduino_SH8601.h"
#include "display/Arduino_ST7789.h"
#include "display/Arduino_ST7796.h"
#include "databus/Arduino_SWSPI.h"
#include "databus/Arduino_ESP32RGBPanel.h"
#include "display/Arduino_RGB_Display.h"
