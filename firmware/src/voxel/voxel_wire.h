#pragma once
#include <stdint.h>
#include "../hal/panel_stream.h"

// The way of the strips to the panel, one for each kind of bus
// (PanelStream::Wire). What goes in it, and when, is voxel_panel.cpp's.
// Everything is in the panel's own columns and rows, offsets and all.
struct VoxelWire {
    // Takes what it needs, again after each close(). False: it can't be.
    virtual bool open(const PanelStream& panel) = 0;
    // Where the next pixels go. Waits for all that is still on its way.
    virtual void window(int x, int y, int w, int h) = 0;
    // The same on its way with buffer b, but only in one direction: columns
    // (0x2A) or rows (0x2B). The other stays as it is. pixels() of b follows.
    virtual void edge(int b, uint8_t direction, int from, int to) = 0;
    // n pixels, high byte first, on their way: from the corner of the window
    // on, or from where the last ones stopped. They stay as they are until out(b).
    virtual void pixels(int b, const uint16_t* px, int n, bool first) = 0;
    virtual bool out(int b) = 0;       // buffer b (0 to 3) is free
    virtual void wait(int b) = 0;      // until it is
    virtual void settle(void) = 0;     // until all are
    // The parts of a picture. A panel with a memory of its own needn't know; one
    // that is refreshed out of ours shows what is written halfway.
    virtual void begin(void) {}        // what comes now is around the world, in any order
    virtual void strips(bool) {}       // now those of the world, each below the last. False: they are columns
    virtual void end(void) {}          // that was all
    virtual void close(void) {}        // the world is done: whatever nobody else needs goes back
    virtual void mend(void) {}         // closed, and flash was written since: put right what that did to the panel
    uint32_t waited_us = 0;            // in a picture, for the right moment
    uint32_t torn = 0;                 // pictures that came out too late for it
    uint32_t slipped = 0;              // how often the panel's reading had to be put right
};

// The one for this panel, ready. nullptr: it can't be. Always the same one, for
// a board has one panel.
VoxelWire* voxel_wire_open(const PanelStream& panel);
