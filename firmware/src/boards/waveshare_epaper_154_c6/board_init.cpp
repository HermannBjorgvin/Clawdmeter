#include "board.h"
#include "io_expander.h"
#include <Arduino.h>
#include <Wire.h>
#include <esp_system.h>

extern "C" void board_init(void) {
    // First thing: on battery the PWR button holds the rail only while it is
    // pressed, until the expander's EXIO5 latches it.
    Wire.begin(IIC_SDA, IIC_SCL);
    io_expander_init();

    // Deselects a card once it is in SPI mode. A card fresh from power-up is
    // in SD mode and can still parse panel bytes on MOSI (its CMD line).
    pinMode(SD_CS, OUTPUT);
    digitalWrite(SD_CS, HIGH);

    // Tells a brownout loop (repeated ESP_RST_BROWNOUT) apart from a clean
    // boot when debugging on battery.
    Serial.printf("{\"reset_reason\":%d}\n", (int)esp_reset_reason());
}
