#pragma once
#include "world_internal.h"

// What the change between the meters and the world is made of (world_parts.c):
// things that stand anywhere on the panel, in its own pixels. They are put on
// a list for every picture, from the back to the front, and painted a few rows
// at a time by both cores.

// A line of lettering. x is where it is held: at 0 its left end, .5 its
// middle. y is the line it stands on.
typedef struct {
    const char* s;
    int face;
    float x, y, at;
    float size;                        // the height of its figures in pixels, 0: the font's own
    float sx, sy;                      // narrower, flatter
    float lay;                         // 0: its letters stand as LVGL sets them, 1: as the world does
    uint32_t ink;
    float alpha;
    int snap;                          // on whole pixels as long as it has its own size
} Text;
float text_cap(int face);              // the height of a font's figures
float text_width(const Text* t);
float text_width_to(const Text* t, int bytes);         // of so much of it

// A bar. x, y is the point of its middle line at part "at" of its length (0:
// where it begins).
typedef struct {
    float x, y, at;
    float len, th, r;                  // how long and thick, and how round its ends are
    float flat;                        // 1: its ends are cut off square, by the edge of the panel
    float fill, strip, pace, pace_w;   // in percent of its length; pace below 0: none
    float from, strip_from;            // where the first two begin
    float stand;                       // how much of its height the pace line has
    float whole;                       // 1: those in whole pixels, as the meters have them
    float lin;                         // 0: its edges mixed as LVGL does, 1: as the world does
    float alpha;
    uint32_t c[4];                     // track, fill, strip, pace line
} Bar;

void parts_clear(void);
void part_box(float x, float y, float w, float h, float r, uint32_t rgb, float alpha, float cut);
void part_text(const Text* t);
void part_bar(const Bar* b);
void part_icon(const uint8_t* alpha, int x, int y, int w, int h, uint32_t rgb);
void part_small(const uint8_t* bits, int w, int h, float x, float y, float size, uint32_t rgb);       // a drawing of 4 bits a pixel, smaller
void part_picture(const uint8_t* bits, int x, int y, int w, int h, uint16_t (*paint)(uint16_t));     // RGB565A8, all or nothing
void part_him(int anim, int frame, int mirrored, float x, float feet, int q);
void parts_paint(int y0, int y1, uint16_t* to, int x0, int w, int behind);
void parts_extent(int box[4]);         // makes the box (left, top, right, bottom) large enough for all of them

// ---- How they are kept

enum { PART_BOX, PART_TEXT, PART_BAR, PART_ICON, PART_HIM, PART_PICTURE };
enum { TEXT_LVGL, TEXT_WORLD, TEXT_SCALED };
#define QUARTER_R 40
typedef struct { int r; uint8_t opa[4 * QUARTER_R]; uint8_t from[QUARTER_R + 1], x[QUARTER_R + 1]; } Quarter;
typedef struct { const uint8_t* bits; uint8_t w, h; float x, y, sx, sy, across, down; } Letter2;     // the last two: 1 / sx, 1 / sy
typedef struct {
    Bar b;
    float start;
    uint16_t plain[4];
    float mark[7];                     // where it may change its colour, in pixels from its beginning
    uint16_t edge[3][33];              // the first three on the bare panel, by how much of the pixel they cover
} BarLook;
typedef struct {
    uint8_t kind, behind;              // behind: him, in the world
    int16_t x0, x1, y0, y1;
    uint16_t c;
    union {
        struct { float x, y, w, h, r; const Quarter *quarter, *within; int16_t opa, cut, exact; } box;
        struct { int16_t first, end, how, alpha; } text;
        struct { const uint8_t* alpha; int16_t x, w; } icon;
        struct { const uint8_t* bits; uint16_t (*paint)(uint16_t); int16_t x, w, h; } picture;
        struct { int32_t run0, run1; int16_t x; uint8_t q, mirrored; } him;
        int bar;
    };
} Part;
#define MAX_PARTS 48
#define MAX_PART_LETTERS 220
#define MAX_BARS 4
#define N_QUARTERS 8
typedef struct {
    Part list[MAX_PARTS];
    int count, behind, letter_count, bar_count, quarter_count;
    Letter2 letters[MAX_PART_LETTERS];
    BarLook bars[MAX_BARS];
    Quarter quarters[N_QUARTERS];
    uint16_t him_colors[N_CLAWD_COLORS];
} Parts;
extern Parts* parts;                   // the change's while there is one, else own_parts
extern Parts* own_parts;               // the world's own, for what he has to say (world_call.c)

// ---- Room to work in, that only needs to be there while the world is (vg_init)
typedef struct { float x0, y0, x1, y1; } WordBox;
#define MAX_BOXES 32
extern WordBox* word_boxes;            // of world_words.c

static inline uint16_t color_of(uint32_t rgb) { return rgb565(rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255); }
