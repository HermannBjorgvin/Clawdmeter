#pragma once
#include <stdint.h>

// How Voxel World (voxel/) gets its strips to a panel the GFX driver has
// already set up: past the driver, as queued DMA transfers, so the next strip
// is painted while the last one is still on its way. A board that can do that
// returns one of these from display_hal_stream(); docs/porting/hal-contract.md
// says how to fill it in, and tools/voxel/wires.py checks it without the board.
struct PanelStream {
    enum Wire : uint8_t {
        QSPI,            // an AMOLED on the bus of Arduino_ESP32QSPI (SPI2, 40 MHz)
        SPI,             // an ST77xx on that of Arduino_ESP32SPI (SPI2): the world comes with SPI3 and gets the pins
        I80,             // an ST77xx on that of Arduino_ESP32LCD8: the world uses its device
        RGB,             // a panel without a memory, refreshed out of Arduino_ESP32RGBPanel's frame buffer (boards/common/rgb_stream.h)
    } wire;
    // The panel goes on where it stopped (0x3C) after its chip select was up:
    // strips below each other then need one window for all. False: each has its own.
    bool   carries_on;
    // The panel turns the picture itself (0x36, the driver's setRotation). False:
    // whoever draws does, by rotation_transition_shown().
    bool   turns;
    // Added to every column and row; one for each rotation_transition_shown()
    // if the panel turns, else the first counts.
    struct Offset { int16_t col, row; } at[4];
    // The world takes the bus: from then on the board's driver calls finish()
    // before it says anything itself. nullptr: the world is done, the bus is the
    // driver's again, and what it believes of the panel no longer holds.
    // boards/common/lent_bus.h does it. No lend at all: the driver was built with
    // is_shared_interface = true and takes turns with anybody at any time.
    void (*lend)(void (*finish)(void));
    int8_t cs, dc;       // QSPI, SPI: driven by hand, like the GFX driver does; -1 none
    uint8_t  mode;       // SPI: as the driver has it
    // RGB: quarter turns clockwise the panel is built in. Whoever draws does them
    // on top of rotation_transition_shown().
    uint8_t  mounted;
    uint32_t hz;
    void*  io;           // I80: the esp_lcd_panel_io_handle_t
    // RGB: the esp_lcd_panel_handle_t, and the frame buffer, low byte first. A function,
    // so that this can stay in flash.
    struct Frame { void* panel; uint16_t* px; int16_t wide, high; };
    Frame (*frame)(void);
};

// Optional hook: nullptr on boards that can't.
const PanelStream* display_hal_stream(void);
