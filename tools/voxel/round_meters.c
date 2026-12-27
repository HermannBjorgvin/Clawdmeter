// For round_meters.py: the pieces of the change between the two screens, alone
// on black, as the world paints them.
#include "world_parts.h"
#include "world_dial.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void round_him(uint16_t* to, int w, int h, int middle, int feet, int cell) {
    Parts* const the_worlds = parts;
    parts = calloc(1, sizeof(Parts));
    memset(to, 0, w * h * 2);
    for (int i = 0; i < 29; i++) parts->him_colors[i] = CLAWD_565[i];
    parts_clear();
    part_him(ANIM_WALKING, 0, 0, middle, feet, cell);
    parts_paint(0, h, to, 0, w, 0);
    free(parts);
    parts = the_worlds;
}

// The spinner word on its way back to rest, in every picture that can be the
// last one: how many of the 160 light a pixel beyond the box that is painted
// again when it rests. Those are left standing, unless the places of the pieces
// are painted again too (close_pieces in ui_round.cpp): beyond them, which is
// the second number, there must never be one.
int round_beside(int w, int h, int* beyond_the_pieces) {
    static const char* const STARS[] = {"\xC2\xB7", "\xE2\x9C\xBB", "\xE2\x9C\xBD", "\xE2\x9C\xB6", "\xE2\x9C\xB3", "\xE2\x9C\xA2"};
    uint16_t* const to = malloc(w * h * 2);
    const int y = h / 2;
    int words = 0;
    *beyond_the_pieces = 0;
    for (int i = 0; i < N_SPINNER_WORDS; i++) {
        char s[40];
        snprintf(s, sizeof(s), "  %s\xE2\x80\xA6", SPINNER_WORDS[i]);
        const char* star = STARS[i % 6];
        const float wide = vg_text_width(VG_M20, s), x = (int)(w * .5f - wide * .5f + .5f);
        int at_rest[2][4], found = 0;
        vg_text_box(VG_M20, s, x, y, at_rest[0]);
        vg_text_box(VG_M20, star, x, y, at_rest[1]);
        for (int ms = 1; ms < 50; ms++) {
            float a = ms * .001f / .18f;
            a *= a * (3 - 2 * a);
            const float k = 1 - a, middle = x + wide * .5f;
            vg_pieces_open();
            vg_pieces_clear();
            for (int j = 0; j < 2; j++) vg_piece_text(VG_M20, j ? star : s, middle + (x - middle) * k, y - (1 - k) * vg_capital(VG_M20) * .5f, k, 0xd97757, 1);
            int place[2][4];
            for (int j = 0; j < 2; j++) if (!vg_piece_place(j, place[j])) memset(place[j], 0, sizeof(place[j]));
            memset(to, 0, w * h * 2);
            vg_pieces_paint(0, 0, w, h, to, w);
            for (int p = 0; p < w * h; p++) {
                if (!to[p]) continue;
                int in[2] = {0, 0};
                for (int j = 0; j < 2; j++) for (int q = 0; q < 2; q++) {
                    const int* b = q ? place[j] : at_rest[j];
                    in[q] |= p % w >= b[0] && p % w < b[2] && p / w >= b[1] && p / w < b[3];
                }
                found |= !in[0];
                *beyond_the_pieces += !in[1];
            }
            vg_pieces_close();
        }
        words += found;
    }
    free(to);
    return words;
}
