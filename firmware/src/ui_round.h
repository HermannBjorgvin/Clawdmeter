#pragma once
#include <lvgl.h>
#include "round_facts.h"
#include "round_room.h"
#include "theme_palette.h"
#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif

// The S3 image has this screen, and the simulator. The C6 and the classic ESP32
// have no memory to spare and wait for it: a round panel on one of those (a
// self-built board) keeps the screen of ui.cpp.
#if !defined(ESP_PLATFORM) || CONFIG_IDF_TARGET_ESP32S3
#define ROUND_SCREEN 1
#else
#define ROUND_SCREEN 0
#endif

// The meters of a round panel: two rings with a clock between their ends, two
// columns, a floor of tiles with Clawd on it (mascot_line.cpp) and a word under it. ui.cpp decides what they
// say and calls this; the square panels' cards are its own.
//
// It lies on the same places as Voxel World (voxel/world_dial.h), and the rings,
// the clock and the word are painted by the same code, so a tap between the
// two moves none of them by a pixel.

// Builds it on `scr`, in the order from the back to the front: what is behind
// Clawd, then (after the mascot was made) what is in front of him.
bool round_create(lv_obj_t* scr);      // false: no such panel
void round_create_front(lv_obj_t* scr);
void round_destroy(void);              // the widgets are gone (ui_relayout)
#if ROUND_SCREEN
bool round_on(void);
#else
// Nobody calls the rest then, and the linker leaves it out.
static inline bool round_on(void) { return false; }
#endif

int  round_feet(void);                 // the line his feet are on, his middle and one of his pixels
int  round_middle(void);
int  round_cell(void);
int  round_rim(void);                  // from the middle to the inside of the innermost ring there is: he goes behind it

enum RoundView : uint8_t { ROUND_PAIR, ROUND_METERS };
// d: the last numbers, null: none yet (see round_facts).
void round_show(const RoundFacts& f, RoundView view, bool at_once);
// The line under him: "✻ Pondering…". star "": none. Colour and place are its own.
void round_word(const char* star, const char* text);
float round_word_width(const char* line);              // star and all
float round_word_room(void);
void round_battery(const uint8_t* alpha, const uint8_t* alpha_small, bool turns);     // the alpha of its 36 px and its 24 px drawing; turns: it may stand upright. It stays where it is
void round_pair(const char* const lines[3], const char* note, bool note_bright);
void round_alert(const char* message); // it comes, and with "" it goes
void round_settle(void);               // it needn't: nobody sees it
bool round_moving(void);
void round_theme(void);                // a new palette
void round_tick(void);

// Room for him (round_room.h): the two columns step aside while he does a scene
// that reaches up between them.
bool round_fits(const ClawdAnim* scene);               // with what is written there now
const RoomPlan& round_room(const ClawdAnim* scene);    // what he does now, null: nothing. It is kept up to date until the next one
void round_step_aside(bool out);       // for that scene, or back
bool round_clear(uint16_t frame);                      // this drawing of it hides no text, or as few as ever

// Every text and where it is, for the change to Voxel World (voxel/world.h).
void round_measure(VgMeters* m);
void round_measure_word(VgMeters* m);
