// One glass through everything that matters: the pictures and the checks of
// matrix.py. Knows the inside of the renderer (world_internal.h).
//
//   matrix <w> <h> <corner> <folder> <pictures|all> [half]
//
// half: there is a board that draws the world at half the size, and doubles it.
// Writes <folder>/<state>.565 for every state, and on stdout a line for each
// thing it has to say, fields divided by tabs:
//   problem <kind> <where> <text>     something is wrong
//   note    <kind> <where> <text>     good to know
#include "world_parts.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint16_t unpainted;                    // -DFIND_HOLES (world_paint.c)
#define PINK 0xf8f8                    // that nothing in the world has
#define FRAME (1000 / 48.0f)

static uint16_t *panel_background, *pixels;
static const char* where = "";         // the state, or the act
static int half;                       // some board draws at half the size

// ---- What it has to say: the same thing only once, with how often

static struct { char kind[24], where[24], text[160]; int problem, count; float worst; } said[400];
static int said_count;
static void say(int problem, const char* kind, float how_bad, const char* format, ...) {
    char text[160];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    for (int i = 0; i < said_count; i++) {
        if (said[i].problem != problem || strcmp(said[i].kind, kind) || strcmp(said[i].where, where)) continue;
        said[i].count++;
        if (how_bad > said[i].worst) {
            said[i].worst = how_bad;
            strcpy(said[i].text, text);
        }
        return;
    }
    if (said_count == 400) return;
    snprintf(said[said_count].kind, sizeof(said[0].kind), "%s", kind);
    snprintf(said[said_count].where, sizeof(said[0].where), "%s", where);
    strcpy(said[said_count].text, text);
    said[said_count].problem = problem;
    said[said_count].worst = how_bad;
    said[said_count++].count = 1;
}
static void say_all(void) {
    for (int i = 0; i < said_count; i++) {
        printf("%s\t%s\t%s\t%s", said[i].problem ? "problem" : "note", said[i].kind, said[i].where, said[i].text);
        if (said[i].count > 1) printf(" (%d times)", said[i].count);
        printf("\n");
    }
}

// ---- What is where

// The picture's own columns that can be seen on row y, of the window or of all
// of the glass.
static int seen(int x, int y, int window) {
    int left, right;
    if (y + glass.dy < 0 || y + glass.dy >= glass.h || (window && (y < glass.top || y >= glass.bottom))) return 0;
    if (window && layout.round && y < glass.gap) return abs(2 * x + 1 - 2 * CENTER) < 2 * half_width(y) + 6;
    if (window && layout.round)        // there is a black rim around the window
        return (x + .5f - CENTER) * (x + .5f - CENTER) + (y + .5f - CENTER) * (y + .5f - CENTER) < (glass.hole + 3) * (glass.hole + 3);
    glass_visible(y, y + 1, window, &left, &right);
    return x >= left && x < right;
}
extern Letter* letters;
int probe_letters(void);               // how many there are
int probe_orb(int which, float out[3]);
enum { SUN, MOON };
static const char* const ORBS[2] = {"sun", "moon"};

// Every inked pixel of a letter.
#define INK_OF(l, x, y) \
    for (int y = 0; y < (l)->h; y++) for (int x = 0, n_ = y * (l)->w; x < (l)->w; x++, n_++) \
        if (!(l)->bits || ((n_ & 1 ? (l)->bits[n_ >> 1] & 15 : (l)->bits[n_ >> 1] >> 4) > 5))

static int is_dot(const Letter* l) {
    VgGlyph g;
    for (int face = VG_CLK + 1; face < VG_FACES; face++) if (vg_glyph(face, '.', &g) && g.bits == l->bits) return 1;
    return 0;
}

enum { MOST = 24 };
static int box[MOST][4], boxes;        // around every text
static void check_words(void) {
    int id[MOST], cut = 0;
    boxes = 0;
    for (int i = 0; i < probe_letters(); i++) {
        const Letter* l = &letters[i];
        if (l->alpha < 8 || !l->h) continue;
        INK_OF(l, x, y) cut += !seen(l->x + x, l->y + y, 1);
        int k = 0;
        while (k < boxes && id[k] != l->text) k++;
        if (k == boxes) {
            if (boxes == MOST) continue;
            id[boxes++] = l->text;
            box[k][0] = l->x; box[k][1] = l->y; box[k][2] = l->x + l->w; box[k][3] = l->y + l->h;
            continue;
        }
        if (l->x < box[k][0]) box[k][0] = l->x;
        if (l->y < box[k][1]) box[k][1] = l->y;
        if (l->x + l->w > box[k][2]) box[k][2] = l->x + l->w;
        if (l->y + l->h > box[k][3]) box[k][3] = l->y + l->h;
    }
    int c[4];                          // and what the window has of the clock between the ends of the rings
    if (clock_box(c) && boxes < MOST) {
        const int half = half_width(c[3] - 1 - glass.dy);
        if (CENTER - half > c[0] - glass.dx) c[0] = CENTER - half + glass.dx;
        if (CENTER + half < c[2] - glass.dx) c[2] = CENTER + half + glass.dx;
        box[boxes][0] = c[0] - glass.dx; box[boxes][1] = c[1] - glass.dy; box[boxes][2] = c[2] - glass.dx; box[boxes][3] = c[3] - glass.dy;
        id[boxes++] = -1;
    }
    for (int i = 0, dots = 0; i < probe_letters(); i++) {
        const Letter* l = &letters[i];
        dots = l->bits && is_dot(l) ? dots && l[-1].text == l->text ? dots + 1 : 1 : 0;
        if (dots == 3) say(1, "words left out", 1, "a line ends in ... at %.1f s", pic.ms / 1000);
    }
    if (cut) say(cut > 8, "words cut", cut, "%d pixels of the lettering lie outside the window at %.1f s", cut, pic.ms / 1000);
    for (int a = 0; a < boxes; a++) {
        for (int b = a + 1; b < boxes; b++) {
            const int across = (box[a][2] < box[b][2] ? box[a][2] : box[b][2]) - (box[a][0] > box[b][0] ? box[a][0] : box[b][0]);
            const int down = (box[a][3] < box[b][3] ? box[a][3] : box[b][3]) - (box[a][1] > box[b][1] ? box[a][1] : box[b][1]);
            if (!memcmp(box[a], box[b], sizeof(box[a]))) continue;      // the two halves of an icon
            if (across > 0 && down > 1)
                say(1, "words overlap", across * down, "two texts share %d x %d pixels at x %d, y %d", across, down,
                    (box[a][0] > box[b][0] ? box[a][0] : box[b][0]) + glass.dx, (box[a][1] > box[b][1] ? box[a][1] : box[b][1]) + glass.dy);
        }
    }
}
// Under this row there is land in front of the sun and the moon, whatever
// stands on it.
static float land_from(void) { return pic.horizon + CAMERA_H * glass.focal / FAR_Z; }
// They are whole or behind the land, and stay 2 pixels away from every text.
// After check_words() and draw().
static void check_discs(void) {
    const float land = land_from();
    int seen_of[2] = {0, 0};
    for (int which = 0; which < 2; which++) {
        float orb[3];
        int cut = 0, on_text = 0;
        if (!probe_orb(which, orb)) continue;
        for (int y = (int)(orb[1] - orb[2]) - 2; y < orb[1] + orb[2] + 2 && y < land; y++) {
            for (int x = (int)(orb[0] - orb[2]) - 2; x < orb[0] + orb[2] + 2; x++) {
                const float dx = x + .5f - orb[0], dy = y + .5f - orb[1], away = sqrtf(dx * dx + dy * dy) - orb[2];
                if (away < 0) {
                    seen_of[which]++;
                    cut += !seen(x, y, 1);
                }
                for (int a = 0; a < boxes && away < 2; a++) on_text += x >= box[a][0] && x < box[a][2] && y >= box[a][1] && y < box[a][3];
            }
        }
        if (cut) say(1, "disc cut", cut, "%d pixels of the %s are outside the window at %.1f h", cut, ORBS[which], hour_of_day());
        if (on_text) say(1, "words on a disc", on_text, "%d pixels of a text are less than 2 from the %s at x %.0f, y %.0f, at %.1f h", on_text, ORBS[which], orb[0] + glass.dx, orb[1] + glass.dy, hour_of_day());
    }
    if (layout.orb_one && seen_of[SUN] && seen_of[MOON]) say(1, "words on a disc", 1, "the sun and the moon are both in the one lane at %.1f h", hour_of_day());
}
// Bars, rings and the word under them, where the corner takes a piece of them.
static void check_background(void) {
    int word = 0, bar = 0, bar_row = 0;
    for (int row = 0; row < glass.h; row++) {
        int left, right, lost = 0;
        glass_visible(row - glass.dy, row - glass.dy + 1, 0, &left, &right);
        left += glass.dx;
        for (int x = 0; x < left; x++) lost += background[row * glass.w + x] != 0 || background[row * glass.w + glass.w - 1 - x] != 0;
        if (layout.word_top && row >= layout.word_top) word += lost;
        else if (lost > bar) {
            bar = lost;
            bar_row = row;
        }
    }
    if (told.none & 1) {               // one bar, in the first place, or one ring, in the week's
        int first = 0, second = 0;
        for (int x = 0; x < glass.w; x++) {
            const float r1 = (layout.rings[1][0] + layout.rings[1][1]) * .5f, r2 = (layout.rings[0][0] + layout.rings[0][1]) * .5f;
            if (layout.round) {
                const float a = 1.571f + layout.open * .01745f + (x + .5f) * (6.283f - 2 * layout.open * .01745f) / glass.w;        // from one end to the other, sinf(a) is up
                first += background[(int)(glass.h * .5f - r1 * sinf(a)) * glass.w + (int)(glass.w * .5f + r1 * cosf(a))] != 0;
                second += background[(int)(glass.h * .5f - r2 * sinf(a)) * glass.w + (int)(glass.w * .5f + r2 * cosf(a))] != 0;
            } else {
                first += background[(layout.bar_y[0] + layout.bar_h / 2) * glass.w + x] != 0;
                second += background[(layout.bar_y[1] + layout.bar_h / 2) * glass.w + x] != 0;
            }
        }
        if (first < glass.w * 9 / 10 || second) say(1, "second bar", 1, "one meter, and %d%% of its place and %d%% of the other are painted", 100 * first / glass.w, 100 * second / glass.w);
    }
    if (word) say(1, "word cut", word, "%d pixels of the spinner word lie under the corner", word);
    if (bar > (layout.round ? 0 : 1)) say(1, "bars cut", bar, "the corner takes %d pixels of a bar on row %d", bar, bar_row);
}
// The clock between the ends of the rings keeps 8 pixels off them and off the
// edge of the glass, and its figures stand in the middle.
static void check_clock(void) {
    static uint16_t line[VG_MAX_W];
    int b[4], ring = 0, edge = 0;
    if (!clock_box(b)) return;
    for (int y = b[1]; y < b[3]; y++) {
        memset(line, 0, sizeof(line));
        clock_row(y, 0, glass.w, line);
        for (int x = b[0]; x < b[2]; x++) {
            const float dx = x + .5f - glass.w * .5f, dy = y + .5f - glass.h * .5f, d = sqrtf(dx * dx + dy * dy);
            if (!line[x]) continue;
            edge += d > glass.w * .5f - 8;
            ring += d > layout.rings[0][0] - 8 && d < layout.rings[1][1] + 8 && (layout.open * .01745f - atan2f(fabsf(dx), -dy)) * d < 8;
        }
    }
    if (ring) say(1, "words on a bar", ring, "%d pixels of the clock %s are nearer than 8 to a ring", ring, told.clock);
    if (edge) say(1, "words cut", edge, "%d pixels of the clock %s are nearer than 8 to the edge of the glass", edge, told.clock);
}
// How much of him is outside the window, and how much of the number behind him.
static void check_him(void) {
    static uint8_t* taken;
    int all = 0, out[4] = {0};
    float water = 1e9f;                // afloat, what is under the water line is out of sight anyway (water_line)
    if (pic.afloat > 0) {
        int k = row_count - 1;
        while (k > 0 && rows[k].far_z > pic.z + .01f) k--;
        for (int i = 0; i < rows[k].count; i++) {
            const float y = screen_y(row_blocks[k][i].h, glass.focal / rows[k].far_z) + 1;
            if (fabsf((rows[k].first + i + .5f) * rows[k].size - pic.x) < 36 && (water > 1e8f || y > water)) water = y;
        }
    }
    if (!taken) taken = malloc((size_t)glass.w * glass.h);
    memset(taken, 0, (size_t)glass.w * glass.h);
    for (int i = him->run0; i < him->run1; i++) {
        const Run* r = &CLAWD_RUNS[i];
        for (int c = r->from; c < r->to; c++) {
            const int cell = pic.mirrored ? 54 - c : c;
            const int x = (int)floorf(him->left + (cell + .5f) * pic.zoom), y = (int)floorf(him->top + (r->row + .5f) * pic.zoom);
            if (y >= water) continue;
            all++;
            if (y < glass.top) out[0]++;
            else if (y >= glass.bottom) out[1]++;
            else if (!seen(x, y, 1)) out[2 + (x > CENTER)]++;
        }
        const int x0 = (int)(him->left + (pic.mirrored ? 55 - r->to : r->from) * pic.zoom) + glass.dx, x1 = x0 + (int)((r->to - r->from) * pic.zoom + .5f);
        for (int y = (int)(him->top + r->row * pic.zoom) + glass.dy; y < (int)(him->top + (r->row + 1) * pic.zoom + .5f) + glass.dy; y++)
            for (int x = x0; x < x1; x++) if (x >= 0 && x < glass.w && y >= 0 && y < glass.h) taken[y * glass.w + x] = 1;
    }
    const int lost = out[0] + out[1] + out[2] + out[3];
    const float share = 100.0f * lost / (all ? all : 1);
    // As he comes down close to the glass he crouches, and more of his feet are behind the bars for that moment.
    const int lands = ACTS[player.act].kind == KIND_GLASS && player.seg == SEG_OUT && pic.anim == ANIM_JUMPING_HAPPY && lost == out[1];
    if (share > 3)
        say(share > (lands ? 15 : 12), "Clawd cut", share, "%.0f%% of him is cut off (top %d, bottom %d, left %d, right %d cells) at %.1f s, part %d", share, out[0], out[1], out[2], out[3],
            pic.ms / 1000, player.seg);
    int ink = 0, hidden = 0;
    for (int i = 0; i < probe_letters(); i++) {
        const Letter* l = &letters[i];
        if (l->alpha < 8 || l->front) continue;
        INK_OF(l, x, y) {
            const int px = l->x + x + glass.dx, py = l->y + y + glass.dy;
            ink++;
            if (px >= 0 && px < glass.w && py >= 0 && py < glass.h) hidden += taken[py * glass.w + px];
        }
    }
    const float behind = 100.0f * hidden / (ink ? ink : 1);
    if (behind > 5) say(behind > 25 && ACTS[player.act].kind != KIND_TRIP, "words behind him", behind, "he hides %.0f%% of what is written behind him at %.1f s", behind, pic.ms / 1000);
}

// ---- Drawing

static void shapes_now(void) {
    vg_blocks_share();
    vg_prep();
}
// Shapes that find no room are left out without a word. One line for the glass.
static int store_most;
static void check_store(void) {
    const int used = bundle_count[0] + bundle_count[1];
    if (used <= store_most) return;
    store_most = used;
    const char* const at = where;
    where = "";
    say(used > MAX_BUNDLES * 3 / 4 || vg_prims > MAX_SHAPES * 7 / 8, "store of shapes", used, "%d of %d bundles for the lists, %d of %d shapes: %s at %.1f s", used, MAX_BUNDLES, vg_prims, MAX_SHAPES, at, pic.ms / 1000);
    where = at;
}
static void draw(void) {
    vg_shapes(0);
    vg_shapes(1);
    check_store();
    vg_rows(0, glass.h, pixels, 0, glass.w);
}
// Pixels of the ground that nothing was painted on. Just under the horizon
// some places end in the dark.
static void check_holes(void) {
    const int from = (int)pic.horizon + 10 * layout.pixels[0], to = glass.bottom;
    int holes = 0, at_x = 0, at_y = 0;
    unpainted = PINK;
    draw();
    unpainted = 0;
    for (int y = from; y < to; y++) {
        for (int x = CENTER - half_width(y); x < CENTER + half_width(y); x++) {
            if (pixels[(y + glass.dy) * glass.w + x + glass.dx] != PINK || !seen(x, y, 1)) continue;
            if (!holes++) {
                at_x = x + glass.dx;
                at_y = y + glass.dy;
            }
        }
    }
    if (holes) say(1, "holes", holes, "%d unpainted pixels, the first at %d, %d, at %.1f s in part %d", holes, at_x, at_y, pic.ms / 1000, player.seg);
}
static void check_limits(void) {
    if (row_count == MAX_ROWS && rows[row_count - 1].far_z < FAR_Z - 24) say(1, "too much", FAR_Z - rows[row_count - 1].far_z, "the rows end %.0f cells away", rows[row_count - 1].far_z);
    else if (row_count && row_count < MAX_ROWS && rows[row_count - 1].far_z < FAR_Z - 16) say(1, "too much", 1, "more than %d blocks, the land ends at %.0f", MAX_BLOCKS, rows[row_count - 1].far_z);
    for (int k = 0; k < row_count; k++) {
        const float half = (glass.right - glass.left) * .5f * rows[k].far_z / glass.focal;
        if (distance_light(rows[k].near_z) > .03f && (rows[k].first + rows[k].count) * rows[k].size < pic.cam_x + half - 1) {
            say(1, "too much", 1, "a row at %d ends inside the picture", rows[k].z);
            break;
        }
    }
    if (prop_count == MAX_PROPS) say(1, "too much", 1, "more than %d props", MAX_PROPS);
    if (probe_letters() == MAX_LETTERS) say(1, "too much", 1, "more than %d letters", MAX_LETTERS);
}
// The picture goes on behind the clock, and yet one reads it at every hour: its letters are at least three times as
// bright as nearly everything they stand before, and all in all more than that. The same picture without it.
#define READS 3.0f
#define SPECKS 12                      // percent: a gull, the light in a window
static float reads_least = 99, reads_s, reads_cam;
static float luminance(uint16_t swapped) {
    const uint16_t c = swapped << 8 | swapped >> 8;
    const float r = (c >> 11) / 31.0f, g = (c >> 5 & 63) / 63.0f, b = (c & 31) / 31.0f;
    return .2126f * powf(r, 2.2f) + .7152f * powf(g, 2.2f) + .0722f * powf(b, 2.2f);
}
static void check_reads(void) {
    static uint16_t line[VG_MAX_W];
    uint8_t alphas[MAX_LETTERS];
    const int letters_now = probe_letters(), open = layout.open;
    int box[4] = {9999, 9999, -1, -1}, dim = 0, all = 0;
    float sum = 0;
    if (!clock_box(box)) for (int i = 0; i < letters_now; i++) {
        const Letter* l = &letters[i];
        if (l->y + glass.dy > layout.clock.y || l->alpha < 8) continue;
        box[0] = fminf(box[0], l->x + glass.dx), box[1] = fminf(box[1], l->y + glass.dy);
        box[2] = fmaxf(box[2], l->x + l->w + glass.dx), box[3] = fmaxf(box[3], l->y + l->h + glass.dy);
    }
    if (box[2] <= box[0] || change.on) return;
    for (int i = 0; i < letters_now; i++) alphas[i] = letters[i].alpha, letters[i].alpha = 0;
    layout.open = 0;
    for (int y = box[1]; y < box[3]; y++) {
        vg_rows(y, y + 1, line, 0, glass.w);
        for (int x = box[0]; x < box[2]; x++, all++) {
            const float contrast = .995f / (luminance(line[x]) + .05f);
            sum += contrast;
            dim += contrast < READS;
        }
    }
    layout.open = open;
    for (int i = 0; i < letters_now; i++) letters[i].alpha = alphas[i];
    const float share = 100.0f * dim / all, mean = sum / all;
    if (mean < reads_least) reads_least = mean, reads_s = pic.ms / 1000, reads_cam = pic.cam_x;
    if (share > SPECKS || mean < 1.5f * READS) say(1, "the clock", share, "%.0f%% of what is behind the clock is too bright to read it, on average it is %.1f times as bright, at %.0f cells and %.1f s, hour %.1f", share, mean, pic.cam_x, pic.ms / 1000, told.hour);
}
// The clock is there in its own font.
static void check_face(void) {
    Written w[N_WRITTEN];
    words_written(w);
    const Written* const c = &w[WRITTEN_CLOCK];
    const int face = (layout.clock_ampm.y && strchr(c->s, 'M') ? &layout.clock_ampm : &layout.clock)->face;
    if (c->s[0] && c->face != face) say(1, "size changes", 1, "the clock is in font %d, not in %d", c->face, face);
}
static void check_picture(void) {
    check_words();
    check_background();
    check_clock();
    check_him();
    check_limits();
    check_face();
}

// ---- Things that jump, or come out of nowhere

static struct Seen { int id; float x, half, grown, z; } props_before[MAX_PROPS];
static int props_before_count = -1;
static float before_x, before_zoom, before_cam, before_cam_z;
static int restless(int id) {          // they come and go, or fly about, by themselves
    return (id >= PROP_PUFF0 && id <= PROP_FLAKE1) || (id >= PROP_FIRE0 && id <= PROP_FIRE2) || (id >= PROP_BUNNY0 && id <= PROP_RFLY1) || id == PROP_BUNNY0L || id == PROP_BUNNY1L || (id >= PROP_ROBINL && id <= PROP_RFLY1L) || (id >= PROP_ROBIN_AT_US && id <= PROP_ROBIN_SLEEPS) || id == PROP_MOLE || id == PROP_STAR || id == PROP_TAXI0 ||
           id == PROP_TAXI1 || id == PROP_WHALE0 || id == PROP_WHALE1 || id == PROP_BLIMP || id == PROP_BALLOON || id == PROP_BIRDS0 || id == PROP_BIRDS1 || id == PROP_WIND0 || id == PROP_WIND1;
}
static int family(int id) {            // drawings of the same thing
    static const uint8_t same[][2] = {{PROP_TAXI0, PROP_TAXI1}, {PROP_RAT0, PROP_RAT1}, {PROP_FLAGA0, PROP_FLAGC1}, {PROP_WHEEL0, PROP_WHEEL2}, {PROP_BUG0, PROP_BUG1},
                                      {PROP_NEON0, PROP_NEON1}, {PROP_MILL0, PROP_MILL3}, {PROP_DUCKR, PROP_KIDL}, {PROP_DUCKWR0, PROP_KIDWL1}, {PROP_BUGL0, PROP_BUGUP}, {PROP_SHEEP0R, PROP_SHEEP1L}, {PROP_SNAIL0, PROP_SNAIL1}};
    if (id >= GUEST) return GUEST;
    if (id >= TOWN_PROP) {             // a thing of the town in one of its ages; and whatever a small one does, it is he
        for (int k = 0; k < N_TOWN_THINGS; k++) if (town_is(id, k) >= 0) return k <= TOWN_FOREMAN ? TOWN_PROP : TOWN_PROP + (k << 3) + town_is(id, k);
        return id;
    }
    for (int i = 0; i < (int)(sizeof(same) / sizeof(same[0])); i++) if (id >= same[i][0] && id <= same[i][1]) return same[i][0] == PROP_DUCKWR0 ? PROP_DUCKR : same[i][0] == PROP_BUGL0 ? PROP_BUG0 : same[i][0];
    return id;
}
// Wholly behind a house: it isn't put there at all (house_covers), as long as he isn't on his way to another place.
// And a room is there from the moment before its door opens until the one after it is shut.
static float covered_was[3];           // in the picture before: z, and from where to where on the glass
static void covered_now(float* c) {
    const float q = glass.focal / fmaxf(house_covers.z, 1);
    c[0] = house_covers.z;
    c[1] = screen_x(house_covers.left, q);
    c[2] = screen_x(house_covers.right, q);
}
static int behind_house(const struct Seen* p, float there) {
    float c[3];
    covered_now(c);
    return (c[0] > 0 && p->z > c[0] && fmaxf(p->x, there) - p->half > c[1] && fminf(p->x, there) + p->half < c[2]) ||
           (covered_was[0] > 0 && p->z > covered_was[0] && fmaxf(p->x, there) - p->half > covered_was[1] && fminf(p->x, there) + p->half < covered_was[2]);
}
static int room_was;                   // in the picture before
static int behind_door(const struct Seen* p) { return room_was != way_in.on && p->z > way_in.z; }
static void gone(const struct Seen* these, int n, const struct Seen* those, int m, float moved, float moved_z, const char* what) {        // the camera, to the side and into the picture
    const float reach = (glass.right - glass.left) * .5f - 4;
    for (int i = 0; i < n; i++) {
        const struct Seen* p = &these[i];
        if (p->grown < .93f || (p->id < GUEST && restless(p->id))) continue;
        if (family(p->id) == PROP_BUG0 && p->z > 250) continue;        // thrown: it comes down behind the far woods
        const float z = p->z + moved_z, there = CENTER + (p->x - CENTER) * p->z / fmaxf(z, 1) + moved * glass.focal / fmaxf(z, 1);
        if (behind_house(p, there) || behind_door(p) || p->z < 6) continue;        // so near the doorway is wider than the glass
        if (fabsf(p->x - CENTER) - p->half > reach || fabsf(there - CENTER) - p->half > reach) continue;
        int k = 0;
        while (k < m && !(family(those[k].id) == family(p->id) && fabsf(those[k].z - z) < 6 && fabsf(those[k].x - there) <= 9 * fmaxf(hurry, 1))) k++;       // everything is faster while he is called
        if (k == m) say(1, "pops", p->half, "prop %d of world_data.h %s in plain view, %.0f pixels from the middle and %.0f wide, at %.1f s", p->id, what, p->x - CENTER, 2 * p->half, pic.ms / 1000);
    }
}
// ---- Nothing in front of or behind a letter
//
// Whoever moves about at home stays clear of every single letter. In pixels of the panel,
// whole boxes. Not the word at the foot of the glass: that is in front of everything.

static struct { float x0, y0, x1, y1; } inks[MAX_LETTERS];
static int ink_count;
static void ink_add(float x, float y, float w, float h) {
    if (w <= 0 || h <= 0 || ink_count == MAX_LETTERS) return;
    inks[ink_count].x0 = x;
    inks[ink_count].y0 = y;
    inks[ink_count].x1 = x + w;
    inks[ink_count++].y1 = y + h;
}
static void ink_now(void) {
    ink_count = 0;
    for (int i = 0; i < probe_letters(); i++) if (letters[i].alpha >= 8 && !letters[i].front) ink_add(letters[i].x + glass.dx, letters[i].y + glass.dy, letters[i].w, letters[i].h);
}
// Pixels of letters under that box.
static float on_letters(float x0, float y0, float x1, float y1) {
    float all = 0;
    for (int i = 0; i < ink_count; i++) {
        const float w = fminf(x1, inks[i].x1) - fmaxf(x0, inks[i].x0), h = fminf(y1, inks[i].y1) - fmaxf(y0, inks[i].y0);
        if (w > 1 && h > 1) all += w * h;
    }
    return all;
}
static int creature(int id) {
    return (id >= PROP_BUNNY0 && id <= PROP_RFLY1) || id == PROP_BUNNY0L || id == PROP_BUNNY1L || (id >= PROP_ROBINL && id <= PROP_RFLY1L) || (id >= PROP_ROBIN_AT_US && id <= PROP_ROBIN_SLEEPS) || id == PROP_SEED || id == PROP_STAR || id == PROP_BFLYA0 || id == PROP_BFLYA1 || id == PROP_BFLYB0 || id == PROP_BFLYB1 || id == PROP_FLAKE0 || id == PROP_FLAKE1 ||
           family(id) == PROP_BUG0 || family(id) == PROP_DUCKR;
}
static void check_behind(void) {
    // Whatever rises in a room stays under its ceiling, which on a low glass is at the clock.
    if (PLACES[stage_top()->place].inside && stage_count == 1) for (int i = 0; i < prop_count; i++) {
        const Prop* p = &props[i];
        if (p->id < PROP_PUFF0 || p->id > PROP_PUFF2) continue;
        const float zoom = glass.focal / p->z, top = screen_y(p->h, zoom) - 3 * p->scale * zoom, ends = glass.top;
        if (top < ends) say(1, "over the room", ends - top, "smoke is %.0f pixels over the end of its wall, at %.1f s", ends - top, pic.ms / 1000);
    }
    ink_now();
    // Up at the glass the land comes up to the clock, with whoever is on it.
    if (pic.nearness < 7 && stage_top()->place == PLACE_HOME && stage_count == 1) for (int i = 0; i < prop_count; i++) {
        const Prop* p = &props[i];
        if (p->id >= GUEST || !creature(p->id) || p->grown < .5f) continue;
        const float zoom = glass.focal / p->z, size = zoom * p->scale, half = art_of(p->id).w * size * .5f, x = screen_x(p->x, zoom) + glass.dx, foot = screen_y(p->h, zoom) + glass.dy, on = on_letters(x - half, foot - art_of(p->id).h * size, x + half, foot);
        if (on > 8) say(1, "behind words", on, "prop %d of world_data.h has %.0f pixels of letters in its box, at x %.0f, y %.0f%s, at %.2f s", p->id, on, x, foot, calling() ? ", somebody is needed" : "", pic.ms / 1000);
    }
}
static void check_steady(void) {
    static struct Seen now[MAX_PROPS];
    const float cam = pic.cam_x, x = screen_x(pic.x, pic.zoom);
    for (int i = 0; i < prop_count; i++) {
        const float zoom = glass.focal / props[i].z, off = props[i].id < GUEST && family(props[i].id) == TOWN_PROP ? props[i].mirrored ? 3 : -3 : 0;        // a small one stands on one side of his drawing, and turns round: he, ten cells wide, and not what he holds
        now[i] = (struct Seen){props[i].id, screen_x(props[i].x + off, zoom), (off ? 10 : props[i].id < GUEST ? art_of(props[i].id).w : 56) * zoom * props[i].scale * .5f, props[i].grown * props[i].built, props[i].z};      // hardly begun, or all but taken down: nobody sees that go
    }
    if (props_before_count >= 0) {
        if (fabsf(x - before_x) > fmaxf(9, .8f * pic.zoom)) say(1, "Clawd jumps", fabsf(x - before_x), "%.1f pixels to the side at %.1f s", x - before_x, pic.ms / 1000);
        if (fabsf(pic.zoom - before_zoom) > (.045f * (layout.pixels[2] - layout.pixels[0]) + .02f) * hurry)        // he is faster when he is called, and answered
            say(1, "Clawd jumps", 9 * fabsf(pic.zoom - before_zoom), "from %.2f to %.2f pixels a cell at %.1f s", before_zoom, pic.zoom, pic.ms / 1000);
        if (fabsf(cam - before_cam) < 60) {
            gone(props_before, props_before_count, now, prop_count, before_cam - cam, before_cam_z - pic.cam_z, "is gone");
            gone(now, prop_count, props_before, props_before_count, cam - before_cam, pic.cam_z - before_cam_z, "is suddenly there");
        }
    }
    memcpy(props_before, now, sizeof(now));
    props_before_count = prop_count;
    room_was = way_in.on;
    covered_now(covered_was);
    before_x = x;
    before_zoom = pic.zoom;
    before_cam = cam;
    before_cam_z = pic.cam_z;
}

// ---- The states

// In as many words as a message may have.
// Local midnights: a spring day, when it is the same time of day for the sun as by the clock (world_sun.h), and the shortest and the longest day.
#define SPRING 1805500800u
#define MIDWINTER 1797811200u
#define MIDSUMMER 1813536000u
static VgNow typical(void) {
    VgNow n;
    memset(&n, 0, sizeof(n));
    n.hour = 10.4f;
    n.epoch = SPRING;
    n.used[0] = 42; n.used[1] = 67;
    n.fable = 31;
    n.pace[0] = 55; n.pace[1] = 48;
    n.level[0] = 1; n.level[1] = 2;
    strcpy(n.clock, "10:24");
    return n;
}
// The longest that voxel.cpp's tell() can come up with.
static VgNow longest(void) {
    VgNow n = typical();
    n.used[0] = n.used[1] = 100; n.fable = 100; n.level[0] = n.level[1] = 3;
    n.hour = 22.7f;
    strcpy(n.clock, "10:48 PM");
    strcpy(n.word, "Auto: ~/.claude-work-account-2");
    n.name = 1;
    return n;
}
static void step_to(float t) {
    vg_begin(t);
    shapes_now();
    check_picture();
}
static void begin(const VgNow* n, float x) {
    vg_level = 0;
    vg_pace = 1;
    vg_start = x;
    vg_now(n);
    vg_reset();
    vg_begin(0);
}
static void picture(const char* folder, const char* name, float t) {
    char path[600];
    where = name;
    step_to(t);
    check_reads();
    draw();
    check_discs();
    snprintf(path, sizeof(path), "%s/%s.565", folder, name);
    FILE* f = fopen(path, "wb");
    if (!f) exit(1);
    fwrite(pixels, 2, (size_t)glass.w * glass.h, f);
    fclose(f);
}
static int act_named(const char* name) {
    for (int i = 0; i < vg_acts(); i++) if (!strcmp(vg_name(i), name)) return i;
    fprintf(stderr, "no act %s\n", name);
    exit(1);
}
static void play(const char* act) {
    vg_begin(300);
    vg_play(act_named(act));
}
// So far before the trumpet, and before the sign with his address, that nobody
// in the scenes there is in sight yet.
#define SCENE_CONCERT (ZONE_ORCHARD * ZONE_W - 50)
#define SCENE_BUG (HOME_LAP - 70)
static float called(void) {            // until he waits, his words up
    float t = 1000;
    vg_begin(t);
    vg_call(60000);
    while (t < 30000 && !(calling() && player.seg == SEG_LOOP && pic.nearness < 7.01f)) vg_begin(t += 20);
    return t;
}
static void states(const char* folder) {
    VgNow n = typical();
    begin(&n, 64);
    picture(folder, "day", 5200);
    n.hour = 12.6f; strcpy(n.clock, "12:36");
    begin(&n, ZONE_FIELDS * ZONE_W + 10);
    picture(folder, "noon", 5000);
    n.hour = 19.2f; strcpy(n.clock, "19:12");
    begin(&n, ZONE_HILLS * ZONE_W + 60);
    picture(folder, "sunset", 5000);
    n.hour = 22.4f; strcpy(n.clock, "22:24");
    begin(&n, ZONE_CAMP * ZONE_W + 70);
    picture(folder, "night", 5000);
    n.hour = .6f; strcpy(n.clock, "0:36");
    begin(&n, 64);
    picture(folder, "midnight", 5200);
    n = typical();
    n.hour = 18.4f; strcpy(n.clock, "18:24"); n.used[0] = 88; n.level[0] = 2;
    begin(&n, 64);
    play("RACE");
    picture(folder, "busy-race", 11000);
    begin(&n, 64);
    play("SKATE");
    picture(folder, "busy-city", 9000);
    n = typical();
    begin(&n, 300);
    vg_begin(1000);
    vg_call(60000);
    float t = 1000;
    while (t < 30000 && pic.nearness < 11.99f) vg_begin(t += 20);
    picture(folder, "needs-you-close", t + 400);
    picture(folder, "needs-you", called() + 1000);
    n = typical();
    n.used[0] = n.used[1] = -1; n.fable = -1; n.pace[0] = n.pace[1] = -1; n.hour = -1; n.epoch = 0;
    n.clock[0] = 0;
    strcpy(n.word, "No data\xe2\x80\xa6");
    begin(&n, 64);
    picture(folder, "no-data", 5200);
    n = typical();
    n.stale = 1;
    strcpy(n.word, "Stale\xe2\x80\xa6");
    begin(&n, 64);
    picture(folder, "stale", 5200);
    n = typical();
    n.used[0] = 100; n.level[0] = 3;
    begin(&n, ZONE_ORCHARD * ZONE_W + 20);
    picture(folder, "limit", 5000);
    n = typical();
    n.none = 1; n.used[0] = -1;
    begin(&n, ZONE_POND * ZONE_W + 30);
    picture(folder, "week-only", 5000);
    n = typical();                     // the scenes at home (world_scenes.c)
    begin(&n, SCENE_CONCERT);
    picture(folder, "concert", 18300);
    picture(folder, "ducks", 27000);
    vg_laps = 1;
    begin(&n, SCENE_BUG);
    picture(folder, "bug", 11600);
    picture(folder, "bug-lands", 22200);
    vg_laps = 0;
    n = longest();
    begin(&n, 64);
    picture(folder, "longest", 5200);

    n = typical();
    n.epoch = MIDWINTER;
    vg_snow(1, 1);
    begin(&n, 64);
    picture(folder, "snow", 5200);
    n.hour = 21.4f; strcpy(n.clock, "21:24");
    begin(&n, ZONE_COTTAGE * ZONE_W + 40);
    picture(folder, "snow-night", 5000);
    n = typical();
    n.epoch = MIDWINTER;
    vg_snow(.6f, 1);
    begin(&n, ZONE_MEADOW * ZONE_W + 80);
    picture(folder, "snow-settles", 3000);
    vg_snow(1, 1);                     // he plays all the same, and the pond is open
    begin(&n, SCENE_CONCERT);
    picture(folder, "snow-concert", 18300);
    picture(folder, "snow-ducks", 27000);
    vg_snow(-1, -1);
}

// ---- What can be said without looking

static float width_of(int face, const char* s) {
    float w = 0;
    VgGlyph g;
    for (; *s; s++) if (vg_glyph(face, (uint8_t)*s, &g)) w += g.adv;
    return w;
}
static void the_layout(void) {
    where = "layout";
    const int face = layout.word.face;
    int left, right, words = 0;
    const float blanks = layout.no_star ? 0 : 2 * width_of(face, " ");
    VgGlyph g;
    glass_visible(on_picture_y(layout.word.y) - 12, on_picture_y(layout.word.y), !layout.word_top, &left, &right);
    for (int i = 0; i < N_SPINNER_WORDS; i++) words += width_of(face, SPINNER_WORDS[i]) + width_of(face, " ") + blanks <= right - left - 6;
    say(words < N_SPINNER_WORDS / 2, "spinner words", 0, "%d of %d fit", words, N_SPINNER_WORDS);
    if (layout.word_top) {
        int over = 0, under = 0;
        for (const char* s = "bdfghjlpqyBQ'"; *s; s++) {
            if (!vg_glyph(face, (uint8_t)*s, &g)) continue;
            if (layout.word_top - (layout.word.y + g.dy) > over) over = layout.word_top - (layout.word.y + g.dy);
            if (layout.word.y + g.dy + g.h - glass.h > under) under = layout.word.y + g.dy + g.h - glass.h;
        }
        if (over > 0) say(1, "word cut", over, "letters of the spinner word begin %d rows above word_top", over);
        if (under > 0) say(1, "word cut", under, "letters of the spinner word end %d rows below the glass", under);
        if (layout.word_top < layout.bar_y[1] + layout.bar_h) say(1, "words overlap", 1, "the spinner word's rows begin inside a bar");
    }
    if (layout.round) {
        if (layout.rings[1][1] > glass.w / 2 || layout.rings[1][0] <= layout.rings[0][1] || layout.rings[0][0] <= layout.hole) say(1, "bars cut", 1, "a ring is off the glass, or on something");
    } else if (layout.bar_y[0] < layout.window.bottom || layout.bar_y[1] < layout.bar_y[0] + layout.bar_h) say(1, "bars cut", 1, "a bar lies on something");
    if (glass.corner > 0) {            // as the drawing says is not enough
        const float r = glass.corner + 6, in = r - (glass.h - (layout.bar_y[1] + layout.bar_h - 1) - .5f), lost = in > 0 ? r - sqrtf(r * r - in * in) : 0;
        if (lost > .5f) say(1, "bars cut", lost, "a corner 6 pixels larger takes %.2f pixels of the last row of the bars", lost);
    }
    if (half) {
        if (!layout.half.pixels) say(1, "half size", 1, "there is a board that draws this at half the size, and the layout has no numbers for it (half)");
        else if ((layout.half.pixels | layout.half.horizon) & 1) say(1, "half size", 1, "%d pixels and a horizon at %d can't be doubled", layout.half.pixels, layout.half.horizon);
        if ((layout.window.top | layout.window.bottom) & 1) say(1, "half size", 1, "the window's rows %d to %d can't be doubled", layout.window.top, layout.window.bottom);
    }
    say(0, "view", 0, "%d x %d, %d of his pixels wide on his walk; blocks %d, 8 wide from %d, 16 from %d", glass.right - glass.left, glass.bottom - glass.top,
        (glass.right - glass.left) / layout.pixels[0], vg_blocks, glass.coarse_z[0], glass.coarse_z[1]);
}

// What is written has a sky without stars behind it, and the name of an
// account one size.
static void the_words(void) {
    where = "words";
    VgNow n = longest();
    for (int of_24 = 0; of_24 < 2; of_24++) {
        if (of_24) strcpy(n.clock, "20:48");
        begin(&n, 64);
        vg_begin(200);
        shapes_now();
        check_words();
        for (int a = 0; a < boxes; a++) {
            int out = 0;
            for (int y = box[a][1]; y < box[a][3] && y < glass.horizon_home; y++) {
                int in = 0;
                for (int k = 0; k < 2; k++) {
                    const int x = CENTER + layout.starless[k].dx, by = layout.starless[k].half;
                    in |= x - by <= box[a][0] && x + by >= box[a][2] && y >= on_picture_y(layout.starless[k].top) && y < on_picture_y(layout.starless[k].bottom);
                }
                out += !in;
            }
            if (out) say(1, "stars", out, "there may be stars behind %d rows of the text at x %d to %d, y %d to %d", out, box[a][0] + glass.dx, box[a][2] + glass.dx, box[a][1] + glass.dy, box[a][3] + glass.dy);
        }
    }
    // The name of an account has one size.
    int faces[2];
    for (int i = 0; i < 2; i++) {
        Written w[N_WRITTEN];
        n = typical();
        strcpy(n.word, i ? "Auto: ~/.claude-work-account-2" : "Auto: me");
        n.name = 1;
        begin(&n, 64);
        words_written(w);
        faces[i] = w[WRITTEN_WORD].face;
    }
    if (faces[0] != faces[1]) say(1, "size changes", 1, "a short account name is in font %d, a long one in %d", faces[0], faces[1]);
}

// ---- A day, and a lap

static void draw_sky(void) {
    shapes_now();
    draw();
    check_words();
    check_discs();
}
static void the_day(const char* name, uint32_t date) {
    VgNow n = longest();
    n.epoch = date;
    where = name;
    for (int i = 0; i < 31; i++) {     // whole, and clear of every text
        n.hour = i * 24 / 31.0f;
        begin(&n, 64);
        vg_begin(200);
        draw_sky();
    }
    // Once round the clock as fast as it ever goes.
    float before[2][3];
    int there[2] = {0, 0}, had[2] = {0, 0}, count = 0;
    n.hour = 0;
    begin(&n, 64);
    for (float t = 0, hour = 0; t < 400000 && hour < 26; t += FRAME) {
        n.hour = fmodf(hour = hour_of_day() + (hour > 20 && hour_of_day() < 6 ? 24 : 0), 24) + 3;
        if (n.hour >= 24) n.hour -= 24;
        vg_now(&n);
        vg_begin(t);
        shapes_now();
        vg_shapes(0);
        const float land = land_from();
        for (int which = 0; which < 2; which++) {
            float orb[3];
            const int is = probe_orb(which, orb) && orb[1] - orb[2] < land;
            if (day.sky > .99f && count) {
                const float dx = orb[0] - before[which][0], dy = orb[1] - before[which][1], moved = sqrtf(dx * dx + dy * dy);
                if (is && there[which] && moved > 2 * orb[2]) say(1, "disc jumps", moved, "the %s moves %.0f pixels at once at %.1f h", ORBS[which], moved, hour_of_day());
                const float* o = is ? orb : before[which];
                if (is != there[which] && land - (o[1] - o[2]) > 3) say(1, "disc jumps", land - o[1] + o[2], "the %s %s with %.0f pixels of it over the land, at %.1f h", ORBS[which], is ? "is suddenly there" : "is gone", land - o[1] + o[2], hour_of_day());
            }
            if (is && which && there[SUN] && layout.orb_one) say(1, "words on a disc", 1, "the sun and the moon are both in the one lane at %.1f h", hour_of_day());
            had[which] |= is;
            there[which] = is;
            memcpy(before[which], orb, sizeof(orb));
        }
        count++;
    }
    if (!had[SUN] || !had[MOON]) say(1, "disc jumps", 1, "there is no %s all day", ORBS[had[SUN]]);
}
// More than a year without a restart. The sun has to be as close to the clock as
// on the first day, and at no midnight may anything move: at every tenth the hours
// begin again (day_tick), and the stars have to be where they were.
static unsigned year_ticks;
static void day_goes_on(VgNow* n, float hour, int most) {
    n->hour = hour;
    vg_now(n);
    for (int i = 0; i < most; i++) day_tick(pic.ms, year_ticks++);
}
static void a_midnight(VgNow* n) {
    static uint16_t* before;
    if (!before) before = malloc((size_t)glass.w * glass.h * 2);
    day_goes_on(n, 21, 4000);
    day_goes_on(n, 23.994f, 4000);
    vg_begin(200);                     // only the day has gone on
    shapes_now();
    draw();
    memcpy(before, pixels, (size_t)glass.w * glass.h * 2);
    float moon[2][3] = {{0}};          // it crosses the sky, and may just go on by a pixel. By one, and nothing else
    const int up = probe_orb(MOON, moon[0]);
    day_goes_on(n, .006f, 4000);
    vg_begin(200);
    shapes_now();
    draw();
    int others = 0;
    if (up && probe_orb(MOON, moon[1]) && fabsf(moon[1][0] - moon[0][0]) + fabsf(moon[1][1] - moon[0][1]) > 1.5f)
        say(1, "midnight", 9, "the moon goes from %.1f, %.1f to %.1f, %.1f in half a minute", moon[0][0], moon[0][1], moon[1][0], moon[1][1]);
    const float reach = up ? moon[1][2] + 5 * layout.orb_pixel : 0;        // with its glow
    for (int i = 0; i < glass.w * glass.h; i++) {
        const float dx = i % glass.w - glass.dx - moon[1][0], dy = i / glass.w - glass.dy - moon[1][1];
        others += before[i] != pixels[i] && dx * dx + dy * dy > reach * reach;
    }
    if (hour_of_day() > 1) say(1, "midnight", hour_of_day(), "the clock says 0:00 and the sun's says %.2f h", hour_of_day());
    if (others > glass.w * glass.h / 2500) say(1, "midnight", others, "%d pixels are others half a minute later", others);
}
static void a_year(void) {
    VgNow n = longest();
    n.epoch = SPRING;
    n.hour = 12;
    where = "a year";
    begin(&n, 64);
    for (int i = 0; i < 400 * 8; i++) day_goes_on(&n, i % 8 * 3, 400);
    for (int i = 0; i < 10; i++) {
        a_midnight(&n);
        for (int hour = 3; hour < 21; hour += 3) day_goes_on(&n, hour, 4000);
    }
    day_goes_on(&n, 23, 4000);
    day_goes_on(&n, 5, 4000);
    day_goes_on(&n, 9, 4000);
    for (int s = 0; s < 1500; s++) day_goes_on(&n, 9 + s / 3600.0f, (int)(1000 / TICK));
    const float late = fabsf(n.hour - hour_of_day()) * 60;
    if (late > 1) say(1, "the sun is late", late, "by %.1f minutes, after 400 days", late);
}
// Once all the way round his home with the longest texts.
static void the_lap(void) {
    where = "a lap";
    for (int x = 0; x < HOME_LAP; x += 8) {
        VgNow n = longest();
        n.hour = x % 16 ? 12 : 22.7f;
        begin(&n, x);
        vg_begin(200);
        shapes_now();
        if (ACTS[player.act].kind == KIND_TRIP) continue;
        check_words();
        check_reads();
        check_face();
    }
    for (int night = 0; night < 2; night++) {          // and as he walks it, with everything that flies
        VgNow n = longest();
        if (!night) n.hour = 12;
        begin(&n, 64);
        for (float t = 200; t < 200000; t += 90) {
            vg_begin(t);
            if (ACTS[player.act].kind == KIND_TRIP || stage_count > 1) continue;
            shapes_now();
            check_reads();
        }
    }
    where = "a lap";
    say(0, "the clock", 1, "at worst %.1f times as bright as what is behind it, at %.0f cells and %.1f s", reads_least, reads_cam, reads_s);
}

// ---- Watching for a while

static uint32_t dice = 7;
static int roll(int n) {
    dice = dice * 1664525u + 1013904223u;
    return (int)((dice >> 8) % (uint32_t)n);
}
static const char* scene;               // where that is, instead of the act
static void watch(float from, float to) {
    static int count;
    static char part[24];
    for (float t = from; t < to; t += FRAME) {
        vg_begin(t);
        shapes_now();
        snprintf(part, sizeof(part), "%s", scene ? scene : vg_name(vg_act()));
        where = part;
        check_steady();
        check_behind();
        if (count % 4 == 0) { check_words(); check_him(); }
        if (count % 24 == 0) { check_limits(); check_background(); }
        if (count % (scene ? 5 : 19) == 0) check_holes();
        if (count % 3 == 0 && (stage_count > 1 || ACTS[player.act].kind == KIND_TRIP)) check_reads();
        count++;
    }
}
// Somebody is needed, and has been answered.
static void needed(int is) { if (is) vg_call(120000); else vg_calm(); }
// An alert at every moment at which something is in the air at home. For some
// nobody comes for ten seconds; what was on its way must be gone or lie still.
static void alerts(const VgNow* n, const char* name, float lap, int laps, float from, float to, float every) {
    int i = 0;
    for (float at = from; at < to; at += every, i++) {
        const float calm = at + (i % 3 ? 4500 : 11000), end = calm + 3500;
        vg_laps = laps;
        begin(n, lap);
        vg_begin(at - 30);
        props_before_count = -1;
        for (float t = at - 30, was = t; t < end; was = t, t += FRAME) {
            if (was < at && t >= at) needed(1);
            if (was < calm && t >= calm) needed(0);
            vg_begin(t);
            shapes_now();
            where = name;
            check_steady();
            check_behind();
        }
    }
    vg_laps = 0;
}
// And on every trip, whatever he is doing there, on the way there and back.
static void alerts_out(const VgNow* n) {
    if (glass.right - glass.left < 55 * layout.pixels[0]) return;
    for (int act = 0; act < vg_acts(); act++) {
        if (ACTS[act].kind != KIND_TRIP) continue;
        for (float at = 1100; at < 9000; at += 430) {
            begin(n, 64);
            vg_begin(300);
            vg_play(act);
            where = vg_name(act);
            for (float t = 330; t < at + 2600; t += FRAME) {
                if (t >= at && t < at + FRAME) needed(1);
                vg_begin(t);
                shapes_now();
                check_behind();
            }
        }
    }
}
// The town in every age: as it stands, while each part of it is being built, and
// when nobody has worked for long. And while it grows and withers before one's
// eyes, faster than it ever will.
static void begin_town(const VgNow* n, float x, int town, int wear) {
    vg_town = town;
    vg_wear = wear;
    begin(n, x);
    vg_begin(300);
    props_before_count = -1;
}
static void the_town(const VgNow* n) {
    static const struct { int from, x, wear; float s; } LOOKS[] = {{0, 64, 0, 125}, {500, 64, 0, 125}, {80, 64, 0, 14}, {200, 1100, 0, 16}, {900, 20, 0, 20}, {0, 64, 45, 125}, {0, 64, 100, 125}};
    for (int age = 0; age < TOWN_AGES; age++) {
        for (int i = 0; i < (int)(sizeof(LOOKS) / sizeof(LOOKS[0])); i++) {
            if (age == TOWN_AGES - 1 && LOOKS[i].from) continue;       // nothing comes after the last
            begin_town(n, LOOKS[i].x, age * 1000 + LOOKS[i].from, LOOKS[i].wear);
            watch(330, LOOKS[i].s * 1000);
        }
        for (int x = 80; x < HOME_LAP; x += 420) {
            begin_town(n, x, age * 1000, 0);
            watch(330, 1000);
            vg_town = age < TOWN_AGES - 1 ? age * 1000 + 1000 : age * 1000;
            watch(1000, 9000);
            vg_wear = 100;
            watch(9000, 13000);
            vg_wear = 0;               // he is back at work: it is mended
            watch(13000, 32000);
        }
    }
    begin_town(n, 64, 0, 0);
}
// He walks past each corner of the places he goes to, and the bench, just as the head of the new road comes by it:
// what grows there gives way, and what comes is built.
static void the_corners(const VgNow* n) {
    for (int i = 0; i <= N_ADDRESSES; i++) {
        const Address* a = i < N_ADDRESSES ? &ADDRESSES[i] : 0;
        if (a && !has_corner(a)) continue;
        const float x = a ? a->x : REST_X;
        for (int age = a ? a->from : AGE_19TH; age < TOWN_AGES; age++) {
            int first = (age - 1) * 1000;
            while (town.age = first * .001f, town_clears(age, x) <= 0) first++;
            char name[24];
            snprintf(name, sizeof(name), "corner %s, %d", a ? vg_name(a->act) : "bench", 1650 + age * 100 - (age == 4) * 24);
            begin_town(n, x - 80, first, 0);
            scene = name;
            vg_town = first + 60;
            watch(330, 7500);
        }
    }
    scene = 0;
    begin_town(n, 64, 0, 0);
}
// The map (world_map.c): what a row has to keep to, or something is cut off or stands beside itself.
static void the_map(void) {
    for (int i = 0; i < N_ADDRESSES; i++) {
        const Address* a = &ADDRESSES[i];
        const House* h = a->house;
        where = vg_name(a->act);
        if (a->from > a->to || a->to >= TOWN_AGES) say(1, "its ages", 1, "from %d to %d", a->from, a->to);
        if (h && (a->x != h->x || a->in_x != h->x || a->in_z != HOUSE_AT)) say(1, "its door", 1, "he goes in at %d, and the door is at %d", a->in_x, h->x);
        if (h && a->from < h->since) say(1, "its door", 1, "he goes there from %d on, and it has none before %d", a->from, h->since);
        if (has_corner(a) && (a->laid.back > GATES_BACK || a->x + a->laid.left < 0 || a->x + a->laid.right > HOME_LAP)) say(1, "its corner", 1, "it reaches too far");
        if (has_corner(a) && (a->x | a->laid.left | a->laid.right | a->laid.near | a->laid.back) & 3) say(1, "its corner", 1, "not on whole blocks");
        for (int k = 0; k < i; k++) if (ADDRESSES[k].act == a->act && ADDRESSES[k].from <= a->to && ADDRESSES[k].to >= a->from) say(1, "its ages", 1, "it has two addresses in the same");
    }
    for (int i = 0; i < N_HOUSES; i++) {
        where = "a house";
        if (HOUSES[i].x & 3) say(1, "its door", 1, "house %d: %d is not on a whole block", i, HOUSES[i].x);
        if (HOUSES[i].x + HOUSES[i].flat.left < 0 || HOUSES[i].x + HOUSES[i].flat.right > HOME_LAP) say(1, "its ground", 1, "house %d stands on the seam of the lap", i);
    }
}
// Into every house by its doors and out again, in every age that has them, by day and in the snow at night.
static void the_doors(const VgNow* n) {
    if (glass.right - glass.left < 55 * layout.pixels[0]) return;
    VgNow now = *n;
    char name[24];
    for (int age = 0; age < TOWN_AGES; age++)
        for (int snow = 0; snow < 2; snow++)
            for (int i = 0; i < N_ADDRESSES; i++) {
                const Address* a = &ADDRESSES[i];
                if (!a->house || age < a->house->since) continue;
                snprintf(name, sizeof(name), "door, %s %d%s", vg_name(a->act), 1650 + age * 100 - (age == 4) * 24, snow ? ", snow" : "");
                scene = name;
                now.hour = snow ? 22 : 13;
                vg_weather = snow ? 2 : 0;
                begin_town(&now, a->x - 28, age * 1000 + 600, 0);
                vg_play(a->act);
                watch(320, 11000);
                vg_leave();
                for (float t = 11000; t < 60000 && (stage_top()->place != PLACE_HOME || player.act == ACT_ROAM); t += 500) watch(t, t + 500);
            }
    vg_weather = 0;
    // The app tells of a town much further on while he goes in: the house he goes into stays the one it is.
    for (int i = 0; i < N_ADDRESSES; i++) {
        const Address* a = &ADDRESSES[i];
        for (int age = AGE_19TH; a->house && age < TOWN_AGES - 1; age++) {
            snprintf(name, sizeof(name), "grows, %s %d", vg_name(a->act), 1650 + age * 100 - (age == 4) * 24);
            scene = name;
            const int done = age * 1000 + 600, builds = (int)((a->house->from + a->house->to) * 500);
            begin_town(n, a->x - 28, done, 0);
            vg_play(a->act);
            float t = 320;
            for (; t < 20000 && player.deep < 50; t += FRAME) watch(t, t + 1);
            vg_town = age * 1000 + builds + (builds < 600 ? 1000 : 0);
            watch(t, t + 4000);
        }
    }
    now = longest();                   // and when he is needed there
    for (int age = 0; age < TOWN_AGES; age++)
        for (int i = 0; i < N_HOUSES * 2; i++) {
            snprintf(name, sizeof(name), "needed, house %d, %d", i / 2, 1650 + age * 100 - (age == 4) * 24);
            where = name;
            begin_town(&now, HOUSES[i / 2].x - (i & 1 ? 48 : 30), age * 1000 + 600, 0);
            step_to(called() + 1000);
            check_reads();
        }
    scene = 0;
    vg_weather = 0;
    begin_town(n, 64, 0, 0);
}
// He walks a square and its diagonals, all eight directions there are (world_walk.c), in cells from where he sets out.
static const float ROUND[][2] = {{0, 0}, {40, 0}, {0, 40}, {40, 0}, {40, 40}, {0, 0}, {40, 40}, {0, 40}, {0, 0}};
#define CORNERS ((int)(sizeof(ROUND) / sizeof(ROUND[0])))
static void the_walk(const VgNow* n) {
    begin(n, 575);
    vg_begin(300);
    scene = "a walk";
    const float from = player.x + 20;
    for (int i = 1; i < CORNERS; i++) walk_to(from + ROUND[i][0], ROUND[i][1]);
    int at = 0, key = -1;
    float x = 0, deep = 0, takes = 0;
    for (float t = 320; t < 60000 && (at < CORNERS - 1 || player.act == ACT_ROAM); t += FRAME) {
        watch(t, t + 1);
        const float big = glass.focal / (glass_z(LANE_Z) + player_deep(t));
        if (player.act == ACT_ROAM && fabsf(pic.zoom / big - 1) > .002f) say(1, "his size", 1, "%.2f and not %.2f, %.0f deep", pic.zoom, big, player_deep(t));
        if (player.key == key && player.act == ACT_ROAM) continue;
        const float dx = player.x - x, dz = player.deep - deep, far = sqrtf(dx * dx + dz * dz);
        if (key >= 0 && takes > 0 && fabsf(far / takes - 1) > .08f) say(1, "his feet slide", 1, "%.2f cells, the drawing has %.2f, on his way to corner %d", far, takes, at + 1);
        if (key >= 0 && at < CORNERS - 1 && far > 0) {
            const float cx = from + ROUND[at + 1][0], cz = ROUND[at + 1][1], left = hypotf(cx - player.x, cz - player.deep), go = hypotf(cx - x, cz - deep);
            if (fabsf(go - left - far) > .02f && at) say(1, "he strays", 1, "%.2f cells beside his way to corner %d", go - left - far, at + 1);
            at += left < .02f;
        }
        x = player.x;
        deep = player.deep;
        takes = player.act == ACT_ROAM ? key_advance(&KEYS[player.key]) : 0;
        key = player.act == ACT_ROAM ? player.key : -1;
    }
    if (at < CORNERS - 1) say(1, "he doesn't arrive", 1, "at corner %d", at + 1);
    scene = 0;
}
// A case in the builders' house: he comes by from where he can't see it, goes in and out; and once their house is rebuilt under it.
static void the_case(const VgNow* n) {
    if (glass.right - glass.left < 55 * layout.pixels[0]) return;
    VgNow now = *n;
    now.hour = 21;
    char name[24];
    const House* h = &HOUSES[THEIR_HOUSE];
    const float gap = vg_gap;
    for (int age = AGE_19TH; age < TOWN_AGES; age++) for (int rebuilt = 0; rebuilt < 2; rebuilt++) {       // it begins 2.5 s after he sees it
        if (rebuilt ? age == TOWN_AGES - 1 : age != AGE_19TH) continue;
        snprintf(name, sizeof(name), "a case%s %d", rebuilt ? ", rebuilt" : "", 1650 + age * 100 - (age == 4) * 24);
        scene = name;
        begin_town(&now, CLUB_AT - 260 * fmaxf(1, glass.wide), age * 1000 + (rebuilt ? (int)(h->from * 1000) - 25 : 600), 0);
        vg_level = 1;                  // and there is work enough for one
        vg_gap = 1000;
        float t = 320;
        for (; t < 60000 && lap_x(player.x) < CLUB_AT - 90; t += FRAME) vg_begin(t);
        props_before_count = -1;
        where = name;
        if (office_case() != A_CASE) say(1, "the case", 1, "there is none, he is at %.0f", lap_x(player.x));
        if (rebuilt) vg_town = age * 1000 + (int)((h->from + h->to) * 500);
        for (const float to = t + 9000; t < to; t += FRAME) watch(t, t + 1);
        for (; !rebuilt && t < 90000 && (stage_top()->place != PLACE_HOME || player.act == ACT_ROAM); t += FRAME) watch(t, t + 1);
    }
    vg_level = 0;
    vg_gap = gap;
    scene = 0;
    begin_town(n, 64, 0, 0);
}
static void watch_all(void) {
    const VgNow n = typical();
    for (int act = 0; act < vg_acts(); act++) {
        if (ACTS[act].kind == KIND_TRIP && glass.right - glass.left < 55 * layout.pixels[0]) continue;     // there are none here
        begin(&n, 64);
        vg_begin(300);
        vg_play(act);
        props_before_count = -1;
        watch(320, 7000);
        vg_leave();
        watch(7000, 11000);
    }
    for (int level = 0; level < 3; level += 2) {          // called and sent off at the worst moment
        begin(&n, 64 + 700 * level);
        vg_level = level;
        vg_pace = 3;
        props_before_count = -1;
        for (float t = 1000; t < 45000;) {
            const int next[5] = {300, 900, 2000, 3500, 6000};
            if (roll(5) < 3) { if (!vg_calm()) vg_leave(); } else vg_call(6000);
            const float until = t + next[roll(5)];
            watch(t, until);
            t = until;
        }
    }
    vg_pace = 1;
    vg_weather = 0;                    // it begins to snow, lies, and thaws, and nothing comes or goes in plain view
    begin(&n, 64);
    vg_begin(2000);
    vg_weather = 2;
    props_before_count = -1;
    watch(2000, 40000);
    for (int i = 0; i < 230; i++) vg_begin(40000 + i * 1000);
    vg_weather = 0;
    props_before_count = -1;
    watch(270000, 300000);
    // The scenes at home: undisturbed, and with a call at any moment of them.
    for (int i = 0; i < 14; i++) {
        const int bug = i & 1;
        vg_laps = bug;
        begin(&n, bug ? SCENE_BUG : SCENE_CONCERT);
        props_before_count = -1;
        const float end = bug ? 27000 : 38000, at = i < 2 ? end : bug ? 7000 + 2400 * (i / 2) + roll(1200) : 10000 + 3500 * (i / 2) + roll(1700);
        watch(1500, at);
        if (at >= end) continue;
        vg_call(6000);
        const float calm = at + 5000 + roll(3000);
        watch(at, calm);
        vg_calm();
        watch(calm, calm + 16000);
    }
    vg_laps = 0;
    the_town(&n);
    the_map();
    the_corners(&n);
    the_doors(&n);
    the_case(&n);
    the_walk(&n);
    alerts(&n, "alert, bug", SCENE_BUG, 1, 7000, 27000, 370);
    alerts(&n, "alert, concert", SCENE_CONCERT, 0, 11000, 37000, 890);
    alerts(&n, "alert, a lap", 64, 0, 1000, 120000, 3100);
    alerts_out(&n);
    begin(&n, 64);
    vg_snow(1, 1);                     // and the concert while it snows
    begin(&n, SCENE_CONCERT);
    props_before_count = -1;
    watch(1500, 38000);
    vg_snow(-1, -1);
}

int main(int count, char** args) {
    if (count < 5) return 2;
    if (!vg_glass(atoi(args[1]), atoi(args[2]), atoi(args[3]))) {
        printf("problem\tlayout\t\tthere is none for this size\n");
        return 0;
    }
    panel_background = malloc((size_t)glass.w * glass.h * 2);
    pixels = malloc((size_t)glass.w * glass.h * 2);
    if (!panel_background || !pixels || !vg_init(panel_background)) return 1;
    half = count > 6;
    the_layout();
    the_words();
    the_day("a day", SPRING);
        the_day("a winter day", MIDWINTER);
        the_day("a summer day", MIDSUMMER);
    states(args[4]);
    if (count > 5 && !strcmp(args[5], "all")) {
        the_lap();
        a_year();
        watch_all();
    }
    say_all();
    return 0;
}
