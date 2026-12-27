#pragma once
#include <stdint.h>

// The voxel world: a small live world of blocks where Clawd lives, with the
// clock and the usage on top of it. Plain C without Arduino, one renderer for the
// board (voxel_panel.cpp) and for pictures on a laptop (tools/voxel).
//
// Once: vg_glass, vg_init. Then for every picture vg_step (or vg_begin),
// vg_blocks_share, vg_prep, vg_shapes and vg_rows, in this order; what may run
// on two cores says so.

#ifdef __cplusplus
extern "C" {
#endif

#define VG_MAX_W 480                   // the largest panel, in pixels, as it is looked at
#define VG_MAX_H 600

// ---- The panel, and memory

// Before vg_init: the glass, w x h pixels as somebody sees it now (lying on
// its side they have changed places). corner: the radius of its corners in
// pixels, or VG_ROUND for a round one. What goes where on it is in
// world_layouts.c. 0: nothing there is small enough.
#define VG_ROUND (-1)
int vg_glass(int w, int h, int corner);
// The part of the panel this picture is in, in even pixels. 0: the world. The
// rest is bg, and only changes where vg_dirty says so. 1: during a change,
// what is different from the picture before; the rest stays.
int vg_window(int* x, int* y, int* w, int* h);
// It is painted in strips of so many lines, the first from row top on. Between
// vg_step and vg_shapes, when they are others than before: every strip gets a
// list of what is in it. Any other rows can be painted too, only not as fast.
void vg_strips(int top, int lines);
// bg: w x h pixels, for the bars. 0: not enough memory.
int vg_init(uint16_t* bg);
void vg_quit(void);                    // everything it took goes back
// 0 hands back the internal memory while nothing is drawn, and remembers
// everything else. 1 takes it again; 0 if there is none.
int vg_fast(int on);
// Where its tables go, zeroed. fast 2: has to be internal memory, 1: better if
// it is, 0: external is fine.
extern void* (*vg_alloc)(unsigned bytes, int fast);
extern void (*vg_release)(void*);

// ---- A picture

void vg_step(float dt);                // 1. where everything is, dt ms after the last picture. For something that runs for weeks
void vg_begin(float ms);               //    or: at this moment. When time runs backwards it starts from the first act
void vg_blocks_share(void);            // 2. every block. Call it on as many cores as you like, they share the rows
void vg_prep(void);                    // 3. once step 2 is done everywhere: who stands where, and the words
void vg_shapes(int near);              // 4. blocks to flat shapes: 0 what is far, on core 0, and 1 what is near, on core 1
// 5. Paint rows y0 to y1 from x0 on, w pixels each, in RGB565 with the bytes
// swapped. Any rows in any order on any core.
void vg_rows(int y0, int y1, uint16_t* buf, int x0, int w);
// Then the next piece of bg that has changed, 0 when there is none left. The
// panels take only even pixels, so that is all there is (an odd edge of the
// panel aside).
int vg_dirty(int* x, int* y, int* w, int* h);
// What the panel shows already needn't go there again. Once for every picture,
// after step 4 and before the first vg_dirty; everything: somebody else has
// drawn on the panel, or it was turned.
void vg_sending(int everything);
// Then for each strip of the window, counted from the top as vg_strips cuts it
// (2 lines or more), with its n pixels as vg_rows painted them: does it have to
// go to the panel? If so it has to go. The strips in any order, on any core.
int vg_strip_due(int strip, const uint16_t* pixels, int n);
void vg_time(float ms);                // 1 to 4 on one core, for the laptop only
void vg_reset(void);                   // back to the first act

// ---- What the glass has to tell

// Without it (vg_now never called) the world makes up days of its own, four
// minutes long.
typedef struct {
    float hour;                        // the local time of day, 0 to 24; below 0: nobody has said yet
    uint32_t epoch;                    // local wall clock in seconds, for the moon; 0: not known
    int16_t used[2];                   // percent of the current window and of the week; below 0: not known, never the same as 0
    int16_t fable;                     // percent of Fable's own weekly limit; below 0: none
    float pace[2];                     // where an even pace would be, in percent; below 0: no line
    uint8_t level[2];                  // the colour of a bar: 1 on pace, 2 ahead of it, 3 at the limit
    uint8_t none;                      // bit r: this account has no such limit, so there is no bar r either, and the other has the first place
    uint8_t stale;                     // what it says is old: bars and lines step back
    char clock[10];                    // as the meters say it; empty: none
    char word[40];                     // instead of a spinner word, as it is; empty: he has his own
    uint8_t name;                      // that is the name of an account: it has one size, whatever the name
    uint8_t plain;                     // it is a message: no star in front
} VgNow;
void vg_now(const VgNow* n);           // copied. As often as something changes; the hour every second or so
// While the meters are up nobody asks for pictures, but the numbers go on. Then
// this, after vg_now, a few pieces of the bars at a time: else the first picture
// of the next change has them all to paint. How many are still to come.
int vg_keep_up(int most);
// Of the bars, as 0xRRGGBB: track, on pace, ahead, at the limit, Fable, the
// pace line.
void vg_colours(const uint32_t rgb[6]);

// ---- The change between the meters and the world (world_change.c)

// What the meters look like, measured on the live widgets: pixels of the
// panel, colours as 0xRRGGBB, fonts as somebody drew them (an lv_font_t).
typedef struct { int16_t x, y, w, h, r; uint32_t c; } VgBox;           // r: of its corners
typedef struct { char s[64]; const void* font; int16_t x, y; uint32_t c; } VgLine;       // from x on, on the line y. An empty one isn't there
typedef struct {
    VgBox card, pill, bar;
    VgLine percent, title, reset;      // title: in the pill
    VgBox fill, strip, pace;           // on the bar, from the bottom up: what is used, Fable's part of it, the pace line. w 0: not there
    int16_t strip_to;                  // the strip has the corners of the fill and is cut off here
} VgMeter;                             // on a round glass only the three lines, the rest are the world's own rings
typedef struct VgMeters {
    uint32_t bg;
    uint8_t opa, count;                // of the cards, 255: all there; and how many there are, 1 or 2
    VgLine clock, half, word;          // half: on a round glass AM or PM, beside the clock
    VgMeter meter[2];
    struct { const uint8_t* alpha; int16_t x, y, w, h; uint32_t c; } battery;            // 8 bits a pixel; 0: none
    struct {
        int16_t x, feet, cell, home;   // his middle now, his feet and cells in the corner, and where he sits there
        uint8_t here, up, left;        // 0 he is out, 1 he sits, 2 he walks, left: that way; up: cells he is off the ground
        int16_t large_feet, large_cell;            // he walks there as large as he is during an alert; 0: he doesn't
    } him;
    // What he is busy with where he stands, on a round glass: the official
    // animation (vg_anim), its drawings and their ms, and where in it he is.
    struct { const uint16_t* holds; int16_t anim, frames, frame, ms; } act;              // frames 0: nothing
    struct { const uint8_t* bits; int16_t x, y, w, h; } big;                             // the picture of him looking in over the right edge, colours and then alpha (RGB565A8); bits 0: he doesn't
    uint16_t (*paint)(uint16_t rgb565);                                                  // his colours in this theme; 0: as they are
    // On a round panel (ui_round.cpp) there are no cards: of a meter only title,
    // percent and reset are there, each a line of its own, and instead of a
    // percent nobody knows a stroke, in bar. The rings and the clock between
    // their ends are the world's own already, down to the last pixel: of the
    // clock only the colours matter. opa is that of the three lines alone.
    uint8_t round;
    uint32_t floor;                    // the colour of the lines of the one he stands on (world_floor.c)
} VgMeters;
// Gets it ready, from the meters or from the world, and leaves for the other
// side. 0: not enough memory. From then on vg_step moves it along.
int vg_change(const VgMeters* m, int from_world);
int vg_anim(const char* name);         // the number of an official animation, -1: the world doesn't have it
void vg_change_turn(int to_world);     // on the way or not: that is where it is to end
void vg_change_meters(const VgMeters* m);   // they have changed
// 0: there is none, the world is as ever. 1: under way. 2: it has come to its
// end at the meters, and stays there until vg_change_end.
int vg_changing(void);
void vg_change_jump(void);             // straight to where it is headed: nobody is looking
void vg_change_end(void);              // now, wherever it is: the world is as ever
int vg_change_to_world(void);          // where it is headed
float vg_change_at(void);              // how far it is, in seconds from the meters
extern float vg_change_stop;           // it stops there, below 0: it doesn't
float vg_spinner(char* word, int bytes);    // the word the world has up now, and the ms the star has been turning

// ---- Clawd

// Claude needs you: from wherever he is he comes up to the glass, for ms or
// until vg_calm.
void vg_call(float ms);
int vg_calm(void);                     // you have seen it. 0: there was nothing to calm
int vg_calling(void);                  // he is at the glass, or on his way
void vg_cheer(void);                   // a window has started over
void vg_leave(void);                   // he finishes what he is doing, nicely, and goes on to something else
void vg_play(int act);                 // the same, but this act next
int vg_act(void);
int vg_seg(void);                      // 0 its way in, 1 its loop, 2 its way out
int vg_acts(void);
void vg_where(char* out, int size);    // the places on the stage, the oldest first: its number, how far it is moved, how old it is in ms, for `voxel`
const char* vg_name(int act);

// How hard Claude works. 0 quiet: he is at home, 1 busy: a trip now and then,
// 2 flat out: a breath at home between two, all nine places in turn, -1: by the
// clock of the made-up day.
extern float vg_night[2];               // hours of the day: from when to when he sleeps if nobody works. The same twice: never
extern float vg_idle;                   // so many ms nobody has worked, also before this was shown. Below 0: the world counts for itself
extern int vg_level;
extern float vg_gap;                   // busy: at least so many ms at home between two trips; flat out about a seventh of it
extern int vg_seed;                    // the order of the spinner words, and of his trips; 0: no chance in those
float vg_light(float quiet_ms, float dt);   // for an OLED (world_wander.c)
extern int vg_wanders;                 // 1: all of the picture goes on by a pixel a minute, so nothing burns in
extern int vg_fps;                     // above 0: written on the glass
extern int vg_prims, vg_blocks;        // how many shapes and blocks the picture has

// ---- The weather over his home (world_weather.c)

// 0: always clear. 1: its own, from the local date and hour. 2: it snows, and
// all is white. A change takes its time; what has happened while nobody looked
// is simply there. 3 and 4 are kept for rain and mist.
extern int vg_weather;
void vg_snow(float cover, float fall); // to try it: so much lies and so much comes down, from now on. Below 0: vg_weather again
void vg_snow_now(float* cover, float* fall);
void vg_weather_at(uint32_t epoch, float* fall, float* cover);         // what 1 makes of a local time
float vg_aurora_at(uint32_t epoch);    // how strong the northern lights are then, 0 to 1, if it is dark and snow lies

// For tests:
extern float vg_pace;                  // 1: every loop as long as directed. 3: a third of it, so he is three times as restless
extern float vg_start;                 // where on his walk around home he begins, in cells from his cottage's end
extern int vg_laps;                    // so often he has been round when the world begins
extern uint32_t vg_epoch;              // local wall clock at midnight before the first made-up day, for the moon

// ---- Letters

// The first is its own (world_data.h), the others somebody has to bring
// (world_fonts.c).
enum {
    VG_CLK,                            // the clock
    VG_S12, VG_S14, VG_S16, VG_S18, VG_S20, VG_S24, VG_S28,   // Styrene
    VG_T34, VG_T44, VG_T56,            // Tiempos
    VG_M18, VG_M20, VG_M24, VG_M32,            // mono, for the spinner
    VG_FACES,
    VG_OTHERS = 6                      // so many more (vg_face)
};
typedef struct {
    const uint8_t* bits;               // 4 bits a pixel without gaps between rows; 0: a solid block
    uint8_t w, h;
    int8_t dx;
    int16_t dy;
    float adv;
} VgGlyph;
int vg_glyph(int face, uint32_t ch, VgGlyph* g);
float vg_kern(int face, uint32_t a, uint32_t b);   // how much closer b stands to an a before it
// Of any other font: its number from here on, the same every time. VG_FACES: no room for more.
int vg_face(const void* font);
int vg_advance(int face, uint32_t ch, uint32_t next);        // from this letter to the next as LVGL has it, in whole pixels

#ifdef __cplusplus
}
#endif
