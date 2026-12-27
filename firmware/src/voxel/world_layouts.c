// What goes where: one Layout for every size of glass. This is the only file
// that has to change to give a screen another look.
//
// To make one: copy the entry nearest to it, set name, w and h, and look at
//   python3 tools/voxel/matrix.py <w>x<h>
// again and again. Everything is in pixels of the panel, from its top left
// corner; the fields are explained in world_internal.h. The panels and the
// radius of their corners are in tools/voxel/panels.py. Things to know:
//
// - He stands CAMERA_H (19.8) * pixels[0] rows below horizon[0], and the same
//   with pixels[2] and horizon[1] at the glass. Whole pixels only.
// - His acts were made for a window 74 of his pixels wide. With fewer than 55
//   the larger ones are cut off at the sides.
// - The rows of the window under him are what the world has as a foreground.
// - With cards and bars the clock is all there is in the sky, and it is the one
//   of the meters: the same font, dx and row as layout.cpp has them there, in
//   both ways of telling the time (clock_ampm is the one with AM and PM, where
//   that is another), so on a tap it stays where it is. matrix.py says so if it
//   doesn't. Where the meters have none, or a small one only because Clawd and
//   the battery are beside it, it is as large as there is sky for it.
// - On a round glass the rings are open at the top and it stands between their
//   ends (open), over the edge of the world, with AM and PM small beside it
//   (clock_half). The meters there have the same one (vg_dial, ui_round.cpp).
// - The sky under that is the world's. The sun and the moon have a lane on
//   either side, orb_dx from the middle. Above the lanes a text may use the
//   whole width, beside them it stays 4 pixels away: best is a lane that ends
//   right under the header. On a wide glass there is one lane, at the left, and
//   they take turns.
// - The picture goes on behind the clock, up to the top of the glass. It is
//   darker there, all its light it has from quiet_rows under quiet_from on.
// - Nearer or further is pixels[0] and horizon[0], and with them what hangs on
//   the horizon: quiet_rows, orb_top and glow_rows.
// - A spinner word that is too wide is passed over, so a smaller font there means more
//   words. Only a message, and the name of an account, may get a smaller one.
// - The last row of the lower bar loses at most half a pixel at each end, and
//   that with a corner 6 pixels larger than the drawing says.
// - The large glasses the C6 has too are drawn at half the size there, and
//   doubled: his pixels and the horizon have to be even then (half).
//
// A panel that isn't here gets the largest layout that fits on it, moved to
// its middle: what is over the world by half of the rows to spare, the bars
// and what is under them by all of them.
#include "world_internal.h"
#include "world_dial.h"

static const Layout LAYOUTS[] = {
    // ---- Round: the bars are rings, the word stands on the ground
    {
        .name = "round", .w = 466, .h = 466, .round = 1,
        .hole = 184,
        .pixels = {5, 7, 12}, .horizon = {250, 134},
        .open = 38, .clock = {VG_T56, 0, 66}, .clock_half = VG_S20, .fps = {VG_S18, 0, 409},
        .say = {{VG_T44, 0, 124}, {VG_T44, 0, 170}}, .say_small = VG_S24, .say_close = {128, 160},
        .quiet_from = 80, .quiet_rows = 60, .starless = {{0, 108, 0, 72}},
        .word = {VG_M20, 0, 384},             // a row lower six of the words have no room
        .rings = {{188, 206}, {211, 229}},
        .orb_pixel = 4, .orb_dx = 120, .orb_top = 192, .stars = 92, .star_rows = 229, .glow_rows = 150,
    },
    // ---- The world across the whole width, the bars and the word under it
    {
        .name = "square", .w = 480, .h = 480,
        .window = {0, 0, 480, 360},
        .pixels = {6, 8, 14}, .horizon = {212, 93.2f}, .half = {6, 212},
        .clock = {VG_T56, 16, 76}, .fps = {VG_S18, 0, 355},
        .quiet_from = 92, .quiet_rows = 60, .starless = {{16, 124, 28, 86}},
        .word = {VG_M32, 0, 452}, .word_top = 420,
        .bar_y = {363, 387}, .bar_h = 21,            // three rows between them; with corners of 72 the last row still loses nothing
        .orb_pixel = 5, .orb_dx = 186, .orb_top = 120, .stars = 74, .star_rows = 180, .glow_rows = 180,
    },
    {
        .name = "tall 450", .w = 450, .h = 600,
        .window = {0, 0, 450, 468},
        .pixels = {6, 8, 14}, .horizon = {307, 188},
        .clock = {VG_T56, 16, 76}, .fps = {VG_S18, 0, 462},
        .quiet_from = 92, .quiet_rows = 76, .starless = {{16, 124, 28, 86}},
        .word = {VG_M32, 0, 572}, .word_top = 524,
        .bar_y = {471, 497}, .bar_h = 23,
        .orb_pixel = 5, .orb_dx = 172, .orb_top = 154, .stars = 100, .star_rows = 250, .glow_rows = 260,
    },
    {
        .name = "tall 410", .w = 410, .h = 502,       // corners of 114: the bars end 110 rows above the foot
        .window = {0, 0, 410, 348},
        .pixels = {5, 7, 12}, .horizon = {224, 122},
        .clock = {VG_T56, 16, 76}, .clock_ampm = {VG_T34, 16, 69}, .fps = {VG_S18, 0, 342},
        .quiet_from = 92, .quiet_rows = 60, .starless = {{16, 80, 28, 86}},
        .word = {VG_M32, 0, 446}, .word_top = 396,
        .bar_y = {351, 373}, .bar_h = 19,
        .orb_pixel = 4, .orb_dx = 156, .orb_top = 128, .stars = 74, .star_rows = 190, .glow_rows = 190,
    },
    {
        .name = "tall 368", .w = 368, .h = 448,
        .window = {0, 0, 368, 348},
        .pixels = {5, 7, 11}, .horizon = {217, 138}, .half = {4, 236},
        .clock = {VG_T56, 16, 76}, .clock_ampm = {VG_T34, 16, 69}, .fps = {VG_S18, 0, 342},
        .quiet_from = 92, .quiet_rows = 60, .starless = {{16, 80, 28, 86}},
        .word = {VG_M24, 0, 428}, .word_top = 396,
        .bar_y = {351, 373}, .bar_h = 19,
        .orb_pixel = 4, .orb_dx = 140, .orb_top = 126, .stars = 64, .star_rows = 180, .glow_rows = 184,
    },
    {
        .name = "tall 320", .w = 320, .h = 480,
        .window = {0, 0, 320, 390},
        .pixels = {5, 7, 10}, .horizon = {264, 202},
        .clock = {VG_T44, 1, 41}, .clock_ampm = {VG_T34, 1, 38}, .fps = {VG_S18, 0, 384},
        .quiet_from = 50, .quiet_rows = 60, .starless = {{1, 80, 2, 50}},
        .word = {VG_M24, 0, 463}, .word_top = 432,
        .bar_y = {393, 413}, .bar_h = 17,
        .orb_pixel = 4, .orb_dx = 114, .orb_top = 132, .stars = 64, .star_rows = 220, .glow_rows = 224,
    },
    {
        .name = "wide 480", .w = 480, .h = 320,
        .window = {0, 0, 480, 244},
        .pixels = {5, 6, 8}, .horizon = {122, 88},
        .clock = {VG_T34, 8, 32}, .fps = {VG_S18, 0, 238},
        .quiet_from = 42, .quiet_rows = 50, .starless = {{8, 80, 2, 41}},
        .word = {VG_M24, 0, 308}, .word_top = 282,
        .bar_y = {247, 265}, .bar_h = 15,
        .orb_pixel = 4, .orb_dx = 168, .orb_top = 52, .orb_one = 1, .stars = 64, .star_rows = 100,
    },
    // ---- The small ones
    {
        .name = "tall 240", .w = 240, .h = 320,
        .window = {0, 0, 240, 256},
        .pixels = {4, 5, 7}, .horizon = {161, 121},
        .clock = {VG_T34, 8, 32}, .fps = {VG_S12, 0, 250},
        .quiet_from = 42, .quiet_rows = 44, .starless = {{8, 80, 2, 41}},
        .word = {VG_M18, 0, 311}, .word_top = 290,
        .bar_y = {259, 275}, .bar_h = 13,
        .orb_pixel = 3, .orb_dx = 86, .orb_top = 100, .stars = 40, .star_rows = 130, .glow_rows = 136,
    },
    {
        .name = "tall 240 low", .w = 240, .h = 284,    // corners of 38
        .window = {0, 0, 240, 218},
        .pixels = {3, 4, 6}, .horizon = {146, 103},
        .clock = {VG_T34, 8, 32}, .fps = {VG_S12, 0, 212},
        .quiet_from = 42, .quiet_rows = 40, .starless = {{8, 80, 2, 41}},
        .word = {VG_M18, 0, 271}, .word_top = 250,
        .bar_y = {221, 235}, .bar_h = 12,
        .orb_pixel = 3, .orb_dx = 86, .orb_top = 94, .stars = 34, .star_rows = 110, .glow_rows = 124,
    },
    {
        .name = "square 240", .w = 240, .h = 240,
        .window = {0, 0, 240, 186},
        .pixels = {3, 4, 6}, .horizon = {112, 71},
        .clock = {VG_T34, 8, 32}, .fps = {VG_S12, 0, 180},
        .quiet_from = 42, .quiet_rows = 36, .starless = {{8, 80, 2, 41}},
        .word = {VG_M18, 0, 233}, .word_top = 214,
        .bar_y = {189, 202}, .bar_h = 11,
        .orb_pixel = 2, .orb_dx = 98, .orb_top = 64, .stars = 30, .star_rows = 90, .glow_rows = 96,
    },
    {
        .name = "wide 320", .w = 320, .h = 240,
        .window = {0, 0, 320, 188},
        .pixels = {4, 5, 7}, .horizon = {96, 56.4f},
        .clock = {VG_T34, 8, 32}, .fps = {VG_S12, 0, 182},
        .quiet_from = 38, .quiet_rows = 36, .starless = {{8, 80, 2, 41}},
        .word = {VG_M18, 0, 234}, .word_top = 216,
        .bar_y = {191, 204}, .bar_h = 11,
        .orb_pixel = 3, .orb_dx = 112, .orb_top = 44, .orb_one = 1, .stars = 34, .star_rows = 86,
    },
    {
        .name = "wide 284", .w = 284, .h = 240,        // corners of 38
        .window = {0, 0, 284, 180},
        .pixels = {3, 4, 6}, .horizon = {109, 68},
        .clock = {VG_T34, 8, 32}, .fps = {VG_S12, 0, 174},
        .quiet_from = 42, .quiet_rows = 36, .starless = {{8, 80, 2, 41}},
        .word = {VG_M18, 0, 228}, .word_top = 206,
        .bar_y = {183, 194}, .bar_h = 9,
        .orb_pixel = 2, .orb_dx = 112, .orb_top = 60, .stars = 34, .star_rows = 90, .glow_rows = 94,
    },
    {
        .name = "wide 172", .w = 320, .h = 170,        // corners of 23
        .window = {0, 0, 320, 128},
        .pixels = {3, 3, 5}, .horizon = {60, 28},
        .clock = {VG_T34, 8, 32}, .fps = {VG_S12, 0, 124},
        .quiet_from = 36, .quiet_rows = 20, .starless = {{8, 80, 2, 41}},
        .word = {VG_M18, 0, 165}, .word_top = 148,
        .bar_y = {130, 139}, .bar_h = 7,
        .orb_pixel = 2, .orb_dx = 112, .orb_top = 28, .orb_one = 1, .stars = 28, .star_rows = 50,
    },
    {
        .name = "tall 170", .w = 170, .h = 320,
        .window = {0, 0, 170, 262},
        .pixels = {3, 4, 5}, .horizon = {192, 171},
        .clock = {VG_T34, 0, 40}, .fps = {VG_S12, 0, 256},
        .quiet_from = 50, .quiet_rows = 36, .starless = {{0, 78, 9, 49}},
        .word = {VG_M18, 0, 310}, .word_top = 291,
        .bar_y = {265, 278}, .bar_h = 11,
        .orb_pixel = 2, .orb_dx = 58, .orb_top = 92, .stars = 34, .star_rows = 160, .glow_rows = 160,
    },
    {
        .name = "tall 135", .w = 135, .h = 240,
        .window = {0, 0, 135, 198},
        .pixels = {3, 3, 5}, .horizon = {131, 92},
        .clock = {VG_T34, 0, 34}, .clock_ampm = {VG_S24, 0, 31}, .fps = {VG_S12, 0, 192},
        .quiet_from = 44, .quiet_rows = 36, .starless = {{0, 62, 3, 43}},
        .word = {VG_M18, 0, 236}, .word_top = 219, .no_star = 1,
        .bar_y = {201, 211}, .bar_h = 8,
        .orb_pixel = 2, .orb_dx = 44, .orb_top = 78, .stars = 24, .star_rows = 120, .glow_rows = 110,
    },
};

Layout layout;

int layout_choose(int w, int h, int round) {
    const Layout* best = 0;
    for (int i = 0; i < (int)(sizeof(LAYOUTS) / sizeof(LAYOUTS[0])); i++) {
        const Layout* l = &LAYOUTS[i];
        if (l->round == round && l->w <= w && l->h <= h && (!best || l->w * l->h > best->w * best->h)) best = l;
    }
    if (!best) return 0;
    layout = *best;

    const int more = h - layout.h, over = more / 2;
    layout.w = w;
    layout.h = h;
    layout.window.right += w - best->w;
    layout.window.bottom += more;
    if (round) {                       // the rings stay on the edge
        layout.hole += over;
        for (int i = 0; i < 4; i++) layout.rings[i / 2][i & 1] += over;
    }
    Line* const lines[] = {&layout.say[0], &layout.say[1], &layout.clock};      // but the clock of the meters, which stay at the top
    for (int i = 0; i < (round ? 3 : 2); i++) if (lines[i]->y) lines[i]->y += over;
    int16_t* const middle[] = {&layout.quiet_from, &layout.starless[0].top, &layout.starless[0].bottom, &layout.starless[1].bottom};
    for (int i = 0; i < (int)(sizeof(middle) / sizeof(middle[0])); i++) *middle[i] += over;
    for (int i = 0; i < 2; i++) if (layout.say_close[i]) layout.say_close[i] += over;
    layout.horizon[0] += over;
    layout.horizon[1] += over;
    layout.orb_top += over;
    if (!round) layout.star_rows += over;
    const int under = round ? over : more;             // on a round one there is nothing below the world
    layout.word.y += under;
    if (layout.word_top) layout.word_top += under;
    if (layout.fps.y) layout.fps.y += under;
    layout.bar_y[0] += under;
    layout.bar_y[1] += under;
    return 1;
}

// For the meters of a round panel. Never while a picture is being drawn.
int vg_dial(int w, int h, VgDial* d) {
    const Layout now = layout;
    const int there = w == h && layout_choose(w, h, 1);
    const Layout l = layout;
    layout = now;
    if (!there) return 0;
    d->size = w;
    d->middle = w / 2;
    d->clock = l.clock.y;
    d->clock_face = l.clock.face;
    d->half_face = l.clock_half;
    d->open = l.open * (6.2831853f / 360);
    d->word = l.word.y;
    d->word_face = l.word.face;
    d->cell = l.pixels[0];
    d->horizon = l.horizon[0];
    d->feet = (int16_t)(l.horizon[0] + CAMERA_H * l.pixels[0] + .5f);
    d->hole = l.hole;
    d->say_face = l.say[0].face;
    d->say_small = l.say_small;
    for (int i = 0; i < 2; i++) {
        d->say[i] = l.say[i].y;
        d->say_close[i] = l.say_close[i];
    }
    for (int i = 0; i < 4; i++) d->rings[i / 2][i & 1] = l.rings[i / 2][i & 1];
    return 1;
}
