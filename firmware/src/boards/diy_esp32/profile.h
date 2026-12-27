#pragma once
// Versioned USB/NVS wiring. Only catalogued windows and safe output pins are
// accepted. Never take a raw controller command or register from the host.
#include <stdint.h>
#include <string.h>

namespace diy {
enum class Bus : uint8_t { SPI, QSPI };
enum class Driver : uint8_t { ST7789, ILI9341, ST7796, SH8601, CO5300, RM690B0, ILI9342C, ILI9342E, JD9853 };
enum Pin { SCK_PIN, MOSI_PIN, CS_PIN, DC_PIN, RESET_PIN, BACKLIGHT_PIN,
           D0_PIN = MOSI_PIN, D1_PIN = DC_PIN, D2_PIN = BACKLIGHT_PIN, D3_PIN = 6 };
constexpr uint8_t NC = 255;
constexpr size_t MAX_WIRE_LEN = 26; // qspi1- + ten hexadecimal bytes

struct Controller {
    const uint8_t* outputs;
    size_t output_count;
    uint8_t defaults[7];
    uint8_t boot;
    bool qspi;
};

struct Panel {
    uint8_t id;
    Driver driver;
    int16_t width, height;
    Bus bus;
    bool round;
    uint8_t col1, row1, col2, row2;
    uint8_t turns;
};

#define PINS(name, ...) inline constexpr uint8_t outputs_##name[] = {__VA_ARGS__};
#define CONTROLLER(name, env, chip, a,b,c,d,e,f,g, boot, qspi) \
    inline constexpr Controller name = {outputs_##name, sizeof(outputs_##name), {a,b,c,d,e,f,g}, boot, qspi};
#define PANEL(...)
#include "catalog.def"
#undef PINS
#undef CONTROLLER
#undef PANEL

inline constexpr Panel panels[] = {
#define PINS(...)
#define CONTROLLER(...)
#define PANEL(id, name, driver, w, h, bus, ...) {id, Driver::driver, w, h, Bus::bus, __VA_ARGS__},
#include "catalog.def"
#undef PINS
#undef CONTROLLER
#undef PANEL
};

struct Profile {
    const Panel* panel;
    uint8_t rotation;
    bool inverted;
    uint8_t pins[7];
    uint8_t backlight() const { return panel->bus == Bus::SPI ? pins[BACKLIGHT_PIN] : NC; }
};

inline int digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

inline bool decode(const Controller& controller, const char* text, Profile& out) {
    if (!text) return false;
    const bool quad = strncmp(text, "qspi1-", 6) == 0;
    if (quad ? !controller.qspi : strncmp(text, "spi1-", 5) != 0) return false;
    text += quad ? 6 : 5;
    const size_t pins = quad ? 7 : 6;
    const size_t count = 2 + pins + 1; // panel, flags, GPIOs and CRC-8/SMBUS
    if (strlen(text) != 2 * count) return false;
    uint8_t bytes[10], crc = 0;
    for (size_t i = 0; i < count; i++) {
        const int hi = digit(text[2*i]), lo = digit(text[2*i+1]);
        if (hi < 0 || lo < 0) return false;
        bytes[i] = (uint8_t)(hi*16 + lo);
        crc ^= bytes[i];
        for (int bit = 0; bit < 8; bit++)
            crc = (uint8_t)((crc << 1) ^ ((crc & 0x80) ? 7 : 0));
    }
    if (crc || bytes[1] > (quad ? 0 : 7)) return false;
    const Panel* panel = nullptr;
    for (const auto& p : panels) if (p.id == bytes[0]) panel = &p;
    if (!panel || (panel->bus == Bus::QSPI) != quad) return false;
    const uint8_t turn = bytes[1] & 3;
    if (!(panel->turns & (1u << turn))) return false;

    for (size_t i = 0; i < pins; i++) {
        const uint8_t pin = bytes[2+i];
        if (!quad && pin == NC && i >= RESET_PIN) continue;
        if (!memchr(controller.outputs, pin, controller.output_count) || memchr(bytes+2, pin, i))
            return false;
    }
    out.panel = panel;
    out.rotation = turn;
    out.inverted = (bytes[1] & 4) != 0;
    out.pins[D3_PIN] = NC;
    memcpy(out.pins, bytes+2, pins);
    return true;
}
} // namespace diy
