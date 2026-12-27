// Everything written on the glass: the clock and the spinner word.
#include "world_parts.h"
#include "world_dial.h"
#include "world_weather.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int vg_seed = 1;
int vg_fps;
Letter* letters;
static int letter_count, text_count;

// Colours. The same numbers inside a text switch to them.
enum { INK = 1, SOFT, ORANGE, N_COLORS };
static const uint32_t SHADES[N_COLORS] = {[INK] = 0xfaf9f5, [SOFT] = 0xaaa89e, [ORANGE] = 0xd97757};
static uint16_t colors[N_COLORS];      // the same, ready to use
static uint8_t word_line_new;          // the background is black again, or has gone on

void words_init(void) {
    for (int i = INK; i < N_COLORS; i++) colors[i] = rgb565(SHADES[i] >> 16, SHADES[i] >> 8 & 255, SHADES[i] & 255);
    word_line_new = 1;
    clock_forget();
}

#ifndef ESP_PLATFORM
int probe_letters(void) { return letter_count; }       // for tools/voxel/matrix.c
#endif

// ---- Letters

// The next character of a text in UTF-8.
uint32_t next_char(const char** s) {
    const uint8_t* p = (const uint8_t*)*s;
    uint32_t c = *p++;
    if (c >= 0xE0) {
        c = (c & 15) << 12 | (p[0] & 63) << 6 | (p[1] & 63);
        p += 2;
    } else if (c >= 0xC0) {
        c = (c & 31) << 6 | (p[0] & 63);
        p++;
    }
    *s = (const char*)p;
    return c;
}
static int own_glyph(uint32_t ch, VgGlyph* g) {
    static const char chars[] = "0123456789:APM";
    if (ch == ' ') {
        memset(g, 0, sizeof(*g));
        g->adv = 6;
        return 1;
    }
    const char* p = ch && ch < 128 ? strchr(chars, (int)ch) : 0;
    if (!p) return 0;
    const int id = (int)(p - chars);
    g->bits = GLYPH_BITS + GLYPHS[id].first;
    g->w = GLYPHS[id].w;
    g->h = GLYPHS[id].h;
    g->dx = -1;
    g->dy = GLYPHS[id].dy;
    g->adv = GLYPHS[id].advance / 16.0f;
    return 1;
}
int glyph_of(int face, uint32_t ch, VgGlyph* g) {
    if (face == VG_CLK) return own_glyph(ch, g);
    if (ch == 0xB7 && face < VG_M18) {         // the other fonts have no such dot: one of his pixels will do
        const int small = face < VG_S18;
        g->bits = 0;
        g->w = g->h = small ? 2 : 3;
        g->dx = small ? 1 : 2;
        g->dy = small ? -5 : -8;
        g->adv = small ? 4 : 7;
        return 1;
    }
    return vg_glyph(face, ch, g);
}
static float width_to(int face, const char* s, const char* end) {
    float w = 0;
    uint32_t before = 0;
    VgGlyph g;
    while (s < end) {
        const uint32_t c = next_char(&s);
        if (c < 8 || !glyph_of(face, c, &g)) continue;
        w += g.adv + (before ? vg_kern(face, before, c) : 0);
        before = c;
    }
    return w;
}
static float line_width(int face, const char* s) { return width_to(face, s, s + strlen(s)); }
static Written* written;               // instead of onto the glass, for words_written
static int as_on_the_meters;           // its letters stand as LVGL sets them there, in whole pixels
static void text_from(int face, const char* s, float x, int y, int color, float alpha, int front) {
    const int a = (int)(alpha * 32 + .5f);
    if (written) {
        snprintf(written->s, sizeof(written->s), "%s", s);
        written->face = face;
        written->x = x + glass.dx;
        written->y = y + glass.dy;
        written->c = SHADES[color];
        written->alpha = alpha;
        written->lvgl = as_on_the_meters;
        return;
    }
    if (a <= 0) return;
    text_count++;
    VgGlyph g;
    uint32_t before = 0;
    while (*s && letter_count < MAX_LETTERS) {
        const uint32_t c = next_char(&s);
        if (c < 8) {
            color = c;
            continue;
        }
        if (!glyph_of(face, c, &g)) continue;
        if (before && !as_on_the_meters) x += vg_kern(face, before, c);
        before = c;
        if (g.w) {
            const Letter l = {g.bits, g.w, g.h, (uint8_t)a, (uint8_t)front, (int16_t)(floor_int(x + .5f) + g.dx), (int16_t)(y + g.dy), colors[color], (uint8_t)text_count};
            letters[letter_count++] = l;
        }
        const char* rest = s;
        x += as_on_the_meters ? vg_advance(face, c, *rest ? next_char(&rest) : 0) : g.adv;
    }
}

// ---- Lines that fit on the glass

static const struct { uint8_t smaller, height; } FACES[VG_FACES] = {
    [VG_CLK] = {VG_S18, 20},
    [VG_S12] = {VG_S12, 9}, [VG_S14] = {VG_S12, 10}, [VG_S16] = {VG_S14, 12}, [VG_S18] = {VG_S16, 13}, [VG_S20] = {VG_S18, 14}, [VG_S24] = {VG_S20, 17}, [VG_S28] = {VG_S24, 20},
    [VG_T34] = {VG_S24, 24}, [VG_T44] = {VG_T34, 31}, [VG_T56] = {VG_T34, 40},
    [VG_M18] = {VG_M18, 14}, [VG_M20] = {VG_M18, 15}, [VG_M24] = {VG_M18, 18}, [VG_M32] = {VG_M24, 24}};      // the height of a capital

// How wide a text on this line may be, around its middle: as wide as the
// window, or as the glass, half-way up its letters. In the window it keeps out
// of the lanes of the sun and the moon, from the top of a lane down to the
// land.
static float room_at(int dx, int high, int y, int window) {
    int left, right;
    glass_visible(y - high / 2, y, window, &left, &right);
    const float x = CENTER + dx, half = fminf(x - left, right - x) - 3;
    if (!window) return 2 * half;
    const float r = 6.5f * layout.orb_pixel, inner = layout.orb_dx - r - 4;
    if (y + 4 <= on_picture_y(layout.orb_top) - r - 3 || y - high >= glass.horizon_home) return 2 * half;
    return 2 * fminf(half, layout.orb_one ? inner + dx : inner - abs(dx));
}
static float room_on(const Line* l, int face, int y, int window) { return room_at(l->dx, FACES[face].height, y, window); }

// Rows y0 to y1 of a letter, onto lines of w pixels that begin at x0.
static void letter_paint(const Letter* l, int y0, int y1, uint16_t* to, int x0, int w) {
    for (int y = l->y < y0 ? y0 : l->y; y < l->y + l->h && y < y1; y++) {
        uint16_t* line = to + (y - y0) * w - x0 + l->x;
        int n = (y - l->y) * l->w;
        for (int i = 0; i < l->w; i++, n++) {
            const int v = !l->bits ? 15 : n & 1 ? l->bits[n >> 1] & 15 : l->bits[n >> 1] >> 4;
            if (!v) continue;
            const int k = (v * l->alpha * 17) >> 8;
            if (k && l->x + i >= x0 && l->x + i < x0 + w) line[i] = k >= 31 ? l->c : mix565(line[i], l->c, k);
        }
    }
}
void words_paint(int y0, int y1, uint16_t* to, int x0, int w, int front) {
    for (int i = 0; i < letter_count; i++)
        if (letters[i].front == front && letters[i].y < y1 && letters[i].y + letters[i].h > y0) letter_paint(&letters[i], y0, y1, to, x0, w);
}

// ---- The clock between the ends of the rings

static int text_letters(int face, const char* s, float x, int y, uint32_t rgb, Letter* to, int most);

// It is large and reaches over the edge of the window. Over the window it is in
// the background, as the rings are, and in it the last thing that is painted:
// nothing that goes on there moves it, no tap and no alert either. In pixels
// of the panel.
static struct {
    Letter list[10];
    int count, box[4];
    char s[sizeof(told.clock)];
    uint32_t c[2];
} stands;

VgDialClock vg_dial_clock(int face, int half_face, int middle, int line, const char* clock) {
    VgDialClock c = {0};
    const int n = strcspn(clock, " ");
    int box[4];
    snprintf(c.figures, sizeof(c.figures), "%.*s", n, clock);
    snprintf(c.half, sizeof(c.half), "%s", clock[n] ? clock + n + 1 : "");
    vg_text_box(face, c.figures, 0, line, box);
    c.x = middle - (box[0] + box[2]) / 2;
    c.half_x = c.x + box[2] + 8;
    return c;
}
static void clock_letters(int face, const char* s, int x, uint32_t rgb) {
    int box[4];
    stands.count += text_letters(face, s, x, layout.clock.y, rgb, &stands.list[stands.count], 10 - stands.count);
    vg_text_box(face, s, x, layout.clock.y, box);
    for (int i = 0; i < 2; i++) {
        if (box[i] < stands.box[i]) stands.box[i] = box[i];
        if (box[i + 2] > stands.box[i + 2]) stands.box[i + 2] = box[i + 2];
    }
}
int clock_box(int box[4]) {
    memcpy(box, stands.box, sizeof(stands.box));
    return layout.open && stands.count;
}
int clock_ready(void) {
    const char* const s = bars_open_enough() ? told.clock : "";
    uint32_t c[2];
    c[0] = change.on ? change.clock[0] : CLOCK_INK;
    c[1] = change.on ? change.clock[1] : CLOCK_HALF_INK;
    if (!strcmp(s, stands.s) && !memcmp(c, stands.c, sizeof(c))) return 0;
    strcpy(stands.s, s);
    memcpy(stands.c, c, sizeof(c));
    stands.count = 0;
    stands.box[0] = stands.box[1] = 32767;
    stands.box[2] = stands.box[3] = 0;
    if (!s[0]) return 1;
    const VgDialClock d = vg_dial_clock(layout.clock.face, layout.clock_half, glass.w / 2 + glass.ox, layout.clock.y, s);
    clock_letters(layout.clock.face, d.figures, d.x, c[0]);
    if (d.half[0]) clock_letters(layout.clock_half, d.half, d.half_x, c[1]);
    return 1;
}
void clock_forget(void) { memset(&stands, 0, sizeof(stands)); }
// What is in the background goes that way (world_wander.c).
void words_move(int x, int y) {
    word_line_new = 1;
    for (int i = 0; i < stands.count; i++) {
        stands.list[i].x += x;
        stands.list[i].y += y;
    }
    for (int i = 0; i < 4; i++) stands.box[i] += i & 1 ? y : x;
}
void clock_row(int y, int x0, int x1, uint16_t* to) {
    if (y < stands.box[1] || y >= stands.box[3] || x0 >= x1) return;
    for (int i = 0; i < stands.count; i++) letter_paint(&stands.list[i], y, y + 1, to, x0, x1 - x0);
}

// ---- The spinner

static inline const char* star_room(void) { return layout.no_star ? "" : "  "; }
static int word_fits(int word, float room) {
    char line[64];
    snprintf(line, sizeof(line), "%s%s…", star_room(), SPINNER_WORDS[word]);
    return line_width(layout.word.face, line) <= room;
}
// An account's name comes in one size, whatever the name: the largest font that
// has room for the longest there is, 24 letters after "Auto: ".
static int name_face(int y, int window) {
    int face = layout.word.face;
    while (FACES[face].smaller != face && 30 * line_width(face, "0") + line_width(face, star_room()) > room_on(&layout.word, face, y, window)) face = FACES[face].smaller;
    return face;
}
// A scene at home has it to itself: at any other time nobody waddles.
static int of_a_scene(int word) { return word == SAYS_POUNCING || word == SAYS_CATAPULTING || word == SAYS_HARMONIZING || word == SAYS_WADDLING || word == SAYS_ROOSTING; }
// The star of this moment, and the word after two blanks. An act may have its
// own word; otherwise it is any of Claude Code's that fits, another one every
// four seconds. Returns the font.
static struct { char word[40]; float until, star_ms; } kept;       // see words_keep
static int spinner(char star[8], char line[64]) {
    static const char* const stars[6] = {"·", "✻", "✽", "✶", "✳", "✢"};
    // There and back, resting at both ends.
    static const uint8_t order[10] = {0, 1, 2, 3, 4, 5, 4, 3, 2, 1};
    static const uint16_t starts[11] = {0, 260, 390, 520, 650, 780, 1040, 1170, 1300, 1430, 1560};
    const int ms = (int)(pic.ms + kept.star_ms) % starts[10];
    int step = 0;
    while (ms >= starts[step + 1]) step++;
    static int rests;                  // nobody works, and he sleeps: from its smallest on it stays that
    rests = night.stage == NIGHT_INSIDE && !change.on && (rests || !step);
    if (rests) step = 0;
    strcpy(star, layout.no_star ? "" : stars[order[step]]);
    int face = layout.word.face;
    const int y = on_picture_y(layout.word.y), window = !layout.word_top;
    if (told.word[0]) {
        const char* end = told.word;   // a name too long for the smallest font keeps its end
        const char* const lead = told.plain ? "" : star_room();
        if (told.plain) star[0] = 0;
        snprintf(line, 64, "%s%s", lead, told.word);
        if (told.name) face = name_face(y, window);
        while (FACES[face].smaller != face && line_width(face, line) > room_on(&layout.word, face, y, window)) face = FACES[face].smaller;
        // A message that is too wide for the word's own font is told in the
        // narrower one of the numbers, and only then cut off.
        if (told.plain && line_width(face, line) > room_on(&layout.word, face, y, window)) {
            const int most = FACES[face].height;
            for (face = VG_S18; FACES[face].smaller != face && (FACES[face].height > most || line_width(face, line) > room_on(&layout.word, face, y, window));) face = FACES[face].smaller;
        }
        for (int n = strlen(told.word); told.plain && n > 1 && line_width(face, line) > room_on(&layout.word, face, y, window);) snprintf(line, 64, "%.*s…", --n, told.word);
        if (line_width(face, line) > room_on(&layout.word, face, y, window) && told.name && strstr(end, ": ")) {
            end = strstr(end, ": ") + 2;       // but first it does without "Auto: "
            snprintf(line, 64, "%s%s", lead, end);
        }
        while (!told.plain && *end && line_width(face, line) > room_on(&layout.word, face, y, window)) {
            do end++; while (((uint8_t)*end & 0xC0) == 0x80);
            const char* word = end;    // from the beginning of a word, if that leaves enough of it
            while (*word && !strchr("-_/. ", word[-1])) word++;
            if (strlen(word) >= 6) end = word;
            snprintf(line, 64, "%s…%s", star_room(), end);
        }
        return face;
    }
    const float room = room_on(&layout.word, face, y, window);
    const int turn = (int)(pic.ms / 4000), before = hash3(turn - 1, vg_seed, 123) % N_SPINNER_WORDS;
    int word = hash3(turn, vg_seed, 123) % N_SPINNER_WORDS;
    if (word == before) word = (word + 1) % N_SPINNER_WORDS;
    for (int i = 0; i < N_SPINNER_WORDS && (of_a_scene(word) || !word_fits(word, room)); i++) word = (word + 1) % N_SPINNER_WORDS;
    const int scene = scenes_word(), own = scene != ANY_WORD ? scene : ACT_WORD[pic.act];
    if (own != ANY_WORD && word_fits(own, room)) word = own;
    else if (weather_word() >= 0 && word_fits(weather_word(), room)) word = weather_word();
    // The one from before the change goes on, but never into a scene that has its own.
    if (kept.word[0] && pic.ms < kept.until && (change.on || scene == ANY_WORD)) snprintf(line, 64, "%s%s", star_room(), kept.word);
    else snprintf(line, 64, "%s%s…", star_room(), SPINNER_WORDS[word]);
    return face;
}
void words_keep(const char* word, float star_ms) {
    snprintf(kept.word, sizeof(kept.word), "%s", word);
    kept.until = pic.ms + 4000;
    kept.star_ms = star_ms - pic.ms;
    kept.star_ms += 1560 * ceilf(-kept.star_ms / 1560);        // never below 0
}
void words_reset(void) { memset(&kept, 0, sizeof(kept)); }
// The star needs nothing: all goes back by whole turns of it (CLOCKS_BACK).
void words_younger(float by) { clock_back(&kept.until, by); }
float vg_spinner(char* word, int bytes) {
    char star[8], line[64];
    const char first = told.word[0];
    if (told.plain) told.word[0] = 0;  // that is a message; the word goes on behind it
    spinner(star, line);
    told.word[0] = first;
    snprintf(word, bytes, "%s", line + strlen(star_room()));
    return fmodf(pic.ms + kept.star_ms, 1560);
}
// Smaller, held in its middle: for the moment as the parts of a list of its own.
static void word_line_sized(int face, const char* line, const char* star, int x, int y, float k, int top, int end) {
    Parts* const was = parts;
    parts = own_parts;
    parts_clear();
    const float high = FACES[face].height, middle = x + line_width(face, line) * .5f;
    const Text t = {.s = line, .face = face, .x = middle + (x - middle) * k, .y = y - high * .5f * (1 - k), .sx = k, .sy = k, .lay = 1, .ink = SHADES[ORANGE], .alpha = 1};
    part_text(&t);
    Text s = t;
    s.s = star;
    part_text(&s);
    parts_paint(top, end, background + top * glass.w, 0, glass.w, 0);
    parts_clear();
    parts = was;
}
// A line of its own under the bars, drawn again only when it reads
// differently.
static void word_line(void) {
    static char was[72];
    static int was_x0, was_x1;
    if (wander_on_its_way()) return;
    char now[72], star[8], line[64];
    const int size = (int)(16 * ease(call.word) + .5f), face = spinner(star, line);
    snprintf(now, sizeof(now), "%c%s%s", '0' + size, star, line);
    if (!word_line_new && !strcmp(was, now)) return;
    strcpy(was, now);
    word_line_new = 0;

    // The background is in pixels of the panel.
    const int n = glass.w, end = glass.h, top = layout.word_top, y = layout.word.y;
    const float w = line_width(face, line);
    const int x = (int)(CENTER + glass.dx + layout.word.dx - w * .5f), x0 = (x - 4) & ~1, x1 = (int)(x + w + 5) & ~1;
    int from = x0 < was_x0 || was_x1 <= was_x0 ? x0 : was_x0, to = x1 > was_x1 ? x1 : was_x1;     // what was there has to go, too
    was_x0 = x0;
    was_x1 = x1;
    if (from < 0) from = 0;
    if (to > n) to = n;
    for (int row = top; row < end; row++) memset(background + row * n + from, 0, (to - from) * 2);
    if (size > 0 && size < 16) {
        word_line_sized(face, line, star, x, y, size / 16.0f, top, end);
        piece_add(from, top, to, end);
        return;
    }
    const int others = letter_count;
    text_from(face, line, x, y, ORANGE, size > 0, 1);
    text_from(face, star, x, y, ORANGE, size > 0, 1);
    for (int i = others; i < letter_count; i++) letter_paint(&letters[i], top, end, background + top * n, 0, n);
    letter_count = others;
    piece_add(from, top, to, end);
}

// ---- What stands on the glass at this moment

static const Line* clock_line(void) { return layout.clock_ampm.y && strchr(told.clock, 'M') ? &layout.clock_ampm : &layout.clock; }
static void clock_write(void) {
    const Line* const l = clock_line();
    if (!told.clock[0] || layout.open) return;        // open: it is the background's and the window's (clock_row)
    // As the meters have it, pixel by pixel: on a tap nobody sees who draws it.
    int w = 0;
    for (const char *s = told.clock, *next; *s; s = next) {
        next = s + 1;
        w += vg_advance(l->face, (uint8_t)*s, (uint8_t)*next);
    }
    as_on_the_meters = 1;
    text_from(l->face, told.clock, glass.w / 2 + l->dx - w / 2 - glass.dx, on_picture_y(l->y), INK, 1, 1);
    as_on_the_meters = 0;
}
static void word_on_glass(float alpha) {
    char star[8], line[64];
    const int face = spinner(star, line), y = on_picture_y(layout.word.y);
    const float x = (int)(CENTER + layout.word.dx - line_width(face, line) * .5f);
    text_from(face, line, x, y, ORANGE, alpha, 1);
    text_from(face, star, x, y, ORANGE, alpha, 1);
}
static void frame_rate(void) {
    static const char* const levels[4] = {"auto", "quiet", "busy", "max"};
    char line[64];
    snprintf(line, sizeof(line), "%d \x03%s", vg_fps, is_told ? "live" : levels[(vg_level + 1) & 3]);
    text_from(layout.fps.face, line, CENTER + layout.fps.dx - line_width(layout.fps.face, line) * .5f, on_picture_y(layout.fps.y), SOFT, 1, 1);
}
void words_written(Written* to) {
    memset(to, 0, N_WRITTEN * sizeof(*to));
    char star[8], line[64];
    written = &to[WRITTEN_CLOCK];
    clock_write();
    written = &to[WRITTEN_WORD];
    const int face = spinner(star, line), y = layout.word.y;
    text_from(face, line, (int)(CENTER + glass.dx + layout.word.dx - line_width(face, line) * .5f) - glass.dx, y - glass.dy, ORANGE, 1, 1);
    if (star[0]) {                     // the star in front of it, and one blank
        memmove(written->s + strlen(star), written->s + 1, strlen(written->s));
        memcpy(written->s, star, strlen(star));
    }
    written = 0;
}
// Where all of it stands in this picture, a box around each text: the letters
// themselves, or the parts while the numbers move.
WordBox* word_boxes;
static int box_count;
static void box_add(float x0, float y0, float x1, float y1) {
    if (x1 <= x0 || box_count == MAX_BOXES) return;
    word_boxes[box_count].x0 = x0;
    word_boxes[box_count].y0 = y0;
    word_boxes[box_count].x1 = x1;
    word_boxes[box_count++].y1 = y1;
}
static void boxes_find(void) {
    int c[4];
    box_count = 0;
    if (clock_box(c)) box_add(c[0] - glass.dx, c[1] - glass.dy, c[2] - glass.dx, c[3] - glass.dy);
    for (int i = 0; i < letter_count;) {
        const int text = letters[i].text;
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        for (; i < letter_count && letters[i].text == text; i++) {
            const Letter* const l = &letters[i];
            x0 = fminf(x0, l->x);
            y0 = fminf(y0, l->y);
            x1 = fmaxf(x1, l->x + l->w);
            y1 = fmaxf(y1, l->y + l->h);
        }
        box_add(x0, y0, x1, y1);
    }
    for (int i = 0; i < parts->count; i++) {
        const Part* const p = &parts->list[i];
        if (p->kind == PART_TEXT) box_add(p->x0 - glass.dx, p->y0 - glass.dy, p->x1 - glass.dx, p->y1 - glass.dy);
    }
}
#define BESIDE 14                      // so much further off at either end: whatever is small and bright there passes for a full stop
float words_room(float x, float y) {
    float room = 1e9f;
    for (int i = 0; i < box_count; i++)
        room = fminf(room, fmaxf(fmaxf(word_boxes[i].x0 - x, x - word_boxes[i].x1) - BESIDE, fmaxf(fmaxf(word_boxes[i].y0 - y, y - word_boxes[i].y1), 0)));
    return room;
}
static void words_now(void) {
    if (change.on && !change.own_words) {
        letter_count = text_count = 0;
        return;
    }
    letter_count = text_count = 0;
    if (layout.word_top) word_line();      // first: it borrows the list
    if (!change.on) parts_clear();
    if (call_moving()) call_pieces();
    else {
        clock_write();
        if (!layout.word_top && call.word > 0 && !(change.on && change.whole)) word_on_glass(1);
    }
    if (vg_fps > 0) frame_rate();
}
void words_prepare(void) {
    words_now();
    boxes_find();
}

// ---- For the meters of a round panel: the same letters on the same pixels

float vg_text_width(int face, const char* s) { return line_width(face, s); }
int vg_capital(int face) { return FACES[face].height; }

// The next letter of a text, and where it goes. 0: that was all.
typedef struct { const char* s; float x; uint32_t before; } Pen;
static int next_letter(int face, Pen* r, VgGlyph* g, int* x) {
    while (*r->s) {
        const uint32_t c = next_char(&r->s);
        if (c < 8 || !glyph_of(face, c, g)) continue;
        if (r->before) r->x += vg_kern(face, r->before, c);
        r->before = c;
        *x = floor_int(r->x + .5f) + g->dx;
        r->x += g->adv;
        if (g->w) return 1;
    }
    return 0;
}
void vg_text_box(int face, const char* s, float x, int y, int box[4]) {
    Pen r = {s, x, 0};
    VgGlyph g;
    int at;
    box[0] = box[1] = 32767;
    box[2] = box[3] = -32768;
    while (next_letter(face, &r, &g, &at)) {
        if (at < box[0]) box[0] = at;
        if (y + g.dy < box[1]) box[1] = y + g.dy;
        if (at + g.w > box[2]) box[2] = at + g.w;
        if (y + g.dy + g.h > box[3]) box[3] = y + g.dy + g.h;
    }
    if (box[2] < box[0]) box[0] = box[1] = box[2] = box[3] = 0;
}
// The same as letters, ready to be painted. Returns how many.
static int text_letters(int face, const char* s, float x, int y, uint32_t rgb, Letter* to, int most) {
    Pen pen = {s, x, 0};
    VgGlyph g;
    int at, n = 0;
    while (n < most && next_letter(face, &pen, &g, &at)) to[n++] = (Letter){g.bits, g.w, g.h, 32, 0, (int16_t)at, (int16_t)(y + g.dy), rgb565(rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255), 0};
    return n;
}
void vg_text_paint(int face, const char* s, float x, int y, uint32_t rgb, int k, int x0, int y0, int x1, int y1, uint16_t* to, int stride) {
    const uint16_t c = rgb565(rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255);
    Pen pen = {s, x, 0};
    VgGlyph g;
    int at;
    while (next_letter(face, &pen, &g, &at)) {
        const Letter l = {g.bits, g.w, g.h, (uint8_t)k, 0, (int16_t)at, (int16_t)(y + g.dy), c, 0};
        if (l.x >= x1 || l.x + l.w <= x0) continue;
        for (int row = l.y < y0 ? y0 : l.y; row < l.y + l.h && row < y1; row++) {
            uint16_t line[96];         // no letter is wider
            const int first = l.x < x0 ? x0 : l.x, last = l.x + l.w > x1 ? x1 : l.x + l.w, n = last - first > 96 ? 96 : last - first;
            uint16_t* const there = to + (row - y0) * stride + first - x0;
            for (int i = 0; i < n; i++) line[i] = (uint16_t)(there[i] << 8 | there[i] >> 8);
            letter_paint(&l, row, row + 1, line, first, n);
            for (int i = 0; i < n; i++) there[i] = (uint16_t)(line[i] << 8 | line[i] >> 8);
        }
    }
}
// As room_on, in a window that is a circle.
static int dial_half(const VgDial* d, int row) {
    const float r = d->hole + .5f, dy = row + .5f - d->middle;
    return fabsf(dy) >= r ? 0 : (int)(sqrtf(r * r - dy * dy) + .5f);
}
float vg_dial_room(const VgDial* d, int face, int y) {
    const int a = dial_half(d, y - FACES[face].height / 2), b = dial_half(d, y - 1);
    return 2 * (a < b ? a : b) - 6;
}
int vg_dial_say(const VgDial* d, const char* first, const char* second, int y[2]) {
    const int two = second[0] != 0;
    int face = d->say_face;
    for (;;) {
        const int16_t* const at = face == d->say_face ? d->say : d->say_close;
        y[0] = two ? at[0] : (d->say[0] + d->say[1]) / 2;
        y[1] = at[1];
        if (line_width(face, first) <= vg_dial_room(d, face, y[0]) && (!two || line_width(face, second) <= vg_dial_room(d, face, y[1]))) return face;
        const int smaller = face == d->say_face ? d->say_small : FACES[face].smaller;
        if (smaller == face) return face;
        face = smaller;
    }
}
