#pragma once
#include "world_places.h"
#include "world_town_data.h"

// Rooms behind a door, and how to add one:
//   1. A row in PLACES (world_places.c) with .inside, .wide and .walls = {56, 48}, and one
//      in ADDRESSES (world_map.c): which house, which act, from which age on.
//   2. An Inside, with a Room for every age: its colours, its window, its lamp. Floor, walls,
//      ceiling, the window with the world outside and the light of the hour follow from that.
//   3. What is its own: blocks (ground), what hangs on its wall (on_wall), and what stands
//      there, which is a function of the place like any other (Place.props) and drawings in
//      tools/voxel/town/.
// x is from the middle of the room, z from his lane, v from its floor.

#define HALF 52                        // to its side walls,
#define BACK 44                        // and to the one with the window
typedef struct { int8_t from, to; Rgb c; } Band;       // along a wall, from and to this height
enum { EARTH, BOARDS, CHECKS, PALE_BOARDS, PEARL };
enum { UPRIGHT = 1, CROSSBAR = 2, TWO_UPRIGHTS = 4, BLIND = 8 };
typedef struct {
    uint8_t pattern;                   // of the floor
    Rgb floor[2], rug[3];              // rug: its field, its border, a knot. 0: none lies there
    Rgb wall;
    Band bands[4];                     // the first is the lowest. to 0: none
    struct { Rgb wall, beam; } above;   // over that, up to the ceiling, and what goes across it
    Rgb bench, bench_side;
    uint8_t bench_h;
    Rgb stuff[4];                      // what the heaps are made of
    struct { int8_t x0, x1, v0, v1; uint8_t bars; Rgb frame; } window;
    struct { int8_t x, z; float rgb[3], flickers; } lamp;
    struct { Rgb paper[3], ink; uint8_t w, h, cols, rows, glows; } sheets;
} Room;
typedef struct Inside {
    int house;                         // it looks as old as that
    const Room* ages;                  // TOWN_AGES of them
    int (*ground)(const Stage* s, float x, float z, int ix, int iz, Look* k);          // 0: it is the floor
    void (*on_wall)(const Stage* s, const Room* a);        // 0: nothing
} Inside;
extern const Inside HIS_ROOM, OFFICE;  // world_his_room.c, world_office.c
int room_age(const Stage* s);
const Room* room_row(const Stage* s);
int room_high(void);                   // its walls: as high as the glass has room for, ROOM_WALL_H at least
#define PLAIN 190.0f                   // a heap (K_ROOM, lower than ROOM_WALL_H) has a front of this grey: only its light is kept, its things have the colours of Room.stuff
#define HANGS_AT 5
#define HANGS_FROM 61                  // from a line that high something hangs, where there is so much room
void room_hangs(const Stage* s, int thing);
int room_drawing(const Stage* s, int thing);           // TOWN_..., as it is in that age, now
float room_beside(int id, float z, float x);           // x, or less far to the side: all of it can be seen while he stands in the middle
// On its wall: room_light_at first, and what follows is in the light that is there
void room_light_at(const Stage* s, float x);
void room_light_own(void);             // or it shines by itself
void room_rect(float x0, float v0, float x1, float v1, const uint8_t* c, float light);
