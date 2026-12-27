#include "databus/Arduino_ESP32SPI.h"
#include "idf.h"
#include <esp_rom_gpio.h>
#include <soc/gpio_sig_map.h>
#include <vector>

bool Arduino_ESP32SPI::begin(int32_t speed, int8_t mode) {
    _speed = speed == GFX_NOT_DEFINED ? SPI_DEFAULT_FREQ : speed;
    _dataMode = mode == GFX_NOT_DEFINED ? SPI_MODE0 : mode;
    digitalWrite(dc, HIGH);
    digitalWrite(cs, HIGH);
    esp_rom_gpio_connect_out_signal(sck, FSPICLK_OUT_IDX, false, false);
    esp_rom_gpio_connect_out_signal(mosi, FSPID_OUT_IDX, false, false);
    by_hand_as(sck, mosi, _dataMode, _speed);
    return true;
}
void Arduino_ESP32SPI::beginWrite() { digitalWrite(dc, HIGH); digitalWrite(cs, LOW); }
void Arduino_ESP32SPI::endWrite() { look_at_pins(); digitalWrite(cs, HIGH); look_at_pins(); }
void Arduino_ESP32SPI::writeCommand(uint8_t c) { writeCommandBytes(&c, 1); }
void Arduino_ESP32SPI::writeCommandBytes(uint8_t* d, uint32_t n) {
    look_at_pins();
    digitalWrite(dc, LOW);
    by_hand(d, n);
    digitalWrite(dc, HIGH);
}
void Arduino_ESP32SPI::writeBytes(uint8_t* d, uint32_t n) { by_hand(d, n); }
void Arduino_ESP32SPI::writePixels(uint16_t* p, uint32_t n) {
    std::vector<uint8_t> d(n * 2);
    for (uint32_t i = 0; i < n; i++) { d[2 * i] = p[i] >> 8; d[2 * i + 1] = p[i]; }
    by_hand(d.data(), d.size());
}
void Arduino_ESP32SPI::writeRepeat(uint16_t p, uint32_t n) { std::vector<uint16_t> all(n, p); writePixels(all.data(), n); }
