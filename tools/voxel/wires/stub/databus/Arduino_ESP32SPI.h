// Arduino_ESP32SPI as the panel sees it: the same bytes with the same D/C and
// chip select, through whatever pins it was given. Written after the library's.
#pragma once
#include "Arduino_DataBus.h"

class Arduino_ESP32SPI : public Arduino_DataBus {
public:
    Arduino_ESP32SPI(int8_t dc, int8_t cs, int8_t sck, int8_t mosi, int8_t = GFX_NOT_DEFINED) : dc(dc), cs(cs), sck(sck), mosi(mosi) {}
    bool begin(int32_t speed = GFX_NOT_DEFINED, int8_t mode = SPI_MODE0) override;
    void beginWrite() override;
    void endWrite() override;
    void writeCommand(uint8_t c) override;
    void writeCommand16(uint16_t c) override { uint8_t d[2] = {(uint8_t)(c >> 8), (uint8_t)c}; writeCommandBytes(d, 2); }
    void writeCommandBytes(uint8_t* d, uint32_t n) override;
    void write(uint8_t d) override { writeBytes(&d, 1); }
    void write16(uint16_t d) override { writePixels(&d, 1); }
    void writeRepeat(uint16_t p, uint32_t n) override;
    void writeBytes(uint8_t* d, uint32_t n) override;
    void writePixels(uint16_t* p, uint32_t n) override;

private:
    const int8_t dc, cs, sck, mosi;
};
