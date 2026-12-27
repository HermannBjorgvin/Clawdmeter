// What bench.cpp has to know of the board. wires.py writes the file that answers.
#pragma once
extern const int  board_cs, board_dc;  // the panel's pins, -1 none
extern const int  board_ram[2];        // columns and rows of its memory; 0: not known, and it doesn't turn the picture
extern const bool board_carries_on;    // its controller is known to
extern const bool board_rgb;           // it has an RGB panel: no controller, no orders
extern const int  board_has;           // so much fast memory left before the world comes, 0: not known
extern const bool board_lends;         // the hook has a lend()
bool board_open(int w, int h, int corner);     // voxel_panel_open() with what the board's hook says
struct VoxelWire;
VoxelWire* board_wire(void);           // voxel_wire_open() likewise
void       at_the_limit(void) __attribute__((weak));     // limit.cpp, not there for firmware from before it
