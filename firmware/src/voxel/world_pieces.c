// Lettering of any size and at any place on the meters of a round panel, for an
// alert on its way (round_call.cpp): the list of world_parts.c, one of their own,
// painted into what LVGL is drawing. There is memory for it only as long as
// something moves.
#include "world_dial.h"
#include "world_parts.h"
#include <stdlib.h>
#include <string.h>

#define ICON_W 36
typedef struct { Parts parts; uint8_t icon[ICON_W * ICON_W / 2]; } Pieces;
static Pieces* moving;

int vg_pieces_open(void) {
    if (!moving) moving = calloc(1, sizeof(Pieces));
    return moving != 0;
}
void vg_pieces_close(void) {
    free(moving);
    moving = 0;
}
// The change to the world has a list too: it isn't touched.
static Parts* mine(void) {
    Parts* const was = parts;
    parts = &moving->parts;
    return was;
}
void vg_pieces_clear(void) {
    Parts* const was = mine();
    parts_clear();
    parts = was;
}
void vg_piece_text(int face, const char* s, float x, float y, float k, uint32_t rgb, float alpha) {
    Parts* const was = mine();
    const Text t = {.s = s, .face = face, .x = x, .y = y, .sx = k, .sy = k, .lay = 1, .ink = rgb, .alpha = alpha, .snap = k == 1};
    part_text(&t);
    parts = was;
}
void vg_piece_box(float x, float y, float w, float h, uint32_t rgb, float alpha) {
    Parts* const was = mine();
    part_box(x, y, w, h, h * .5f, rgb, alpha, 2000);
    parts = was;
}
// As a letter of a font: they can have any size.
void vg_piece_icon(const uint8_t* alpha, int w, int h, float x, float y, float k, uint32_t rgb) {
    Parts* const list = &moving->parts;
    if (w > ICON_W || h > ICON_W || list->count == MAX_PARTS || list->letter_count == MAX_PART_LETTERS) return;
    memset(moving->icon, 0, sizeof(moving->icon));
    for (int i = 0; i < w * h; i++) moving->icon[i >> 1] |= (alpha[i] >> 4) << (i & 1 ? 0 : 4);
    list->letters[list->letter_count] = (Letter2){moving->icon, w, h, x, y, k, k, 1 / k, 1 / k};
    Part* p = &list->list[list->count++];
    memset(p, 0, sizeof(*p));
    p->kind = PART_TEXT;
    p->x0 = (int16_t)floorf(x - 1);
    p->x1 = (int16_t)ceilf(x + w * k + 1);
    p->y0 = (int16_t)floorf(y - 1);
    p->y1 = (int16_t)ceilf(y + h * k + 1);
    p->c = color_of(rgb);
    p->text.first = list->letter_count++;
    p->text.end = list->letter_count;
    p->text.how = TEXT_SCALED;
    p->text.alpha = 32;
}
int vg_piece_place(int i, int box[4]) {
    if (!moving || i >= moving->parts.count) return 0;
    const Part* p = &moving->parts.list[i];
    box[0] = p->x0;
    box[1] = p->y0;
    box[2] = p->x1;
    box[3] = p->y1;
    return 1;
}
// The world has the two bytes of a pixel the other way round.
static void turn(uint16_t* line, int n) {
    for (int i = 0; i < n; i++) line[i] = (uint16_t)(line[i] << 8 | line[i] >> 8);
}
void vg_pieces_paint(int x0, int y0, int x1, int y1, uint16_t* to, int stride) {
    Parts* const was = mine();
    for (int y = y0; y < y1; y++) {
        int a = x1, b = x0;            // so much of the row has something on it
        for (int i = 0; i < parts->count; i++) {
            const Part* p = &parts->list[i];
            if (y < p->y0 || y >= p->y1) continue;
            if (p->x0 < a) a = p->x0;
            if (p->x1 > b) b = p->x1;
        }
        if (a < x0) a = x0;
        if (b > x1) b = x1;
        if (a >= b) continue;
        uint16_t* const line = to + (y - y0) * stride + a - x0;
        turn(line, b - a);
        parts_paint(y, y + 1, line, a, b - a, 0);
        turn(line, b - a);
    }
    parts = was;
}
