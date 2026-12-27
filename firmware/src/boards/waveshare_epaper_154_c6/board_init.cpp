#include "board.h"
#include "io_expander.h"
#include <Arduino.h>
#include <Wire.h>
#include <driver/gpio.h>
#include <esp_pm.h>
#include <esp_system.h>

namespace CLAWD_BOARD {

void board_init(void) {
    // First thing: on battery the PWR button holds the rail only while it is
    // pressed, until the expander's EXIO5 latches it.
    Wire.begin(IIC_SDA, IIC_SCL);
    io_expander_init();

    // Deselects a card once it is in SPI mode. A card fresh from power-up is
    // in SD mode and can still parse panel bytes on MOSI (its CMD line).
    pinMode(SD_CS, OUTPUT);
    digitalWrite(SD_CS, HIGH);

    // ESP_SLEEP_GPIO_RESET_WORKAROUND (on by default) floats every pin in
    // light sleep. The panel bus and the SD CS must keep driving, or RST and
    // CS float and the SSD1681 resets or clocks in noise. The I2S outputs stay
    // LOW between dings (chime idle_off), so the powered codec's inputs don't
    // float either.
    for (int pin : { EPD_SCLK, EPD_MOSI, EPD_CS, EPD_DC, EPD_RST, SD_CS,
                     SND_I2S_MCLK, SND_I2S_BCLK, SND_I2S_WS, SND_I2S_DOUT,
                     IIC_SDA, IIC_SCL })
        gpio_sleep_sel_dis((gpio_num_t)pin);

    // Before ble_init(), so the BLE controller starts with sleep available.
    // APB is a fixed 40 MHz on the C6, so SPI and I2C clocks don't move.
    esp_pm_config_t pm = { .max_freq_mhz = 160, .min_freq_mhz = 40, .light_sleep_enable = true };
    Serial.printf("{\"pm\":\"%s\"}\n", esp_err_to_name(esp_pm_configure(&pm)));

    // Tells a brownout loop (repeated ESP_RST_BROWNOUT) apart from a clean
    // boot when debugging on battery.
    Serial.printf("{\"reset_reason\":%d}\n", (int)esp_reset_reason());
}

}  // namespace CLAWD_BOARD
