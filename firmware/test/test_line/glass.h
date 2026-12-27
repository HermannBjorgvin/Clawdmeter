#pragma once
#include "../test_director/fake_world.h"
#include "../../src/round_room.h"

// A round panel of 466 px (voxel/world_dial.h has the places), with nothing on
// it but Clawd.
#define GLASS      466
#define GLASS_FEET 349
#define GLASS_CELL 5
#define GLASS_RIM  188
extern uint16_t glass[GLASS][GLASS];
extern int painted;                    // pixels the last refresh painted

// The columns' lettering, as ui_round.cpp has it: what each text paints when it
// stands where it belongs, and how far out it is now.
extern RoomGlass glass_texts;
void glass_says(int number_half, int left_half, int right_half);        // so wide, from its middle
void glass_says_one(int number_half, int under_half);
bool glass_covers_text(void);          // some of him is painted over a text
int  glass_out(int row);

void glass_refresh(void);              // paints what has changed since the last time
bool glass_is_right(void);             // is it the same as if all of it had been painted again?
bool glass_empty(void);
int  line_dx(void);                    // the cells from the middle to where he is drawn; 999: he isn't
