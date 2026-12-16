#pragma once
// SPI profile v1. See clawdmeter-flash/src/diy.rs. The device accepts only
// known controller/window pairs, not arbitrary init commands or pin numbers.
#include <stdint.h>
#include <string.h>

namespace diy {
enum Panel : uint8_t { ST170, ST240, ST320, ILI320 };
enum Pin { SCK_PIN, MOSI_PIN, CS_PIN, DC_PIN, RESET_PIN, BACKLIGHT_PIN };
constexpr uint8_t NC = 255;
constexpr size_t WIRE_LEN = 23; // spi1- + nine hexadecimal bytes
struct Profile {
    Panel panel;
    uint8_t rotation;
    bool inverted;
    uint8_t pins[6];
    int16_t width() const { return panel == ST170 ? 170 : 240; }
    int16_t height() const { return panel == ST240 ? 240 : 320; }
};

inline int digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

inline bool decode(const char* text, Profile& out) {
    if (!text || strlen(text) != WIRE_LEN || strncmp(text, "spi1-", 5)) return false;
    uint8_t bytes[9], crc = 0;
    for (int i = 0; i < 9; i++) {
        int hi = digit(text[5 + 2*i]), lo = digit(text[6 + 2*i]);
        if (hi < 0 || lo < 0) return false;
        bytes[i] = (uint8_t)(hi*16 + lo);
        crc ^= bytes[i];
        for (int bit = 0; bit < 8; bit++)
            crc = (uint8_t)((crc << 1) ^ ((crc & 0x80) ? 7 : 0));
    }
    if (crc || bytes[0] > ILI320 || bytes[1] > 7) return false;

    static constexpr uint8_t outputs[] = { 2, 4, 5, 13, 14, 15, 18, 19, 21, 22, 23, 25, 26, 27, 32, 33 };
    for (int i = 0; i < 6; i++) {
        const uint8_t pin = bytes[2+i];
        if (pin == NC && i >= RESET_PIN) continue;
        if (!memchr(outputs, pin, sizeof(outputs)) || memchr(bytes+2, pin, i)) return false;
    }
    out.panel = (Panel)bytes[0];
    out.rotation = bytes[1] & 3;
    out.inverted = (bytes[1] & 4) != 0;
    memcpy(out.pins, bytes+2, sizeof(out.pins));
    return true;
}
} // namespace diy
