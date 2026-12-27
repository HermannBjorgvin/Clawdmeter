#pragma once
// A display bus that is the driver's own, and can be lent to Voxel World
// (hal/panel_stream.h). Until somebody switches the world on it does on the wire
// exactly what the plain class does.
#include <Arduino_GFX_Library.h>
#include <esp_rom_gpio.h>
#include <soc/gpio_sig_map.h>

// Arduino_ESP32QSPI takes the bus for good at the start, or, built as shared,
// anew for every command. This one takes it for good and can let go: while it is
// lent the driver takes turns with the world, and a brightness command waits for
// the strips already queued. ESP-IDF sees to that, nobody has to finish().
class LentQspi : public Arduino_ESP32QSPI {
public:
    LentQspi(int8_t cs, int8_t sck, int8_t d0, int8_t d1, int8_t d2, int8_t d3)
        : Arduino_ESP32QSPI(cs, sck, d0, d1, d2, d3, true /* shared: see above */) {}
    bool begin(int32_t speed = GFX_NOT_DEFINED, int8_t mode = GFX_NOT_DEFINED) override {
        if (!Arduino_ESP32QSPI::begin(speed, mode)) return false;
        Arduino_ESP32QSPI::beginWrite();
        return true;
    }
    void beginWrite() override { if (away) Arduino_ESP32QSPI::beginWrite(); }
    void endWrite() override   { if (away) Arduino_ESP32QSPI::endWrite(); }
    void lend(void (*finish)(void)) {
        const bool now = finish;
        if (now == away) return;
        if (now) Arduino_ESP32QSPI::endWrite(); else Arduino_ESP32QSPI::beginWrite();
        away = now;
    }

private:
    bool away = false;
};

// Arduino_ESP32SPI works the registers of SPI2 itself; the world has SPI3. What
// is lent are the pins: clock and data go to the one or the other through the
// GPIO matrix, which both of them use anyway. That only happens while the chip
// select is up; a panel without one has to see the same clock level from both,
// which it does once each of them has sent something in its mode.
class LentSpi : public Arduino_ESP32SPI {
public:
    LentSpi(int8_t dc, int8_t cs, int8_t sck, int8_t mosi) : Arduino_ESP32SPI(dc, cs, sck, mosi), sck(sck), mosi(mosi) {}
    void beginWrite() override {
        if (finish) { finish(); pins(false); }
        Arduino_ESP32SPI::beginWrite();
    }
    void endWrite() override {
        Arduino_ESP32SPI::endWrite();
        if (finish) pins(true);
    }
    void lend(void (*f)(void)) {
        if (!f == !finish) return;
        finish = f;
        pins(f);
    }

private:
    const int8_t sck, mosi;
    void (*finish)(void) = nullptr;
    void pins(bool world) {
        esp_rom_gpio_connect_out_signal(sck, world ? SPI3_CLK_OUT_IDX : FSPICLK_OUT_IDX, false, false);
        esp_rom_gpio_connect_out_signal(mosi, world ? SPI3_D_OUT_IDX : FSPID_OUT_IDX, false, false);
    }
};

// The driver leaves out a window it believes the panel still has, and the world
// has set others. Two that share no side with each other make it true again.
template <class Panel>
void forget_window(Panel* gfx) {
    gfx->startWrite();
    gfx->writeAddrWindow(0, 0, 2, 2);
    gfx->writeAddrWindow(2, 2, 4, 4);
    gfx->endWrite();
}

// PanelStream::lend for a board: the bus, and on its return the window.
template <class Bus, class Panel>
void lend_bus(Bus* bus, Panel* gfx, void (*finish)(void)) {
    bus->lend(finish);
    if (!finish) forget_window(gfx);
}
