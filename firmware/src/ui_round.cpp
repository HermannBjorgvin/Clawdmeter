#include "ui_round.h"
#include "paper.h"
#include "theme.h"
#include "display_geometry.h"
#include "mascot.h"
#include "layout.h"
#include "voxel/world_dial.h"
#include <initializer_list>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

LV_FONT_DECLARE(font_styrene_20);
LV_FONT_DECLARE(font_tiempos_34);
LV_FONT_DECLARE(font_tiempos_56);
LV_FONT_DECLARE(font_mono_20);

// ---- Places, on the 466 px glass. On a 480 px one they are as many pixels
// further from the edge as Voxel World's (vg_dial): 7.
#define MADE_FOR     466
// The clock stands in the opening of the rings, as the world has it.
#define COLUMN_DX    92                // from the middle of the glass to the middle of a column
#define LABEL_Y      124               // the lines the lettering stands on
#define NUMBER_Y     184
#define UNDER_Y      216
#define BATTERY_Y    165               // its middle: upright, between the two numbers and level with them
#define LONE_LOWER   12                // one number alone stands so much lower,
#define BATTERY_ONE_Y 105              // and the battery over it, lying
#define BATTERY_W    LAYOUT_BATT_W_MID
#define METERS_Y     214               // the one line the numbers step back to during an alert
static const int16_t PAIR_Y[4] = {150, 186, 212, 246};
#define STROKE_W     26                // instead of a number nobody knows
#define STROKE_H     4
#define STROKE_UP    19

#define STALE_OPA    115               // 45 % of 255, as the world has it

static VgDial   dial;
static int      over;                  // how much larger than MADE_FOR all around
static bool     created = false;
static RoundView  view = ROUND_METERS;
static bool     moving = false;        // the rings are on their way to somewhere
static uint32_t moved_ms = 0;

static lv_obj_t *back, *front;         // what is painted here, behind Clawd and in front of him
static lv_obj_t *label[2], *number[2], *under[2], *pair[4], *battery;
static bool     has_battery = false;

// Lettering that is painted here, as the world does it.
struct Written {
    char     s[ALERT_LEN + 3];         // half an alert, or all of it, and the dots of shorten()
    char     star[8];                  // the word's: stands where s begins, which has two blanks for it
    int      face;
    float    x;
    int      y, k;
    uint32_t rgb;
};
// All that is larger than a few bytes: there is memory for it only on a round
// panel. The smallest of these chips have no other use for it.
struct Shown {
    VgRings    rings;
    RoundFacts facts;
    Written    clock, half;                            // half: AM or PM, small beside it
    Written    word, say[2], meters[5];                // the last two: an alert, and the numbers under it
    char       alert[ALERT_LEN], wanted[ALERT_LEN];    // what is on the glass, or on its way, and what should be
    const uint8_t* icon[2];                            // the battery's drawing, 36 px and 24 px
    bool           turns;                              // it is a battery, not the plug
    uint8_t        battery[BATTERY_W * BATTERY_W];     // as it is on the glass
    lv_image_dsc_t battery_image;
};
static Shown* shown = nullptr;
static int     n_say = 0, n_meters = 0;
static int8_t  meter_of[5];            // whose they are: 2 x the column, + 1 for the number; -1: the dot between them
static float   arrived = 0;            // how far the alert has come: 0 not at all, ARRIVED all there (see compose)
static uint32_t arrived_ms = 0;
#define ARRIVED      .62f              // seconds
#define WARM         .34f              // up to here the floor takes his colour
#define NO_MESSAGE   .32f              // up to here nothing can be read of it yet
static bool on_its_way(void) { return arrived > 0 && arrived < ARRIVED; }

// Room for him: the scene he is doing, what it needs, and where the columns are.
static const ClawdAnim* scene = nullptr;
static RoomPlan room = {true, {}, 1, 0};
static RoomMove room_way;
static bool     aside = false;
static int16_t  out[ROOM_STEPS] = {};  // so far each row is out now, and so much of the battery is gone

static void write_alert(void);
static void plan_room(void);

#if ROUND_SCREEN
bool round_on(void) { return created; }
#endif
int  round_feet(void) { return dial.feet; }
int  round_middle(void) { return dial.middle; }
int  round_cell(void) { return dial.cell; }
int  round_rim(void) { return dial.rings[shown->facts.rings.none & 1][0]; }

// ---- Painting

static void changed(lv_obj_t* o, int x0, int y0, int x1, int y1) {
    if (!o || x1 <= x0 || y1 <= y0) return;
    const lv_area_t a = {x0, y0, x1 - 1, y1 - 1};
    lv_obj_invalidate_area(o, &a);
}
static void changed_text(lv_obj_t* o, const Written& w) {
    int b[4];
    vg_text_box(w.face, w.s, w.x, w.y, b);
    changed(o, b[0], b[1], b[2], b[3]);
    if (!w.star[0]) return;
    vg_text_box(w.face, w.star, w.x, w.y, b);
    changed(o, b[0], b[1], b[2], b[3]);
}
static void paint_text(const Paper& p, const Written& w) {
    if (!w.s[0] && !w.star[0]) return;
    uint16_t* const to = p.row(p.y0) + p.x0;
    vg_text_paint(w.face, w.s, w.x, w.y, w.rgb, w.k, p.x0, p.y0, p.x1, p.y1, to, p.stride);
    if (w.star[0]) vg_text_paint(w.face, w.star, w.x, w.y, w.rgb, w.k, p.x0, p.y0, p.x1, p.y1, to, p.stride);
}

// The lines of the floor he stands on (world_floor.c). During an alert they have his colour.
static uint32_t floor_rgb(void) { return theme_mix(theme_hex(TH_BG), theme_hex(TH_DIM), 1 / 2.0f); }
static float part_of(float a, float b) {               // of the way the alert has come: from a to b seconds
    const float k = (arrived - a) / (b - a);
    return k < 0 ? 0 : k > 1 ? 1 : k;
}
static float smooth(float k) { return k * k * (3 - 2 * k); }
static float slowing(float k) { return 1 - (1 - k) * (1 - k); }
static float between(float a, float b, float k) { return a + (b - a) * k; }

static void draw_back(lv_event_t* e) {
    Paper p;
    if (!paper_open(e, &p)) return;
    const uint32_t lines = theme_mix(floor_rgb(), theme_hex(TH_ACCENT), smooth(part_of(0, WARM)));
    for (int y = p.y0; y < p.y1; y++) vg_floor_row(&dial, y, p.x0, p.x1, lines, p.row(y) + p.x0);
    paint_text(p, shown->clock);
    paint_text(p, shown->half);
    if (on_its_way()) {
        vg_pieces_paint(p.x0, p.y0, p.x1, p.y1, p.row(p.y0) + p.x0, p.stride);
        return;
    }
    if (arrived > 0) {
        for (int i = 0; i < n_say; i++) paint_text(p, shown->say[i]);
        for (int i = 0; i < n_meters; i++) paint_text(p, shown->meters[i]);
        return;
    }
}
static void draw_front(lv_event_t* e) {
    Paper p;
    if (!paper_open(e, &p)) return;
    // Most of what changes lies well inside the rings.
    const int m = dial.middle, dx = LV_MAX(m - p.x0, p.x1 - m), dy = LV_MAX(m - p.y0, p.y1 - m), in = round_rim() - 1;
    if (dx * dx + dy * dy > in * in)
        for (int y = p.y0; y < p.y1; y++) vg_rings_row(&shown->rings, y, p.x0, p.x1, p.row(y) + p.x0);
    if (arrived == 0) paint_text(p, shown->word);
}

// ---- Lettering

static float middle_x(int face, const char* s, int at) { return at - vg_text_width(face, s) * .5f; }

static bool two_columns(void) { return view == ROUND_METERS && shown->facts.columns == 2; }
// The battery as it is on the glass: a quarter turn to the left between the two
// numbers, and as small as it is by now. An image of LVGL's can do both, but not
// well.
static void draw_battery(int gone) {
    const bool two = two_columns();
    const int w = two ? BATTERY_W : LAYOUT_BATT_W_SMALL;
    const uint8_t* const from = shown->icon[!two];
    enum { FINE = 4 };                 // so many points to a pixel, each way
    const float step = 100.0f / (100 - gone) / FINE, first = w * .5f - (BATTERY_W * FINE - 1) * .5f * step;
    for (int y = 0, i = 0; y < BATTERY_W; y++) for (int x = 0; x < BATTERY_W; x++, i++) {
        int sum = 0;
        for (int j = 0; j < FINE * FINE; j++) {
            const int across = (int)floorf(first + (x * FINE + j % FINE) * step), down = (int)floorf(first + (y * FINE + j / FINE) * step);
            const bool turned = two && shown->turns;
            const int sx = turned ? w - 1 - down : across, sy = turned ? across : down;
            if (sx >= 0 && sx < w && sy >= 0 && sy < w) sum += from[sy * w + sx];
        }
        shown->battery[i] = sum / (FINE * FINE);
    }
}
static void place_battery(void) {
    if (!battery) return;
    if (!has_battery || arrived > 0 || out[ROOM_MIDDLE] >= 100) {
        lv_obj_add_flag(battery, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    draw_battery(out[ROOM_MIDDLE]);
    lv_obj_clear_flag(battery, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(battery, dial.middle - BATTERY_W / 2, (two_columns() ? BATTERY_Y : BATTERY_ONE_Y) + over - BATTERY_W / 2);
    lv_obj_invalidate(battery);
}

static void put(lv_obj_t* o, const char* s, int middle, int y) {
    if (strcmp(lv_label_get_text(o), s) != 0) lv_label_set_text(o, s);
    const lv_font_t* f = lv_obj_get_style_text_font(o, LV_PART_MAIN);
    lv_obj_set_pos(o, middle - layout_text_width(f, s) / 2, y - (f->line_height - f->base_line));
}
static void show_if(lv_obj_t* o, bool on) {
    if (on) lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
    else    lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}
// It stays there during an alert, and comes once the rings have opened for it.
static void write_clock(void) {
    const VgDialClock c = vg_dial_clock(dial.clock_face, dial.half_face, dial.middle, dial.clock, vg_rings_open(&shown->rings) ? shown->facts.rings.clock : "");
    const auto write = [](Written* w, const char* s, int face, int x, ThemeColor colour) {
        Written now = {};
        snprintf(now.s, sizeof(now.s), "%s", s);
        now.face = face;
        now.x = x;
        now.y = dial.clock;
        now.k = 32;
        now.rgb = theme_hex(colour);
        if (!memcmp(&now, w, sizeof(now))) return;
        changed_text(back, *w);
        *w = now;
        changed_text(back, *w);
    };
    write(&shown->clock, c.figures, dial.clock_face, c.x, TH_TEXT);
    write(&shown->half, c.half, dial.half_face, c.half_x, TH_DIM);
}
static uint32_t pace_rgb(uint8_t pace) { return theme_hex(pace == 0 ? TH_DIM : pace == 1 ? TH_GREEN : pace == 2 ? TH_AMBER : TH_RED); }

static void write_pair(void) {
    for (int i = 0; i < 4; i++) show_if(pair[i], view == ROUND_PAIR && arrived == 0);
}

static int column_x(int i, RoomRow row) { return shown->facts.columns == 1 ? dial.middle : dial.middle + (i ? COLUMN_DX + out[row] : -COLUMN_DX - out[row]); }

// So much lower than for 466 px the columns stand.
static int columns_lower(void) { return over + (shown->facts.columns == 1 ? LONE_LOWER : 0); }

static void floor_changed(void) {
    int b[4];
    vg_floor_box(&dial, b);
    changed(back, b[0], b[1], b[2], b[3]);
}

static void write_columns(void) {
    const int low = columns_lower();
    const lv_opa_t opa = shown->facts.rings.stale ? STALE_OPA : LV_OPA_COVER;
    for (int i = 0; i < 2; i++) {
        const RoundColumn& c = shown->facts.column[i];
        const bool mine = view == ROUND_METERS && i < shown->facts.columns, here = mine && arrived == 0;
        show_if(label[i], here);
        show_if(number[i], here);
        show_if(under[i], here && c.under[0]);
        if (!mine) continue;
        put(label[i], c.label, column_x(i, ROOM_LABEL), LABEL_Y + low);
        put(under[i], c.under, column_x(i, ROOM_UNDER), UNDER_Y + low);
        lv_obj_set_style_text_color(under[i], lv_color_hex(pace_rgb(c.under_pace)), 0);
        if (c.number[0]) {
            lv_obj_set_style_bg_opa(number[i], LV_OPA_TRANSP, 0);
            lv_obj_set_size(number[i], LV_SIZE_CONTENT, LV_SIZE_CONTENT);
            put(number[i], c.number, column_x(i, ROOM_NUMBER), NUMBER_Y + low);
        } else {                       // a stroke
            lv_label_set_text(number[i], "");
            lv_obj_set_style_bg_opa(number[i], LV_OPA_50, 0);
            lv_obj_set_size(number[i], STROKE_W, STROKE_H);
            lv_obj_set_pos(number[i], column_x(i, ROOM_NUMBER) - STROKE_W / 2, NUMBER_Y + low - STROKE_UP);
        }
        for (lv_obj_t* o : {label[i], number[i], under[i]}) lv_obj_set_style_opa(o, c.number[0] ? opa : LV_OPA_COVER, 0);
    }
    plan_room();
}

// ---- Room for him

static RoomGlass room_glass(void) {
    RoomGlass g = {};
    const int low = columns_lower() - dial.middle;
    if (has_battery && two_columns()) {
        const bool lies = !shown->turns;                // the plug fills its square, a battery is 22 px wide
        g.middle = {(int16_t)(lies ? -BATTERY_W / 2 : -11), (int16_t)(BATTERY_Y + over - dial.middle - BATTERY_W / 2), (int16_t)(lies ? BATTERY_W / 2 : 11), (int16_t)(BATTERY_Y + over - dial.middle + BATTERY_W / 2)};
    }
    g.columns = view == ROUND_METERS ? shown->facts.columns : 0;
    g.feet = dial.feet - dial.middle;
    g.cell = dial.cell;
    g.rim = round_rim();
    for (int i = 0; i < g.columns; i++) {
        const RoundColumn& c = shown->facts.column[i];
        const int middle = shown->facts.columns == 1 ? 0 : i ? COLUMN_DX : -COLUMN_DX;
        const struct { const char* s; int face, y; const lv_font_t* font; } rows[ROOM_ROWS] = {
            {c.label, VG_S20, LABEL_Y, &font_styrene_20}, {c.number, VG_T56, NUMBER_Y, &font_tiempos_56}, {c.under, VG_S20, UNDER_Y, &font_styrene_20}};
        for (int r = 0; r < ROOM_ROWS; r++) {
            int b[4];
            const int y = rows[r].y + low;
            vg_text_box(rows[r].face, rows[r].s, middle - layout_text_width(rows[r].font, rows[r].s) / 2, y, b);
            g.text[i][r] = {(int16_t)b[0], (int16_t)b[1], (int16_t)b[2], (int16_t)b[3]};
        }
        if (!c.number[0]) g.text[i][ROOM_NUMBER] = {(int16_t)(middle - STROKE_W / 2), (int16_t)(NUMBER_Y + low - STROKE_UP), (int16_t)(middle + STROKE_W / 2), (int16_t)(NUMBER_Y + low - STROKE_UP + STROKE_H)};
    }
    return g;
}
static void go_aside(void) {
    static const int16_t HOME[ROOM_STEPS] = {};
    room_go(&room_way, aside ? room.step : HOME, lv_tick_get());
}
// They say something else now, which may be wider.
static void plan_room(void) {
    if (!scene) return;
    room = room_plan(room_glass(), scene);
    go_aside();
}
// While Voxel World has the panel nothing ticks here, and the columns stay where
// the tap found them: that is where a change that is taken back ends.
static void aside_tick(void) {
    static uint32_t last = 0;
    const uint32_t ms = lv_tick_get();
    if (ms - last > 200) {
        room_way.since += ms - last;
        if ((int32_t)(ms - room_way.since) < 0) room_way.since = ms;       // it was sent off meanwhile: new numbers
    }
    last = ms;
    int16_t now[ROOM_STEPS];
    room_at(&room_way, ms, now);
    lv_obj_t* const* const rows[ROOM_ROWS] = {label, number, under};
    for (int r = 0; r < ROOM_ROWS; r++) {
        const int by = now[r] - out[r];
        out[r] = now[r];
        if (by && shown->facts.columns == 2) for (int i = 0; i < 2; i++) {
            lv_obj_t* const o = rows[r][i];
            lv_obj_set_x(o, lv_obj_get_style_x(o, LV_PART_MAIN) + (i ? by : -by));
        }
    }
    if (now[ROOM_MIDDLE] != out[ROOM_MIDDLE]) {
        out[ROOM_MIDDLE] = now[ROOM_MIDDLE];
        place_battery();
    }
}
bool round_fits(const ClawdAnim* a) { return !created || room_plan(room_glass(), a).fits; }
const RoomPlan& round_room(const ClawdAnim* a) {
    if (scene != a) {
        scene = a;
        room = {true, {}, 1, 0};
        plan_room();
    }
    return room;
}
void round_step_aside(bool on) {
    if (!created) return;
    aside = on;
    go_aside();
}
bool round_clear(uint16_t frame) { return !scene || !room_moving(&room_way, lv_tick_get()) || room_clear(room_glass(), out, scene, frame); }

// ---- The rings

static void ring_colours(void) {
    const bool codex = shown->facts.look == ROUND_CODEX;
    const uint32_t text = theme_hex(TH_TEXT), track = theme_ring_track();
    const uint32_t claude[6] = {track, theme_hex(TH_GREEN), theme_hex(TH_AMBER), theme_hex(TH_RED), theme_fable_hex(), text};
    const uint32_t other[6]  = {track, text, text, text, theme_fable_hex(), theme_hex(TH_DIM)};
    const uint32_t grey = theme_mix(theme_hex(TH_BG), theme_hex(TH_DIM), .8f);
    const uint32_t period[6] = {track, grey, grey, grey, grey, text};
    for (int i = 0; i < 3; i++) shown->rings.ground[i] = theme_hex(TH_BG) >> (16 - 8 * i) & 255;
    vg_rings_colours(&shown->rings, 0, codex ? other : claude);
    vg_rings_colours(&shown->rings, 1, codex ? other : shown->facts.look == ROUND_SPEND ? period : claude);
}
static bool show_rings(void) {         // whether there was anything to show
    vg_rings_ready(&shown->rings, &shown->facts.rings);
    // LVGL keeps a list of 32 places, and draws the whole panel when there are
    // more: a ring that changes all over is given to it in larger bits.
    int n = shown->rings.all;
    for (int r = 0; r < 2; r++) for (int i = 0; i < 100; i++) n += shown->rings.changed[r][i] != 0;
    const int together = n > 20 ? 10 : 1;
    int b[4], in_b = 0;
    for (int x, y, w, h; vg_rings_piece(&shown->rings, &x, &y, &w, &h);) {
        b[0] = in_b ? LV_MIN(b[0], x) : x;
        b[1] = in_b ? LV_MIN(b[1], y) : y;
        b[2] = in_b ? LV_MAX(b[2], x + w) : x + w;
        b[3] = in_b ? LV_MAX(b[3], y + h) : y + h;
        if (++in_b < together) continue;
        changed(front, b[0], b[1], b[2], b[3]);
        in_b = 0;
    }
    if (in_b) changed(front, b[0], b[1], b[2], b[3]);
    return n > 0;
}

static void meters_changed(void) {
    for (int i = 0; arrived > 0 && i < n_meters; i++) changed_text(back, shown->meters[i]);
}
void round_show(const RoundFacts& f, RoundView v, bool at_once) {
    if (!created || (v == view && !at_once && !memcmp(&f, &shown->facts, sizeof(f)))) return;         // most of the time: nothing new
    const int rim = round_rim();
    memcpy(&shown->facts, &f, sizeof(shown->facts));
    view = v;
    place_battery();
    write_columns();
    write_pair();
    ring_colours();
    if (at_once) vg_rings_set(&shown->rings, &shown->facts.rings);
    show_rings();
    write_clock();
    moving = true;
    if (rim != round_rim()) {
        mascot_repaint();
    }
    if (shown->alert[0]) {                    // its small line says the same as the columns would
        meters_changed();
        write_alert();
        meters_changed();
    }
}

// ---- The word

float round_word_room(void) { return vg_dial_room(&dial, dial.word_face, dial.word); }
float round_word_width(const char* text) { return vg_text_width(dial.word_face, text); }
void round_word(const char* star, const char* text) {
    if (!created) return;
    Written w = {};
    snprintf(w.s, sizeof(w.s), "%s%s", star[0] ? "  " : "", text);
    snprintf(w.star, sizeof(w.star), "%s", star);
    w.face = dial.word_face;
    w.x = (int)middle_x(dial.word_face, w.s, dial.middle);
    w.y = dial.word;
    w.k = 32;
    w.rgb = theme_hex(TH_ACCENT);
    if (memcmp(&w, &shown->word, sizeof(w)) == 0) return;
    const bool same = !strcmp(w.s, shown->word.s) && w.rgb == shown->word.rgb;
    if (same) {                        // only the star turns
        for (const char* s : {shown->word.star, w.star}) {
            int b[4];
            vg_text_box(dial.word_face, s, w.x, w.y, b);
            if (arrived == 0) changed(front, b[0], b[1], b[2], b[3]);
        }
    } else changed_text(front, shown->word);
    shown->word = w;
    if (!same) changed_text(front, shown->word);
}

// ---- The battery, and the pairing hint

void round_battery(const uint8_t* alpha, const uint8_t* alpha_small, bool turns) {
    if (!created || (has_battery && shown->icon[0] == alpha)) return;
    has_battery = true;
    shown->icon[0] = alpha;
    shown->icon[1] = alpha_small;
    shown->turns = turns;
    place_battery();
    plan_room();
}
void round_pair(const char* const lines[3], const char* note, bool note_bright) {
    if (!created) return;
    for (int i = 0; i < 4; i++) put(pair[i], i < 3 ? lines[i] : note, dial.middle, PAIR_Y[i] + over);
    lv_obj_set_style_text_color(pair[3], theme_color(note_bright ? TH_ACCENT : TH_DIM), 0);
}

// ---- An alert

// Over two lines, as evenly as the words allow (as Voxel World does it, world_words.c).
static void split(const char* s, Written* out) {
    const int n = strlen(s);
    int cut = -1, best = 1 << 20;
    for (int i = 1; i < n - 1; i++) {
        if (s[i] != ' ') continue;
        const int longer = LV_MAX(i, n - i - 1);
        if (longer <= best) { best = longer; cut = i; }
    }
    snprintf(out[0].s, sizeof(out[0].s), "%.*s", cut < 0 ? n : cut, s);
    snprintf(out[1].s, sizeof(out[1].s), "%s", cut < 0 ? "" : s + cut + 1);
}
// Not even the smallest font was small enough: as much of it as there is room for.
static void shorten(int face, int y, char* s) {
    const float room = vg_dial_room(&dial, face, y);
    int n = strlen(s);
    if (vg_text_width(face, s) <= room) return;
    while (n > 0) {
        do n--; while (n > 0 && ((uint8_t)s[n] & 0xC0) == 0x80);
        strcpy(s + n, "...");
        if (vg_text_width(face, s) <= room) return;
    }
}
static void add_meter(int of, const char* s, ThemeColor c) {
    snprintf(shown->meters[n_meters].s, sizeof(shown->meters[0].s) - 1, "%s", s);
    shown->meters[n_meters].rgb = theme_hex(c);
    meter_of[n_meters++] = of;
}
static void write_alert(void) {
    memset(shown->say, 0, sizeof(shown->say));
    split(shown->alert, shown->say);
    int y[2];
    const int face = vg_dial_say(&dial, shown->say[0].s, shown->say[1].s, y);
    n_say = shown->say[1].s[0] ? 2 : 1;
    for (int i = 0; i < n_say; i++) {
        shorten(face, y[i], shown->say[i].s);
        shown->say[i].face = face;
        shown->say[i].x = middle_x(face, shown->say[i].s, dial.middle);
        shown->say[i].y = y[i];
        shown->say[i].k = 32;
        shown->say[i].rgb = theme_hex(TH_TEXT);
    }
    // "Session 42% · Week 57%"
    memset(shown->meters, 0, sizeof(shown->meters));
    n_meters = 0;
    if (view != ROUND_METERS) return;
    for (int i = 0; i < shown->facts.columns; i++) {
        const RoundColumn& c = shown->facts.column[i];
        const int len = strlen(c.number);
        if (!len || c.number[len - 1] != '%') continue;
        if (n_meters) add_meter(-1, " \xC2\xB7 ", TH_DIM);
        add_meter(2 * i, c.label, TH_DIM);
        strcat(shown->meters[n_meters - 1].s, " ");
        add_meter(2 * i + 1, c.number, TH_TEXT);
    }
    float all = 0;
    for (int i = 0; i < n_meters; i++) all += vg_text_width(VG_S20, shown->meters[i].s);
    float x = dial.middle - all * .5f;
    for (int i = 0; i < n_meters; i++) {
        shown->meters[i].face = VG_S20;
        shown->meters[i].x = x;
        shown->meters[i].y = METERS_Y + over;
        shown->meters[i].k = shown->facts.rings.stale ? 14 : 32;
        x += vg_text_width(VG_S20, shown->meters[i].s);
    }
}

// ---- How it comes, and the same backwards when it is answered: nothing fades,
// every piece moves or changes its size. The two numbers shrink on the way to
// their places in the small line and their labels come round them, everything
// else shrinks into its own middle, and what he has to say grows where it stands.

// What an LVGL label shows, for painting it at another size.
static Written written(lv_obj_t* o, int face) {
    Written w = {};
    if (lv_label_get_text(o)[0] == 0) return w;
    const lv_font_t* f = lv_obj_get_style_text_font(o, LV_PART_MAIN);
    snprintf(w.s, sizeof(w.s), "%s", lv_label_get_text(o));
    w.face = face;
    w.x = lv_obj_get_style_x(o, LV_PART_MAIN);
    w.y = lv_obj_get_style_y(o, LV_PART_MAIN) + f->line_height - f->base_line;
    w.k = lv_obj_get_style_opa(o, LV_PART_MAIN) >> 3;
    if (w.k == 31) w.k = 32;
    w.rgb = lv_color_to_u32(lv_obj_get_style_text_color(o, LV_PART_MAIN)) & 0xFFFFFF;
    return w;
}
static float width_of(const Written& w) { return vg_text_width(w.face, w.s); }
// k of its size, held in its middle, and at that part of its height.
static void piece(const Written& w, float k, float up = .5f) {
    if (!w.s[0] || k <= .03f) return;
    const float middle = w.x + width_of(w) * .5f, x = middle + (w.x - middle) * k, y = w.y - (1 - k) * vg_capital(w.face) * up;
    vg_piece_text(w.face, w.s, x, y, k, w.rgb, w.k / 32.0f);
    if (w.star[0]) vg_piece_text(w.face, w.star, x, y, k, w.rgb, w.k / 32.0f);
}
static void piece_label(const Written& a, const Written& b) {
    vg_piece_text(b.face, b.s, floorf(between(a.x, b.x, slowing(part_of(.04f, .24f))) + .5f), floorf(between(a.y, b.y, smooth(part_of(.12f, .44f))) + .5f), 1, b.rgb, b.k / 32.0f);
}
static void piece_number(const Written& a, const Written& b) {
    const float k = part_of(.02f, .24f), high = between(vg_capital(a.face), vg_capital(b.face), slowing(k));
    const float middle = between(a.x + width_of(a) * .5f, b.x + width_of(b) * .5f, smooth(k)), y = between(a.y, b.y, k * k);
    const Written& w = k < .5f ? a : b;                // it changes its font at full speed
    const float size = k >= 1 ? 1 : high / vg_capital(w.face);
    vg_piece_text(w.face, w.s, middle - width_of(w) * .5f * size, y, size, w.rgb, w.k / 32.0f);
}
static void compose(void) {
    vg_pieces_clear();
    const float left = 1 - smooth(part_of(0, .18f));
    piece(shown->word, left);
    if (has_battery && left > .03f && out[ROOM_MIDDLE] < 100)
        vg_piece_icon(shown->battery, BATTERY_W, BATTERY_W, lv_obj_get_style_x(battery, LV_PART_MAIN) + BATTERY_W * (1 - left) * .5f, lv_obj_get_style_y(battery, LV_PART_MAIN) + BATTERY_W * (1 - left) * .5f, left, theme_hex(TH_DIM));
    if (view == ROUND_PAIR) for (int i = 0; i < 4; i++) piece(written(pair[i], i ? VG_S20 : VG_T34), left);
    else for (int i = 0; i < shown->facts.columns; i++) {
        const Written l = written(label[i], VG_S20), n = written(number[i], VG_T56);
        int at = -1;
        for (int k = 0; k < n_meters; k++) if (meter_of[k] == 2 * i) at = k;
        if (at >= 0) {
            piece_label(l, shown->meters[at]);
            piece_number(n, shown->meters[at + 1]);
        } else {                       // it isn't in the small line
            piece(l, left);
            piece(n, left);
            if (!n.s[0]) {
                const float w = STROKE_W * left, h = STROKE_H * left;
                vg_piece_box(column_x(i, ROOM_NUMBER) - w * .5f, NUMBER_Y + columns_lower() - STROKE_UP + (STROKE_H - h) * .5f, w, h, theme_hex(TH_DIM), .5f);
            }
        }
        if (shown->facts.column[i].under[0]) piece(written(under[i], VG_S20), left);
    }
    for (int k = 0; k < n_meters; k++) if (meter_of[k] < 0) piece(shown->meters[k], smooth(part_of(.34f, .44f)), .35f);
    piece(shown->say[0], smooth(part_of(NO_MESSAGE, .56f)));
    if (n_say > 1) piece(shown->say[1], smooth(part_of(.38f, ARRIVED)));
}
// Everything moves on: where it was and where it is now is painted again, each
// piece's two places as one where that is hardly more (LVGL keeps only 32).
static void next_picture(void) {
    int box[40][4], n = 0;
    while (n < 20 && vg_piece_place(n, box[n])) n++;
    compose();
    for (int i = 0; n < 40 && vg_piece_place(i, box[n]); i++) n++;
    for (int i = 0; i < n; i++) {
        for (int k = i + 1; k < n; k++) {
            int *const a = box[i], *const b = box[k];
            const int u[4] = {LV_MIN(a[0], b[0]), LV_MIN(a[1], b[1]), LV_MAX(a[2], b[2]), LV_MAX(a[3], b[3])};
            const int both = (a[2] - a[0]) * (a[3] - a[1]) + (b[2] - b[0]) * (b[3] - b[1]);
            if ((u[2] - u[0]) * (u[3] - u[1]) > both) continue;
            memcpy(a, u, sizeof(u));
            memcpy(b, box[--n], sizeof(u));
            k = i;                     // it is larger now: once more against all that are left
        }
        changed(back, box[i][0], box[i][1], box[i][2], box[i][3]);
    }
}
static bool settled(void) { return !strcmp(shown->wanted, shown->alert) && arrived == (shown->alert[0] ? ARRIVED : 0); }
bool round_moving(void) { return created && !settled(); }
// They are no longer there, but the last picture had them, some a pixel past
// where the text at rest ends.
static void close_pieces(void) {
    int b[4];
    for (int i = 0; vg_piece_place(i, b); i++) if (b[3] > dial.feet) changed(back, b[0], b[1], b[2], b[3]);     // above that change_over paints everything
    vg_pieces_close();
}
// From rest to moving, or back: the labels are there only while nothing is up.
static void change_over(void) {
    write_columns();
    write_pair();
    place_battery();
    changed(back, dial.middle - dial.hole, dial.clock + 2, dial.middle + dial.hole, dial.feet + 2);
    floor_changed();
    changed_text(front, shown->word);
}
void round_settle(void) {
    if (!created || settled()) return;
    snprintf(shown->alert, sizeof(shown->alert), "%s", shown->wanted);
    if (shown->alert[0]) write_alert();
    arrived = shown->alert[0] ? ARRIVED : 0;
    close_pieces();
    change_over();
}
void round_alert(const char* message) {
    if (!created) return;
    snprintf(shown->wanted, sizeof(shown->wanted), "%s", message);
    if (settled()) close_pieces();     // nothing has moved yet, and now nothing will
    if (settled() || on_its_way()) return;
    if (!vg_pieces_open()) { round_settle(); return; }
    vg_pieces_clear();
    arrived_ms = lv_tick_get();
}
static void alert_tick(void) {
    if (settled()) return;
    const uint32_t now = lv_tick_get(), ms = now - arrived_ms;
    if (ms < 10) return;
    arrived_ms = now;
    const float s = LV_MIN(ms, 50) * .001f;
    const bool rested = !on_its_way();
    if (strcmp(shown->wanted, shown->alert)) {       // away with this one: to the numbers, or to where the next one can begin
        const float until = shown->wanted[0] ? NO_MESSAGE : 0;
        if (arrived > until) arrived = LV_MAX(until, arrived - s);
        if (arrived <= until) {
            snprintf(shown->alert, sizeof(shown->alert), "%s", shown->wanted);
            if (shown->alert[0]) write_alert();
        }
    }
    if (!strcmp(shown->wanted, shown->alert) && shown->alert[0]) arrived = LV_MIN(ARRIVED, arrived + s);
    if (!on_its_way()) close_pieces();
    if (rested || !on_its_way()) change_over();
    if (!on_its_way()) return;
    next_picture();
    if (arrived < WARM + .05f) floor_changed();
}

// ---- Building it

static lv_obj_t* canvas(lv_obj_t* scr, lv_event_cb_t draw) {
    lv_obj_t* o = lv_obj_create(scr);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, 0, 0);
    lv_obj_set_size(o, dial.size, dial.size);
    lv_obj_clear_flag(o, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    lv_obj_add_event_cb(o, draw, LV_EVENT_DRAW_MAIN, nullptr);
    return o;
}
static lv_obj_t* text(lv_obj_t* scr, const lv_font_t* font) {
    lv_obj_t* o = lv_label_create(scr);
    lv_label_set_text(o, "");
    lv_obj_set_style_text_font(o, font, 0);
    lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    return o;
}

bool round_create(lv_obj_t* scr) {
    const DisplayGeometry g = display_geometry();
    if (!vg_dial(g.width, g.height, &dial)) return false;
    if (!shown) shown = (Shown*)calloc(1, sizeof(Shown));
    if (!shown) return false;
    over = (dial.size - MADE_FOR) / 2;
    vg_rings_init(&shown->rings, &dial);
    memset(&shown->facts, 0, sizeof(shown->facts));
    shown->word = shown->clock = shown->half = Written{};
    has_battery = false;
    scene = nullptr;
    room = {true, {}, 1, 0};
    memset(&room_way, 0, sizeof(room_way));
    aside = false;
    memset(out, 0, sizeof(out));
    back = canvas(scr, draw_back);
    battery = lv_image_create(scr);
    lv_image_dsc_t& d = shown->battery_image;
    d.header.w = d.header.h = d.header.stride = BATTERY_W;
    d.header.cf = LV_COLOR_FORMAT_A8;
    d.data = shown->battery;
    d.data_size = sizeof(shown->battery);
    lv_image_set_src(battery, &d);
    lv_obj_set_style_image_recolor_opa(battery, LV_OPA_COVER, 0);
    lv_obj_add_flag(battery, LV_OBJ_FLAG_HIDDEN);
    for (int i = 0; i < 2; i++) {
        label[i] = text(scr, &font_styrene_20);
        number[i] = text(scr, &font_tiempos_56);
        lv_obj_set_style_radius(number[i], STROKE_H / 2, 0);
        under[i] = text(scr, &font_styrene_20);
    }
    for (int i = 0; i < 4; i++) pair[i] = text(scr, i ? &font_styrene_20 : &font_tiempos_34);
    created = true;
    RoundFacts none;
    round_facts(nullptr, 0, false, {}, &none);
    round_theme();
    round_show(none, ROUND_PAIR, true);
    return true;
}
void round_create_front(lv_obj_t* scr) {
    front = canvas(scr, draw_front);
}
void round_destroy(void) {
    if (!created) return;
    created = false;
    vg_pieces_close();
    shown->alert[0] = shown->wanted[0] = 0;
    arrived = 0;
    back = front = battery = nullptr;
}

void round_theme(void) {
    if (!created) return;
    for (int i = 0; i < 2; i++) {
        lv_obj_set_style_text_color(label[i], theme_color(TH_DIM), 0);
        lv_obj_set_style_text_color(number[i], theme_color(TH_TEXT), 0);
        lv_obj_set_style_bg_color(number[i], theme_color(TH_DIM), 0);
    }
    lv_obj_set_style_image_recolor(battery, theme_color(TH_DIM), 0);
    lv_obj_set_style_text_color(pair[0], theme_color(TH_TEXT), 0);
    for (int i = 1; i < 3; i++) lv_obj_set_style_text_color(pair[i], theme_color(TH_DIM), 0);
    ring_colours();
    moving = true;
    write_clock();
    write_columns();
    char star[8], line[64];
    snprintf(star, sizeof(star), "%s", shown->word.star);
    snprintf(line, sizeof(line), "%s", shown->word.s + (star[0] ? 2 : 0));
    if (shown->word.s[0]) round_word(star, line);
    if (shown->alert[0]) write_alert();
    floor_changed();
}

// The rings walk to where they belong, a step every 20 ms as in the world.
void round_tick(void) {
    if (!created) return;
    aside_tick();
    alert_tick();
    if (!moving) return;
    const uint32_t now = lv_tick_get();
    if (now - moved_ms > 200) moved_ms = now - 20;
    bool any = false;
    for (; now - moved_ms >= 20; moved_ms += 20) {
        vg_rings_tick(&shown->rings, &shown->facts.rings);
        any = true;
    }
    if (!any) return;
    // The end of one colour's way round changes nothing, and the next one may
    // begin after it: at rest is where nothing changes twice.
    static bool still = false;
    const bool was = still;
    still = !show_rings();
    write_clock();
    if (still && was) moving = still = false;
}

// ---- What the change to Voxel World has to know

static void measure_label(lv_obj_t* o, VgLine* l) {
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return;
    const lv_font_t* f = lv_obj_get_style_text_font(o, LV_PART_MAIN);
    lv_area_t a;
    lv_obj_get_coords(o, &a);
    snprintf(l->s, sizeof(l->s), "%s", lv_label_get_text(o));
    l->font = f;
    l->x = a.x1;
    l->y = a.y1 + f->line_height - f->base_line;
    l->c = lv_color_to_u32(lv_obj_get_style_text_color(o, LV_PART_MAIN)) & 0xffffff;
}
static void measure_clock(const Written& w, const lv_font_t* f, VgLine* l) {
    snprintf(l->s, sizeof(l->s), "%s", w.s);
    l->font = f;
    l->x = (int16_t)w.x;
    l->y = w.y;
    l->c = w.rgb;
}
static VgBox box_of(int x, int y, int w, int h, int r, uint32_t rgb) { return {(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, (int16_t)r, rgb}; }

void round_measure_word(VgMeters* m) {
    m->word = {};
    if (arrived > 0) return;
    snprintf(m->word.s, sizeof(m->word.s), "%s%s", shown->word.star, shown->word.s + (shown->word.star[0] ? 1 : 0));
    m->word.font = &font_mono_20;
    m->word.x = (int16_t)shown->word.x;
    m->word.y = shown->word.y;
    m->word.c = shown->word.rgb;
}
void round_measure(VgMeters* m) {
    lv_obj_update_layout(lv_screen_active());
    m->round = 1;
    m->opa = shown->facts.rings.stale ? STALE_OPA : 255;
    m->count = shown->facts.columns;
    measure_clock(shown->clock, &font_tiempos_56, &m->clock);
    measure_clock(shown->half, &font_styrene_20, &m->half);
    round_measure_word(m);
    for (int i = 0; i < shown->facts.columns; i++) {
        VgMeter& c = m->meter[i];
        measure_label(label[i], &c.title);
        measure_label(under[i], &c.reset);
        if (shown->facts.column[i].number[0]) measure_label(number[i], &c.percent);
        else c.bar = box_of(column_x(i, ROOM_NUMBER) - STROKE_W / 2, NUMBER_Y + columns_lower() - STROKE_UP, STROKE_W, STROKE_H, STROKE_H / 2, theme_mix(theme_hex(TH_BG), theme_hex(TH_DIM), .5f));
    }
    m->floor = floor_rgb();
    if (lv_obj_has_flag(battery, LV_OBJ_FLAG_HIDDEN)) return;
    m->battery.x = lv_obj_get_x(battery);
    m->battery.y = lv_obj_get_y(battery);
    m->battery.w = m->battery.h = BATTERY_W;
    m->battery.alpha = shown->battery;
    m->battery.c = theme_hex(TH_DIM);
}
