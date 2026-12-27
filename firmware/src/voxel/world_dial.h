#pragma once
#include "world.h"

// What the two screens of a round panel have in common: Voxel World, and the
// meters while it is off (ui_round.cpp). The rings, the clock and the word are
// the same in both to the pixel, so all of it is here once. Unlike the rest of
// the world it asks nothing about the panel it was set up for, and works on
// every chip.

#ifdef __cplusplus
extern "C" {
#endif

// ---- Where things are (world_layouts.c), in pixels of the panel

typedef struct {
    int16_t size, middle;              // the panel, and its middle
    int16_t clock, word;               // the lines they stand on, both in the middle
    uint8_t clock_face, half_face;     // the fonts of the figures, and of AM and PM beside them
    int16_t feet, cell;                // Clawd at home: where he stands, and one of his pixels
    int16_t horizon;                   // of the floor under him
    int16_t hole;                      // how far the world reaches, from the middle
    int16_t rings[2][2];               // 0 the session, 1 the week around it: from which radius to which
    float open;                        // and so far from the top both begin and end, in radians: the clock stands there
    int16_t say[2], say_close[2];      // the two lines of an alert, and in a small font
    uint8_t say_face, say_small, word_face;            // the fonts
} VgDial;
int vg_dial(int w, int h, VgDial* d);  // 0: too small for any

// ---- The two rings (world_bars.c)

typedef struct {
    float fill, fable, pace;           // what is shown, in hundredths of the bar; pace below 0: none
    float sweep;                       // so far along the new colour has come
    int level, level_before;           // the colour: 1 on pace, 2 ahead, 3 at the limit
} VgBar;
enum { MARK_BEGIN, MARK_FILL, MARK_FABLE, MARK_PACE, MARK_END, N_MARKS };
typedef struct {
    int16_t size, rings[2][2];         // as in VgDial
    uint8_t bent;                      // 0: they are straight bars (only in the world)
    float end_r;                       // how round their ends are
    float open, opens;                 // so far from the top the rings begin and end now, and with a clock in between. Without one they are closed
    uint8_t all;                       // that has changed: all of both has to be painted again, and what is between their ends
    VgBar bar[2];
    uint8_t changed[2][100];           // these hundredths have to be painted again
    uint8_t none, stale;               // as in VgNow, as painted
    uint8_t palette[2][6][3];          // of each: see vg_colours
    uint8_t ground[3];                 // an old number's ring is dimmed towards this: black, unless set
    uint8_t raw;                       // vg_rings_row paints in the order the panel takes the bytes, not in LVGL's
    uint16_t plain[2][4];              // the colours of the plain parts, ready to use
    int16_t mark[2][N_MARKS][2];       // and where they change
} VgRings;
void vg_rings_init(VgRings* g, const VgDial* d);
void vg_rings_colours(VgRings* g, int r, const uint32_t rgb[6]);     // of one: see vg_colours
void vg_rings_set(VgRings* g, const VgNow* n);         // as they belong, at once
void vg_rings_tick(VgRings* g, const VgNow* n);        // 20 ms nearer to that
void vg_rings_ready(VgRings* g, const VgNow* n);       // before vg_rings_piece and vg_rings_row: whether they are there, and stale
static inline int vg_rings_open(const VgRings* g) { return g->open >= .95f * g->opens; }      // there is room for the clock
// The next piece that has changed. 0: there is none left.
int vg_rings_piece(VgRings* g, int* x, int* y, int* w, int* h);
// Columns x0 to x1 of row y, over what is there: to[0] is column x0, RGB565 as
// LVGL has it. Nothing between the rings, or inside them, is touched.
void vg_rings_row(const VgRings* g, int y, int x0, int x1, uint16_t* to);

void bars_open(VgRings* room);         // the world's own are there from now on, in the default colours until vg_colours says others. 0: it has none

// ---- The floor he stands on (world_floor.c)

// As vg_rings_row, in this colour.
void vg_floor_row(const VgDial* d, int y, int x0, int x1, uint32_t rgb, uint16_t* to);
void vg_floor_box(const VgDial* d, int box[4]);        // left, top, right, bottom of it

// ---- Lettering (world_words.c)

float vg_text_width(int face, const char* s);
// The clock in the opening of the rings, "3:17 AM": the figures in the middle of
// the glass, and AM or PM ("" with 24 hours) hangs small beside them.
typedef struct { char figures[8], half[4]; int x, half_x; } VgDialClock;       // from x on, in pixels of the panel
VgDialClock vg_dial_clock(int face, int half_face, int middle, int line, const char* clock);
// Rows y0 to y1 and columns x0 to x1 of a text that begins at x and stands on
// line y, over what is there, k of 32 parts: to is pixel x0, y0, and a row has
// stride pixels. RGB565 as LVGL has it.
void vg_text_paint(int face, const char* s, float x, int y, uint32_t rgb, int k, int x0, int y0, int x1, int y1, uint16_t* to, int stride);
void vg_text_box(int face, const char* s, float x, int y, int box[4]);        // left, top, right, bottom of what it paints
int vg_capital(int face);              // how high one is
// How wide a text on line y may be, around the middle.
float vg_dial_room(const VgDial* d, int face, int y);
// An alert over two lines, or one: which font both of them get, and where they
// stand. The same as when he comes to the glass with it in the world.
int vg_dial_say(const VgDial* d, const char* first, const char* second, int y[2]);

// ---- Things on their way (world_pieces.c)
// A list of lettering at any size, painted from the first to the last. It takes
// some 16 KB, so it is only there while something moves.
int  vg_pieces_open(void);             // 0: no memory
void vg_pieces_close(void);
void vg_pieces_clear(void);
void vg_piece_text(int face, const char* s, float x, float y, float k, uint32_t rgb, float alpha);     // k of its size, from x on; at 1 on whole pixels
void vg_piece_box(float x, float y, float w, float h, uint32_t rgb, float alpha);
void vg_piece_icon(const uint8_t* alpha, int w, int h, float x, float y, float k, uint32_t rgb);       // one of them, up to 36 x 36
int  vg_piece_place(int i, int box[4]);                // where the i-th is. 0: there are no more
void vg_pieces_paint(int x0, int y0, int x1, int y1, uint16_t* to, int stride);        // as vg_text_paint

#ifdef __cplusplus
}
#endif
