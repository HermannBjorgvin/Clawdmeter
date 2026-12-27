#pragma once
#include <stdint.h>
#include "../hal/panel_stream.h"

// Paints the voxel world on both cores and streams it to the panel, strip by
// strip, in any of the four orientations. voxel.cpp decides when.

// How long the last frames took, for the `voxel` serial command.
struct VoxelStats {
    uint32_t frames;
    uint32_t ms;          // over how long
    uint32_t worst_us;    // the longest frame
    uint32_t blocks_us, shapes_us, paint_us;   // totals; the strips the other core paints alone aren't in them
    uint32_t wait_us;     // of paint_us: for the panel
    uint32_t torn;        // pictures an RGB panel read while they were being written
    uint32_t slipped;     // how often such a panel's picture had slipped by ten rows and was put right
    uint32_t outside_us;  // between two pictures: the finger, the power chip, Bluetooth and so on
    uint32_t strips, sent;   // of the world's window, and those that weren't on the panel already
    uint32_t last[4];     // of the last frame alone: blocks, shapes, paint, and of that waiting
    int rows;             // of a strip
    uint32_t stack_left;  // the least the other core's task ever had
};

// w x h as it is looked at, corner as vg_glass() takes it. False: not enough
// memory, or no layout for it, and nothing kept. `may` is asked when all but the
// panel is ready, just before it is touched: false, and that was it.
bool voxel_panel_open(const PanelStream* p, int w, int h, int corner, bool (*may)(void) = nullptr);
void voxel_panel_close(void);            // the fast memory goes back; the world itself stays as it is
void voxel_panel_quit(void);             // after close: the rest of the memory too
void voxel_panel_mend(void);             // after either, if flash was written: an RGB panel's picture may have slipped. It is right again after 70 ms
bool voxel_panel_ready(void);            // the world is there, whoever has the panel
void voxel_panel_background(void);       // the whole glass next time: somebody else has drawn on it, and only what changes is sent
void voxel_panel_frame(float dt_ms);     // one picture, dt_ms after the last. Its last strips may still be painted when it comes back:
void voxel_panel_join(void);             // now they are. Before anybody changes what a picture is painted from (vg_now)
bool voxel_panel_copy(uint16_t* out);    // the picture as it is, upright, native byte order
VoxelStats voxel_panel_stats(bool reset);
