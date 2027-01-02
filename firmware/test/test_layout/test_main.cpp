// layout_compute() on every supported panel shape, measured with the real
// fonts (fonts.c): everything stays on the glass, nothing overlaps, every
// string the meters can show fits its slot, and the boards on main keep the
// exact layout they were tuned with.
#include <unity.h>
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <initializer_list>
#include "../../src/layout.cpp"
#include "reset_time.h"
#include "boards/diy_esp32/profile.h"

struct Panel { const char* name; int16_t w, h; bool round; };

// Every supported shape: the boards on main, then the open ports' panels.
static const Panel PANELS[] = {
    { "AMOLED-2.16 / LCD-4",  480, 480, false },
    { "AMOLED-1.8",           368, 448, false },
    { "AMOLED-2.06",          410, 502, false },
    { "LCD-1.54",             240, 240, false },
    { "CYD / M5Stack FIRE",   320, 240, false },
    { "CYD portrait / LCD-2", 240, 320, false },
    { "LilyGO T4-S3",         450, 600, false },
    { "T4-S3 landscape",      600, 450, false },
    { "T-Display S3",         170, 320, false },
    { "LCD-1.47",             320, 172, false },
    { "T-Display S3 landscape", 320, 170, false },
    { "320x200 strip",        320, 200, false },
    { "M5StickS3",            135, 240, false },
    { "AMOLED-1.32 / 1.43 / 1.75C / 1.75", 466, 466, true },
    { "LCD-2.1 / 2.8C",       480, 480, true  },
    { "ePaper 1.54",          200, 200, false },
    { "LCD-1.83",             240, 284, false },
    { "LCD-3.5-C",            320, 480, false },
    { "LCD-3.5-C landscape",  480, 320, false },
    { "Xingzhi Cube",         284, 240, false },
};

struct Box { int x, y, w, h; };

static char where[160];
static const Panel* P;
static Layout L;

static void fail(const char* what, Box b) {
    snprintf(where, sizeof(where), "%s %dx%d%s: %s (%d,%d %dx%d)", P->name, P->w, P->h,
             P->round ? " round" : "", what, b.x, b.y, b.w, b.h);
    TEST_FAIL_MESSAGE(where);
}

static bool on_glass(int x, int y) {
    if (x < 0 || y < 0 || x > P->w || y > P->h) return false;
    if (!P->round) return true;
    const float r = (P->w < P->h ? P->w : P->h) / 2.0f;
    const float dx = x - P->w / 2.0f, dy = y - P->h / 2.0f;
    return dx * dx + dy * dy <= r * r + 0.5f;
}

// The box is on the glass (a round panel: all four corners, `round_r` in
// from a rounded box's corners).
static void check_on_glass(const char* what, Box b, int round_r = 0) {
    const int c = round_r - (int)(round_r / 1.41421f);
    if (!on_glass(b.x + c, b.y + c) || !on_glass(b.x + b.w - c, b.y + c) ||
        !on_glass(b.x + c, b.y + b.h - c) || !on_glass(b.x + b.w - c, b.y + b.h - c))
        fail(what, b);
}

static bool overlap(Box a, Box b) {
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

static void check_apart(const char* what, Box a, Box b) {
    if (overlap(a, b)) {
        snprintf(where, sizeof(where), "%s: (%d,%d %dx%d) vs (%d,%d %dx%d)", what,
                 a.x, a.y, a.w, a.h, b.x, b.y, b.w, b.h);
        fail(where, a);
    }
}

static int text_w(const lv_font_t* f, const char* s) { return layout_text_width(f, s); }
static int reset_w(const char* s, void*) { return layout_text_width(L.reset_font, s); }
// The mode a reset line of that form is drawn in on both cards, as ui.cpp asks.
static ResetTimeMode reset_shown(ResetTimeMode mode, int clock_fmt, bool day) {
    const int w = (L.card[1].w > 0 && L.card[1].w < L.card[0].w ? L.card[1].w : L.card[0].w) - 2 * L.pad_x;
    return reset_time_shown(mode, clock_fmt, day, reset_w, nullptr, w);
}
static const char* mode_name(ResetTimeMode m) {
    return m == RESET_TIME_BOTH ? "both" : m == RESET_TIME_TIME ? "time" : "countdown";
}
// Whether the Fable label fits beside the widest line of that reset mode and
// form, as ui.cpp fable_label_fits() asks.
static bool fable_beside(ResetTimeMode mode, int clock_fmt, bool day) {
    const ResetTimeMode shown = reset_shown(mode, clock_fmt, day);
    const int line_w = reset_time_widest(shown, clock_fmt, day, reset_w, nullptr);
    return layout_fable_fits(L, L.card[0].w - 2 * L.pad_x - line_w - L.fable_gap);
}
// Ink height of a line of digits or capitals: the line box minus the descender.
static int ink_h(const lv_font_t* f) { return f->line_height - f->base_line; }

static Box logo_art() {
    const int art_h = L.small_icons ? 32 : 48;   // clawd_still.h
    return { L.logo_x, L.logo_y + (logo_slot(L) - art_h) / 2, logo_w(L), art_h };
}
static Box battery() { return { L.batt_x, L.batt_y, batt_w(L), batt_w(L) }; }
static Box card(int i) { return { L.card[i].x, L.card[i].y, L.card[i].w, L.card[i].h }; }
static Box status_box(const char* text) {
    const int w = text_w(L.status_font, text), lh = line_h(L.status_font);
    return { (P->w - w) / 2, P->h + L.status_y - lh, w, lh };
}

// Clock strings for one format: every time of day, and "Usage" with the
// 24-hour clock.
static void each_title(bool h12, void (*fn)(const char*)) {
    char buf[12];
    for (int h = 0; h < 24; h++)
        for (int m = 0; m < 60; m++) {
            if (h12) snprintf(buf, sizeof(buf), "%d:%02d %s", h % 12 ? h % 12 : 12, m, h < 12 ? "AM" : "PM");
            else     snprintf(buf, sizeof(buf), "%02d:%02d", h, m);
            fn(buf);
        }
    if (!h12) fn("Usage");
}

static int title_fmt;
static void check_title(const char* text) {
    const lv_font_t* f = L.title_font[title_fmt];
    const int w = text_w(f, text);
    const Box t = { L.title_cx - w / 2, L.title_y[title_fmt], w, line_h(f) };
    check_on_glass("title", t);
    check_apart("title vs corner Clawd", t, logo_art());
    check_apart("title vs battery", t, battery());
}

static Box host() { return { L.host_x, L.host_y, L.host_w, L.host_w }; }
static void check_host_title(const char* text) {
    const lv_font_t* f = L.host_title_font[title_fmt];
    const int w = text_w(f, text);
    const Box t = { L.title_cx - w / 2, L.host_title_y[title_fmt], w, line_h(f) };
    check_on_glass("title beside the number", t);
    check_apart("title vs corner Clawd", t, logo_art());
    check_apart("title vs number", t, host());
}

static void check_resets_card(void);

// The Fable label beside a reset line, as ui.cpp places it: for every reset
// mode, clock format and form (a day or more out, or less), at the right end
// of the card's inside, its baseline on the line's. Where it shows, it's on
// the glass and a word space or more clear of the widest line (its baseline
// is the reset line's, which "reset line vs card bottom" keeps in the card),
// and its dot sits inside the number's line. ui.cpp place_fable_label uses
// the same position, which this repeats rather than runs (it needs LVGL).
static void check_fable_label(Box c) {
    const int inner_w = L.card[0].w - 2 * L.pad_x;
    const int baseline = L.reset_y + L.reset_font->line_height - L.reset_font->base_line;
    for (ResetTimeMode m : { RESET_TIME_COUNTDOWN, RESET_TIME_TIME, RESET_TIME_BOTH })
        for (int fmt : { 12, 24 })
            for (bool day : { false, true }) {
                if (!fable_beside(m, fmt, day)) continue;
                const lv_font_t* f = L.reset_font;
                const int line_w = reset_time_widest(reset_shown(m, fmt, day), fmt, day, reset_w, nullptr);
                const int w = layout_fable_label_w(f);
                const int top = baseline - (f->line_height - f->base_line);
                const Box label = { c.x + L.pad_x + inner_w - w, c.y + L.pad_y + top, w, line_h(f) };
                // At least a word space clear of the line, whatever fable_gap says.
                const int space = text_w(L.reset_font, " ");
                const Box line = { c.x + L.pad_x, c.y + L.pad_y + L.reset_y, line_w + space, line_h(L.reset_font) };
                check_on_glass("Fable label", label);
                check_apart("Fable label vs reset line", label, line);
                const FableDot d = layout_fable_dot(f);
                if (d.d < 4 || baseline - d.rise - d.d / 2 < top) fail("Fable dot", label);
            }
}

static void check_panel(const Panel& p) {
    P = &p;
    L = layout_compute({ p.w, p.h, p.round });

    // Header.
    check_on_glass("corner Clawd", logo_art());
    check_on_glass("battery", battery());
    check_apart("corner Clawd vs battery", logo_art(), battery());
    for (title_fmt = 0; title_fmt < 2; title_fmt++)
        if (L.title_font[title_fmt]) each_title(title_fmt == 1, check_title);
    if (p.w >= 200 && !L.title_font[0]) fail("no room for the title", { 0, 0, p.w, 0 });

    // The followed computer's number.
    const Box number = host();
    check_on_glass("number", number);
    check_apart("number vs battery", number, battery());
    check_apart("number vs corner Clawd", number, logo_art());
    check_apart("number vs card", number, card(0));
    check_apart("number vs lone card", number, { layout_lone_card_x(L), layout_lone_card_y(L), L.card[0].w, L.card[0].h });
    for (title_fmt = 0; title_fmt < 2; title_fmt++)
        if (L.host_title_font[title_fmt]) each_title(title_fmt == 1, check_host_title);
    if (p.w >= 200 && !L.host_title_font[0]) fail("no room for the title beside the number", { 0, 0, p.w, 0 });

    // Cards: on the glass, apart, below the header, above the status line.
    for (int i = 0; i < 2; i++) {
        check_on_glass("card", card(i), 8);
        check_apart("card vs corner Clawd", card(i), logo_art());
        check_apart("card vs battery", card(i), battery());
        for (title_fmt = 0; title_fmt < 2; title_fmt++) {
            const lv_font_t* f = L.title_font[title_fmt];
            if (!f) continue;
            check_apart("card vs title", card(i), { 0, L.title_y[title_fmt], p.w, ink_h(f) });
        }
    }
    check_apart("cards", card(0), card(1));

    // The first card alone (acct "week"), where ui.cpp draws it: centred on
    // the space both take, clear of the header.
    const Box lone = { layout_lone_card_x(L), layout_lone_card_y(L), L.card[0].w, L.card[0].h };
    check_on_glass("lone card", lone, 8);
    check_apart("lone card vs corner Clawd", lone, logo_art());
    check_apart("lone card vs battery", lone, battery());
    for (title_fmt = 0; title_fmt < 2; title_fmt++) {
        const lv_font_t* f = L.title_font[title_fmt];
        if (f) check_apart("lone card vs title", lone, { 0, L.title_y[title_fmt], p.w, ink_h(f) });
    }
    const int above = lone.y - L.card[0].y;
    const int below = L.card[1].y + L.card[1].h - (lone.y + lone.h);
    if (above < 0 || below < 0 || abs(above - below) > 1) fail("lone card not centred on the cards", lone);
    const int left = lone.x - L.card[0].x;
    const int right = L.card[1].x + L.card[1].w - (lone.x + lone.w);
    if (left < 0 || right < 0 || abs(left - right) > 1) fail("lone card not centred across the cards", lone);

    // Inside a card.
    const int inner_w = L.card[0].w - 2 * L.pad_x, inner_h = L.card[0].h - 2 * L.pad_y;
    const int pill_w = 2 * L.pill_pad_x + 4;   // padding + PILL_GAP
    for (int i : { 0, 1, 3, 4 })   // session, weekly, period, Codex: "100%" beside the pill
        if (text_w(L.pct_font, "100%") + pill_w + text_w(L.pill_font, L.pills[i]) > inner_w)
            fail("percentage vs pill", card(i == 0 ? 0 : 1));
    if (text_w(L.ent_pct_font, "100") + 4 + text_w(L.reset_font, "%") + pill_w
        + text_w(L.pill_font, L.pills[2]) > inner_w)
        fail("spending vs pill", card(0));
    for (const char* s : RESET_TEXT_WIDEST)
        if (text_w(L.reset_font, s) > inner_w) fail(s, card(0));
    check_fable_label(card(1));
    check_fable_label(lone);
    check_resets_card();
    if (text_w(L.period_font, L.period_short ? PERIOD_TEXT_SHORT_WIDEST : PERIOD_TEXT_WIDEST) > inner_w)
        fail("period line", card(1));
    if (L.card[0].w >= 224 && L.period_short) fail("period line without its pace word", card(1));
    if (1 + 2 * L.pill_pad_y + ink_h(L.pill_font) > L.bar_y) fail("pill vs bar", card(0));
    if (ink_h(L.pct_font) > L.bar_y) fail("percentage vs bar", card(0));
    if (L.bar_y + L.bar_h > L.reset_y) fail("bar vs reset line", card(0));
    if (L.reset_y + ink_h(L.reset_font) > inner_h) fail("reset line vs card bottom", card(0));

    // Status line: every state word fits, under the cards, on the glass.
    if (L.status_w > p.w) fail("status line wider than the panel", { 0, 0, L.status_w, 0 });
    for (const char* s : STATUS_TEXT_REQUIRED) {
        if (text_w(L.status_font, s) > L.status_w) fail(s, status_box(s));
        check_on_glass("status line", status_box(s));
        check_apart("status line vs cards", status_box(s), card(1));
    }

    // Pairing hint: every state's lines on the glass for every kind of
    // button, apart, under the header and over the status line.
    const Box status = status_box(STATUS_TEXT_REQUIRED[0]);
    for (int state = 0; state < 6 * PAIR_HINT_COUNT; state++) {
        const PairText text = pair_text((PairHint)(state / 6), state % 3 != 0, state % 3 == 2, state % 6 >= 3);
        Box prev = { 0, 0, 0, 0 };
        for (int i = 0; i < 4; i++) {
            const char* s = i < 3 ? text.lines[i] : text.note;
            if (!*s) continue;
            const lv_font_t* f = L.pair_font[i];
            int w = text_w(f, s);
            int lines = 1;
            if (w > L.pair_w) {
                if (!L.pair_wrap) fail(s, { 0, L.pair_y + L.pair_line_y[i], w, 0 });
                lines = wrapped_lines(f, s, L.pair_w);
                w = L.pair_w;
            }
            const Box b = { (p.w - w) / 2, L.pair_y + L.pair_line_y[i], w, lines * line_h(f) };
            check_on_glass(s, b);
            check_apart("pairing line vs status line", b, status);
            check_apart("pairing line vs corner Clawd", b, logo_art());
            check_apart("pairing line vs battery", b, battery());
            if (i) check_apart("pairing lines", prev, b);
            prev = b;
        }
    }
}

static void test_every_panel_fits(void) {
    for (const Panel& p : PANELS) check_panel(p);
    for (const auto& p : diy::panels) {
        check_panel({"Custom", p.width, p.height, p.round});
        if (p.turns & 0b1010) check_panel({"Custom landscape", p.height, p.width, p.round});
    }
}

// On every kind of board, no two states of the pairing hint read the same.
static bool same_text(const PairText& a, const PairText& b) {
    for (int i = 0; i < 3; i++) if (strcmp(a.lines[i], b.lines[i]) != 0) return false;
    return strcmp(a.note, b.note) == 0;
}
static void test_pairing_hint_answers_a_hold(void) {
    for (int kind = 0; kind < 6; kind++) {         // touch, PWR, BOOT as PWR; then the same with pairing open
        const bool pwr = kind % 3 != 0, boot = kind % 3 == 2, open = kind >= 3;
        for (int a = 0; a < PAIR_HINT_COUNT; a++)
            for (int b = a + 1; b < PAIR_HINT_COUNT; b++)
                TEST_ASSERT_FALSE(same_text(pair_text((PairHint)a, pwr, boot, open), pair_text((PairHint)b, pwr, boot, open)));
    }
    // While pairing is open, letting go stops it.
    TEST_ASSERT_FALSE(same_text(pair_text(PAIR_HINT_RELEASE, true, false, false), pair_text(PAIR_HINT_RELEASE, true, false, true)));
}

// The boards on main keep the layout they were tuned with.
static void test_large_480x480(void) {
    L = layout_compute({ 480, 480, false });
    TEST_ASSERT_EQUAL_INT16(20, L.card[0].x);   TEST_ASSERT_EQUAL_INT16(440, L.card[0].w);
    TEST_ASSERT_EQUAL_INT16(100, L.card[0].y);  TEST_ASSERT_EQUAL_INT16(150, L.card[0].h);
    TEST_ASSERT_EQUAL_INT16(266, L.card[1].y);
    TEST_ASSERT_EQUAL_INT16(183, layout_lone_card_y(L));   // (100 + 416 - 150) / 2
    TEST_ASSERT_EQUAL_INT16(20, layout_lone_card_x(L));
    TEST_ASSERT_EQUAL_INT16(56, L.bar_y);       TEST_ASSERT_EQUAL_INT16(24, L.bar_h);
    TEST_ASSERT_EQUAL_INT16(94, L.reset_y);
    TEST_ASSERT_EQUAL_PTR(&font_styrene_48, L.pct_font);
    TEST_ASSERT_EQUAL_PTR(&font_styrene_28, L.period_font);
    TEST_ASSERT_EQUAL_PTR(&font_tiempos_56, L.title_font[0]);
    TEST_ASSERT_EQUAL_PTR(&font_tiempos_56, L.title_font[1]);
    TEST_ASSERT_EQUAL_INT16(30, L.title_y[0]);  TEST_ASSERT_EQUAL_INT16(256, L.title_cx);
    TEST_ASSERT_EQUAL_INT16(20, L.logo_x);      TEST_ASSERT_EQUAL_INT16(20, L.logo_y);
    TEST_ASSERT_EQUAL_INT16(412, L.batt_x);     TEST_ASSERT_EQUAL_INT16(30, L.batt_y);
    TEST_ASSERT_EQUAL_PTR(&font_mono_32, L.status_font);
    TEST_ASSERT_EQUAL_INT16(-15, L.status_y);   TEST_ASSERT_EQUAL_INT16(440, L.status_w);
    TEST_ASSERT_EQUAL_PTR(&font_styrene_48, L.pair_font[0]);
    TEST_ASSERT_EQUAL_INT16(100, L.pair_y);
    TEST_ASSERT_EQUAL_INT16(230, L.pair_line_y[3]);
    TEST_ASSERT_EQUAL_PTR(PILL_TEXT, L.pills);
    // Both fits under a day out; a 12-hour weekday line keeps only its time.
    TEST_ASSERT_EQUAL(RESET_TIME_BOTH, reset_shown(RESET_TIME_BOTH, 12, false));
    TEST_ASSERT_EQUAL(RESET_TIME_TIME, reset_shown(RESET_TIME_BOTH, 12, true));
    TEST_ASSERT_EQUAL(RESET_TIME_BOTH, reset_shown(RESET_TIME_BOTH, 24, true));
    // Fable's label fits beside the countdown on either form.
    TEST_ASSERT_EQUAL_INT16(14, L.fable_gap);
    TEST_ASSERT_TRUE(fable_beside(RESET_TIME_COUNTDOWN, 12, true));
    TEST_ASSERT_TRUE(fable_beside(RESET_TIME_COUNTDOWN, 12, false));
    // Not beside the longer clock line a day or more out: the strip alone.
    TEST_ASSERT_FALSE(fable_beside(RESET_TIME_TIME, 12, true));
}

static void test_compact_368x448(void) {
    L = layout_compute({ 368, 448, false });
    TEST_ASSERT_EQUAL_INT16(96, L.card[0].y);   TEST_ASSERT_EQUAL_INT16(130, L.card[0].h);
    TEST_ASSERT_EQUAL_INT16(238, L.card[1].y);  TEST_ASSERT_EQUAL_INT16(328, L.card[0].w);
    TEST_ASSERT_EQUAL_INT16(48, L.bar_y);       TEST_ASSERT_EQUAL_INT16(78, L.reset_y);
    TEST_ASSERT_EQUAL_PTR(&font_styrene_48, L.pct_font);
    TEST_ASSERT_EQUAL_PTR(&font_tiempos_56, L.title_font[0]);
    TEST_ASSERT_EQUAL_PTR(&font_tiempos_34, L.title_font[1]);   // 12-hour clock: one size down
    TEST_ASSERT_EQUAL_PTR(&font_styrene_20, L.period_font);     // period line: one size down
    TEST_ASSERT_EQUAL_PTR(&font_styrene_28, L.pair_font[0]);
    TEST_ASSERT_EQUAL_INT16(-15, L.status_y);
    // No room for Fable's label beside a 28 px countdown: the strip alone.
    TEST_ASSERT_FALSE(fable_beside(RESET_TIME_COUNTDOWN, 12, true));
}

// 320 wide is too narrow for the large rows: Styrene 32 numbers and
// Styrene 18 pills and reset lines, not the 240x240 design's type.
static void test_medium_320x480(void) {
    L = layout_compute({ 320, 480, false });
    TEST_ASSERT_EQUAL_INT16(8, L.card[0].x);    TEST_ASSERT_EQUAL_INT16(304, L.card[0].w);
    TEST_ASSERT_EQUAL_INT16(107, L.card[0].y);  TEST_ASSERT_EQUAL_INT16(133, L.card[0].h);
    TEST_ASSERT_EQUAL_INT16(263, L.card[1].y);
    TEST_ASSERT_EQUAL_INT16(49, L.bar_y);       TEST_ASSERT_EQUAL_INT16(79, L.reset_y);
    TEST_ASSERT_FALSE(L.small_icons);
    TEST_ASSERT_EQUAL_INT16(LAYOUT_BATT_W_MID, L.batt_w);
    TEST_ASSERT_EQUAL_INT16(276, L.batt_x);     TEST_ASSERT_EQUAL_INT16(7, L.batt_y);
    TEST_ASSERT_EQUAL_INT16(4, L.title_y[0]);   TEST_ASSERT_EQUAL_INT16(161, L.title_cx);
    TEST_ASSERT_EQUAL_PTR(&font_tiempos_44, L.title_font[0]);
    TEST_ASSERT_EQUAL_PTR(&font_tiempos_34, L.title_font[1]);   // 12-hour clock: one size down
    TEST_ASSERT_EQUAL_PTR(&font_styrene_32, L.pct_font);
    TEST_ASSERT_EQUAL_PTR(&font_tiempos_34, L.ent_pct_font);
    TEST_ASSERT_EQUAL_PTR(&font_styrene_18, L.pill_font);
    TEST_ASSERT_EQUAL_PTR(&font_styrene_18, L.reset_font);
    TEST_ASSERT_EQUAL_PTR(PILL_TEXT, L.pills);
    TEST_ASSERT_EQUAL_PTR(&font_mono_24, L.status_font);
    TEST_ASSERT_EQUAL_INT16(-15, L.status_y);
    // Room for every reset line: "Resets 4d 20h (Wed 10:00pm)" is the widest.
    for (int fmt : { 12, 24 })
        for (bool day : { false, true }) {
            TEST_ASSERT_EQUAL(RESET_TIME_TIME, reset_shown(RESET_TIME_TIME, fmt, day));
            TEST_ASSERT_EQUAL(RESET_TIME_BOTH, reset_shown(RESET_TIME_BOTH, fmt, day));
        }
}

static void test_large_410x502(void) {
    L = layout_compute({ 410, 502, false });
    TEST_ASSERT_EQUAL_INT16(100, L.card[0].y);  TEST_ASSERT_EQUAL_INT16(150, L.card[0].h);
    TEST_ASSERT_EQUAL_INT16(370, L.card[0].w);
    TEST_ASSERT_EQUAL_PTR(&font_styrene_48, L.pair_font[0]);
    TEST_ASSERT_EQUAL_PTR(&font_tiempos_34, L.title_font[1]);
    TEST_ASSERT_EQUAL_INT16(-15, L.status_y);
    // No room for Fable's label beside the countdown in the line's own font,
    // and no smaller one: the strip alone.
    TEST_ASSERT_FALSE(fable_beside(RESET_TIME_COUNTDOWN, 12, true));
}

static void test_small_240x240(void) {
    L = layout_compute({ 240, 240, false });
    TEST_ASSERT_EQUAL_INT16(8, L.card[0].x);    TEST_ASSERT_EQUAL_INT16(224, L.card[0].w);
    TEST_ASSERT_EQUAL_INT16(44, L.card[0].y);   TEST_ASSERT_EQUAL_INT16(74, L.card[0].h);
    TEST_ASSERT_EQUAL_INT16(124, L.card[1].y);
    TEST_ASSERT_EQUAL_INT16(30, L.bar_y);       TEST_ASSERT_EQUAL_INT16(12, L.bar_h);
    TEST_ASSERT_EQUAL_INT16(46, L.reset_y);
    TEST_ASSERT_TRUE(L.small_icons);
    TEST_ASSERT_EQUAL_PTR(&font_tiempos_34, L.title_font[0]);
    TEST_ASSERT_EQUAL_PTR(&font_styrene_24, L.title_font[1]);
    TEST_ASSERT_EQUAL_INT16(4, L.title_y[0]);   TEST_ASSERT_EQUAL_INT16(128, L.title_cx);
    TEST_ASSERT_EQUAL_INT16(208, L.batt_x);     TEST_ASSERT_EQUAL_INT16(10, L.batt_y);
    TEST_ASSERT_EQUAL_PTR(&font_mono_18, L.status_font);
    TEST_ASSERT_EQUAL_INT16(-10, L.status_y);
    TEST_ASSERT_EQUAL_PTR(&font_styrene_20, L.pair_font[0]);
    TEST_ASSERT_EQUAL_INT16(112, L.pair_line_y[3]);
    TEST_ASSERT_EQUAL_PTR(&font_styrene_14, L.period_font);
}

// Too short to stack: the cards sit side by side, and a lone card centres
// on the space both take.
static void test_row_320x172(void) {
    L = layout_compute({ 320, 172, false });
    TEST_ASSERT_EQUAL_INT16(L.card[0].y, L.card[1].y);
    TEST_ASSERT_EQUAL_INT16(L.card[0].w, L.card[1].w);
    TEST_ASSERT_GREATER_THAN_INT16(L.card[0].x + L.card[0].w, L.card[1].x);
    TEST_ASSERT_EQUAL_INT16((320 - L.card[0].w) / 2, layout_lone_card_x(L));
    TEST_ASSERT_EQUAL_INT16(L.card[0].y, layout_lone_card_y(L));
    TEST_ASSERT_EQUAL_PTR(&font_styrene_24, L.pct_font);
    TEST_ASSERT_EQUAL_PTR(&font_tiempos_34, L.ent_pct_font);   // the serif, as on SMALL
    TEST_ASSERT_EQUAL_PTR(PILL_TEXT, L.pills);
    // A half-width card has no room for the pace word, even in the smallest
    // type: the period line is "Resets May 30" and the bar's colour shows
    // the pace.
    TEST_ASSERT_TRUE(L.period_short);
    TEST_ASSERT_EQUAL_PTR(&font_styrene_12, L.period_font);
}

// Kerned, per-glyph-rounded widths, as lv_font_get_glyph_width sums them.
// The Codex Resets card in card[1]: the header row (title, count pill with
// its ticket), then the chip grid, all inside the card's padding; each chip
// holds its widest text; the empty and undated lines fit the first row.
static void check_resets_card(void) {
    static const int ticket_w[] = { 28, 14, 11 }, ticket_h[] = { 20, 10, 8 };
    const int inner_w = L.card[1].w - 2 * L.pad_x, inner_h = L.card[1].h - 2 * L.pad_y;
    const Box c = card(1);
    if (!L.resets_title || !L.resets_font || L.resets_cols < 1 || L.resets_rows < 1) fail("resets card unset", c);
    const int t = L.resets_ticket;
    if (ticket_h[t] > ink_h(L.pill_font)) fail("ticket taller than the pill text", c);
    const int pill_w = 2 * L.pill_pad_x + ticket_w[t] + L.resets_icon_gap + text_w(L.pill_font, RESETS_COUNT_WIDEST);
    if (text_w(L.pill_font, L.resets_title) + L.resets_gap + pill_w > inner_w) fail("resets title vs pill", c);
    const int pill_h = line_h(L.pill_font) + 2 * L.pill_pad_y;
    if (L.resets_chips_y < 1 + pill_h) fail("chips vs header", c);
    const int grid_h = L.resets_rows * L.resets_chip_h + (L.resets_rows - 1) * L.resets_gap;
    if (L.resets_chips_y + grid_h > inner_h) fail("chips vs card bottom", c);
    const int cell_w = (inner_w - (L.resets_cols - 1) * L.resets_gap) / L.resets_cols;
    for (const char* s : RESETS_CHIP_WIDEST)
        if (text_w(L.resets_font, s) > cell_w) fail(s, c);
    if (ink_h(L.resets_font) > L.resets_chip_h) fail("chip text vs chip", c);
    const int last = sizeof(RESETS_EMPTY) / sizeof(RESETS_EMPTY[0]) - 1;
    if (text_w(L.resets_font, RESETS_EMPTY[last]) > inner_w) fail("no resets line", c);
    if (text_w(L.resets_font, RESETS_UNDATED[last]) > inner_w) fail("undated line", c);
}

static void test_text_width(void) {
    TEST_ASSERT_EQUAL_INT32(371, layout_text_width(&font_styrene_28, "for 3 seconds, then release"));
    TEST_ASSERT_EQUAL_INT32(0, layout_text_width(&font_styrene_28, ""));
}

static void print_layouts(void) {
    for (const Panel& p : PANELS) {
        L = layout_compute({ p.w, p.h, p.round });
        char msg[200];
        snprintf(msg, sizeof(msg), "%-22s %3dx%-3d cards x%d y%d/%d %dx%d  status y%d w%d  title %s  pills %s",
                 p.name, p.w, p.h, L.card[0].x, L.card[0].y, L.card[1].y, L.card[0].w, L.card[0].h,
                 L.status_y, L.status_w, L.title_font[0] ? "yes" : "hidden", L.pills[0]);
        TEST_MESSAGE(msg);
        snprintf(msg, sizeof(msg), "%-22s resets: title \"%s\" ticket %d, chips %dx%d in a %dpx-line font, %d tall, gap %d, y %d",
                 p.name, L.resets_title, L.resets_ticket, L.resets_cols, L.resets_rows,
                 L.resets_font->line_height, L.resets_chip_h, L.resets_gap, L.resets_chips_y);
        TEST_MESSAGE(msg);
        {
            // Whether the Fable label fits, per reset mode on a 12-hour clock,
            // a day or more out / under a day.
            char forms[3][2][8];
            for (int m = 0; m < 3; m++)
                for (int day = 0; day < 2; day++)
                    snprintf(forms[m][1 - day], 8, "%s", fable_beside((ResetTimeMode)m, 12, day) ? "yes" : "no");
            snprintf(msg, sizeof(msg), "%-22s Fable label (day/<1d): countdown %s/%s, time %s/%s, both %s/%s",
                     p.name, forms[0][0], forms[0][1], forms[1][0], forms[1][1], forms[2][0], forms[2][1]);
            TEST_MESSAGE(msg);
        }
        for (int fmt : { 12, 24 }) {
            snprintf(msg, sizeof(msg), "%-22s reset time %d h (under a day / days): clock %s/%s, both %s/%s",
                     p.name, fmt, mode_name(reset_shown(RESET_TIME_TIME, fmt, false)),
                     mode_name(reset_shown(RESET_TIME_TIME, fmt, true)),
                     mode_name(reset_shown(RESET_TIME_BOTH, fmt, false)),
                     mode_name(reset_shown(RESET_TIME_BOTH, fmt, true)));
            TEST_MESSAGE(msg);
        }
    }
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_every_panel_fits);
    RUN_TEST(test_pairing_hint_answers_a_hold);
    RUN_TEST(test_large_480x480);
    RUN_TEST(test_compact_368x448);
    RUN_TEST(test_medium_320x480);
    RUN_TEST(test_large_410x502);
    RUN_TEST(test_small_240x240);
    RUN_TEST(test_row_320x172);
    RUN_TEST(test_text_width);
    RUN_TEST(print_layouts);
    return UNITY_END();
}
