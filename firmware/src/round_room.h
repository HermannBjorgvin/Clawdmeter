#pragma once
#include "clawd_anim.h"

// Room for Clawd on a round panel. In some scenes he reaches as high as the
// numbers, and wider than there is room for between the two columns: his arms
// under the cloud, the board at the top of its jump. For so long the columns
// stand further apart. How far, the drawings of the scene and the lettering
// that is there say; where the ring leaves too little, he does another scene.
// The battery stands in the middle between the two, right over him: it draws in
// for so long, and is there again as they come back.
//
// Pure: no LVGL and no Arduino, so test_line runs it on the host.

enum RoomRow : uint8_t { ROOM_LABEL, ROOM_NUMBER, ROOM_UNDER, ROOM_ROWS, ROOM_MIDDLE = ROOM_ROWS, ROOM_STEPS };

// What a text paints where it belongs, in px from the middle of the glass.
struct RoomText { int16_t x0, y0, x1, y1; };                       // x1 <= x0: nothing
struct RoomGlass {
    RoomText text[2][ROOM_ROWS];
    RoomText middle;                   // the battery, if there are two columns
    int16_t  columns;                  // 1: it stands in the middle, above him, and can't step aside
    int16_t  feet, cell, rim;          // where he stands, one of his pixels, the inside of the inner ring
};
struct RoomPlan {
    bool     fits;                     // none of him comes over a text. If not, the steps are as large as the ring allows
    int16_t  step[ROOM_STEPS];         // so far each row goes out, the left one to the left and the right one to the right; the last: so much of the battery goes, of 100
    int16_t  first, last;              // from this drawing to that one he needs it; first > last: never
};
RoomPlan room_plan(const RoomGlass& g, const ClawdAnim* scene);
// Whether nothing of this drawing is over a text, now that the rows are so far out.
bool room_clear(const RoomGlass& g, const int16_t out[ROOM_STEPS], const ClawdAnim* scene, uint16_t frame);

// The way there and back.
#define ROOM_MS 300
struct RoomMove { int16_t from[ROOM_STEPS], to[ROOM_STEPS]; uint32_t since; };
void room_go(RoomMove* m, const int16_t to[ROOM_STEPS], uint32_t now);         // from where they are now
void room_at(const RoomMove* m, uint32_t now, int16_t out[ROOM_STEPS]);
static inline bool room_moving(const RoomMove* m, uint32_t now) { return now - m->since < ROOM_MS; }
