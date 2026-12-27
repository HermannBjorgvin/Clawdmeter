#pragma once
#include "mascot.h"
#include "ui_round.h"

// Clawd on the line of a round panel (ui_round.cpp): mascot.cpp hands every call
// over to him there. He is always the same size, 5 px a cell, stands in the
// middle, and does everything he does where he stands. When he leaves he
// walks out behind the ring, always to the right, and comes back the same way.
//
// There is no picture of him in memory: his cells are painted straight into what
// is being drawn, and only those that changed are drawn again. So it works
// the same on chips without PSRAM.

// x: the middle he stands in, feet: the line under him.
lv_obj_t* line_create(lv_obj_t* scr, int x, int feet, int cell);
void line_destroy(void);
#if ROUND_SCREEN
bool line_on(void);
#else
static inline bool line_on(void) { return false; }
#endif

void line_tick(void);
bool line_seated(void);
bool line_away(void);
bool line_busy(void);
bool line_acting(void);
bool line_free(void);
bool line_out(void);
void line_autonomy(bool on);
bool line_act(const char* anim, uint8_t times, bool snappy, uint16_t speed_pct);
bool line_perform(const char* scene, uint32_t loop_ms);                // one of the performer's, where he stands
bool line_fits(const char* scene);     // he hides no text with it, once the columns have stepped aside (round_room.h)
void line_leave(uint16_t speed_pct);
void line_return(uint16_t speed_pct);
bool line_hurry_home(void);
bool line_stroll(void);
void line_place_away(void);
void line_reset(void);
MascotPlace line_place(void);
void line_attention(bool on, bool to_seat);
bool line_in_attention(void);
void line_set_minimal(bool on);
void line_repaint(void);
