#include "layout.h"
#include "ui_text.h"
#include <math.h>
#include <stdio.h>

LV_FONT_DECLARE(font_tiempos_56);
LV_FONT_DECLARE(font_tiempos_44);   // the clock's glyphs only: digits, ':', space, "AM", "PM", "Usage"
LV_FONT_DECLARE(font_tiempos_34);
LV_FONT_DECLARE(font_styrene_48);
LV_FONT_DECLARE(font_styrene_32);   // digits, "%", "-", "s" and space only: the percentage (ota_ui's "24 s")
LV_FONT_DECLARE(font_styrene_28);
LV_FONT_DECLARE(font_styrene_24);
LV_FONT_DECLARE(font_styrene_20);
LV_FONT_DECLARE(font_styrene_18);
LV_FONT_DECLARE(font_styrene_16);
LV_FONT_DECLARE(font_styrene_14);
LV_FONT_DECLARE(font_styrene_12);
LV_FONT_DECLARE(font_mono_32);
LV_FONT_DECLARE(font_mono_24);
LV_FONT_DECLARE(font_mono_18);

// ─── Text metrics ────────────────────────────────────────────────────────────

static uint32_t next_codepoint(const char** p) {
    const uint8_t* s = (const uint8_t*)*p;
    uint32_t cp;
    int n;
    if (s[0] == 0)               return 0;
    if (s[0] < 0x80)             { cp = s[0];        n = 1; }
    else if ((s[0] >> 5) == 0x6) { cp = s[0] & 0x1F; n = 2; }
    else if ((s[0] >> 4) == 0xE) { cp = s[0] & 0x0F; n = 3; }
    else                         { cp = s[0] & 0x07; n = 4; }
    for (int i = 1; i < n; i++) {
        if ((s[i] & 0xC0) != 0x80) { *p += i; return 0xFFFD; }
        cp = (cp << 6) | (s[i] & 0x3F);
    }
    *p += n;
    return cp;
}

int32_t layout_text_width(const lv_font_t* font, const char* text) {
    int32_t w = 0;
    uint32_t cp = next_codepoint(&text);
    while (cp) {
        const uint32_t next = next_codepoint(&text);
        w += lv_font_get_glyph_width(font, cp, next);
        cp = next;
    }
    return w;
}

static int16_t line_h(const lv_font_t* f) { return (int16_t)lv_font_get_line_height(f); }

static int16_t widest(const lv_font_t* f, const char* const* texts, int n) {
    int32_t w = 0;
    for (int i = 0; i < n; i++) {
        const int32_t t = layout_text_width(f, texts[i]);
        if (t > w) w = t;
    }
    return (int16_t)w;
}

// Widest the clock can draw in one format: the widest hour part plus the
// widest minutes (the ':' between them doesn't kern with the digits).
static int16_t widest_clock(const lv_font_t* f, bool h12) {
    char buf[8];
    int32_t hw = 0, mw = 0;
    for (int h = h12 ? 1 : 0; h < (h12 ? 13 : 24); h++) {
        snprintf(buf, sizeof(buf), h12 ? "%d:" : "%02d:", h);
        const int32_t w = layout_text_width(f, buf);
        if (w > hw) hw = w;
    }
    for (int m = 0; m < 60; m++) {
        snprintf(buf, sizeof(buf), "%02d", m);
        const int32_t w = layout_text_width(f, buf);
        if (w > mw) mw = w;
    }
    int32_t w = hw + mw;
    if (h12) {
        const int32_t am = layout_text_width(f, " AM"), pm = layout_text_width(f, " PM");
        w += am > pm ? am : pm;
    } else {
        const int32_t usage = layout_text_width(f, "Usage");
        if (usage > w) w = usage;
    }
    return (int16_t)w;
}

// ─── The tuned designs ───────────────────────────────────────────────────────

// Fonts a title steps down through, largest first.
static const lv_font_t* const TITLE_FONTS[] = {
    &font_tiempos_56, &font_tiempos_34, &font_styrene_24, &font_styrene_16, &font_styrene_14,
};
#define TITLE_FONT_COUNT (int)(sizeof(TITLE_FONTS) / sizeof(TITLE_FONTS[0]))

// Text sizes the pairing hint and the period line step down through.
static const lv_font_t* const TEXT_FONTS[] = {
    &font_styrene_48, &font_styrene_28, &font_styrene_20, &font_styrene_14, &font_styrene_12,
};
#define TEXT_FONT_COUNT (int)(sizeof(TEXT_FONTS) / sizeof(TEXT_FONTS[0]))

// The header and the status line: what sits against the panel's edges.
struct Chrome {
    int16_t margin;                // header inset from the side edges
    int16_t logo_y, title_y, batt_y;
    int16_t title_nudge;           // title right of centre, balancing the logo
    bool    small_icons;           // the 40 px corner Clawd (else 80)
    int16_t batt;                  // battery icon size: LAYOUT_BATT_W, _MID or _SMALL
    int8_t  title_font;            // first TITLE_FONTS entry tried
    const lv_font_t* title_first;  // tried before it, when set
    const lv_font_t* host_font;    // the followed computer's number
    const lv_font_t* status_font;
    int16_t status_inset;          // status line's distance from the bottom
    int16_t band_min, band_max;    // space between the cards and the status line
};

static const Chrome CHROME_LARGE = {
    .margin = 20, .logo_y = 20, .title_y = 30, .batt_y = 30, .title_nudge = 16,
    .small_icons = false, .batt = LAYOUT_BATT_W, .title_font = 0,
    .host_font = &font_styrene_16,
    .status_font = &font_mono_32, .status_inset = 15, .band_min = 12, .band_max = 48,
};
static const Chrome CHROME_SMALL = {
    .margin = 8, .logo_y = 2, .title_y = 4, .batt_y = 10, .title_nudge = 8,
    .small_icons = true, .batt = LAYOUT_BATT_W_SMALL, .title_font = 1,
    .host_font = &font_styrene_12,
    .status_font = &font_mono_18, .status_inset = 10, .band_min = 6, .band_max = 24,
};
// The large Clawd over the medium cards; the clock (Tiempos 44), the battery
// (36 px) and the status line (mono 24) between the large and small headers'.
// The clock and battery sit against the top edge, as in the small header, the
// battery centred on the clock's digits; the clock centred on the panel, 1 px
// right so the 12-hour clock's widest time fits in Tiempos 34 (154 px).
static const Chrome CHROME_MEDIUM = {
    .margin = 8, .logo_y = 20, .title_y = 4, .batt_y = 7, .title_nudge = 1,
    .small_icons = false, .batt = LAYOUT_BATT_W_MID, .title_font = 1,
    .title_first = &font_tiempos_44,
    .host_font = &font_styrene_16,
    .status_font = &font_mono_24, .status_inset = 15, .band_min = 12, .band_max = 16,
};

// The largest title font this chrome tries.
static const lv_font_t* first_title(const Chrome& c) {
    return c.title_first ? c.title_first : TITLE_FONTS[c.title_font];
}

// The cards: type, padding and vertical rhythm.
struct Design {
    const Chrome* chrome;
    int16_t top;                   // first card's top edge, under this chrome
    int16_t margin;                // card inset from the side edges
    int16_t card_h, gap;
    int16_t bar_y, bar_h, reset_y; // inside the card padding
    int16_t pad_x, pad_y, pill_pad_x, pill_pad_y;
    const lv_font_t *pct, *ent_pct, *pill, *reset, *pace;
    int16_t pair_y[4];             // pairing lines' tops, from the first card's top
    bool    row;                   // the cards side by side, sharing the width
};

// 480x480 (AMOLED-2.16).
static const Design LARGE = {
    .chrome = &CHROME_LARGE, .top = 100, .margin = 20, .card_h = 150, .gap = 16,
    .bar_y = 56, .bar_h = 24, .reset_y = 94,
    .pad_x = 16, .pad_y = 12, .pill_pad_x = 18, .pill_pad_y = 6,
    .pct = &font_styrene_48, .ent_pct = &font_tiempos_56, .pill = &font_styrene_28,
    .reset = &font_styrene_28, .pace = &font_styrene_16,
    .pair_y = { 40, 120, 160, 230 },
};
// 368x448 (AMOLED-1.8): the large type on shorter cards. They start just
// low enough for the corner Clawd's jump to clear the top edge from a seat
// that still sits above the first card.
static const Design COMPACT = {
    .chrome = &CHROME_LARGE, .top = 96, .margin = 20, .card_h = 130, .gap = 12,
    .bar_y = 48, .bar_h = 24, .reset_y = 78,
    .pad_x = 16, .pad_y = 12, .pill_pad_x = 18, .pill_pad_y = 6,
    .pct = &font_styrene_48, .ent_pct = &font_tiempos_56, .pill = &font_styrene_28,
    .reset = &font_styrene_28, .pace = &font_styrene_16,
    .pair_y = { 40, 120, 160, 230 },
};
// 320x480 (LCD-3.5-C): too narrow for the large rows, tall enough not to
// need the small type. Numbers in Styrene 32 (digits, "%" and "s"), pills and reset
// line in Styrene 18, between the small and large designs.
static const Design MEDIUM = {
    .chrome = &CHROME_MEDIUM, .top = 96, .margin = 8, .card_h = 110, .gap = 12,
    .bar_y = 42, .bar_h = 14, .reset_y = 64,
    .pad_x = 14, .pad_y = 12, .pill_pad_x = 12, .pill_pad_y = 4,
    .pct = &font_styrene_32, .ent_pct = &font_tiempos_34, .pill = &font_styrene_18,
    .reset = &font_styrene_18, .pace = &font_styrene_14,
    .pair_y = { 36, 108, 144, 206 },   // the large designs' scaled to 110 px cards
};
// 240x240 (LCD-1.54): type two steps down, cards about half as tall.
static const Design SMALL = {
    .chrome = &CHROME_SMALL, .top = 44, .margin = 8, .card_h = 74, .gap = 6,
    .bar_y = 30, .bar_h = 12, .reset_y = 46,
    .pad_x = 10, .pad_y = 6, .pill_pad_x = 8, .pill_pad_y = 2,
    .pct = &font_styrene_24, .ent_pct = &font_tiempos_34, .pill = &font_styrene_14,
    .reset = &font_styrene_14, .pace = &font_styrene_12,
    .pair_y = { 12, 56, 80, 112 },
};

// A landscape strip (320x172, LCD-1.47): the small design's chrome with the
// cards side by side, for a panel too short to stack them.
static const Design ROW = {
    .chrome = &CHROME_SMALL, .top = 44, .margin = 6, .card_h = 92, .gap = 6,
    .bar_y = 40, .bar_h = 12, .reset_y = 54,
    .pad_x = 6, .pad_y = 6, .pill_pad_x = 4, .pill_pad_y = 2,
    .pct = &font_styrene_24, .ent_pct = &font_tiempos_34, .pill = &font_styrene_12,
    .reset = &font_styrene_12, .pace = &font_styrene_12,
    .pair_y = { 0, 32, 56, 82 },
    .row = true,
};

// Largest first; ROW only on a panel wider than it is tall.
static const Design* const DESIGNS[] = { &LARGE, &COMPACT, &MEDIUM, &SMALL, &ROW };

#define TITLE_GAP   4   // title keeps this far from the logo and the battery
#define PILL_GAP    4   // the percentage keeps this far from its pill
#define ROUND_INSET 6   // content keeps this far inside a round panel's edge

// ─── Pieces ──────────────────────────────────────────────────────────────────

static int16_t logo_slot(const Layout& L) { return L.small_icons ? LAYOUT_LOGO_SLOT_SMALL : LAYOUT_LOGO_SLOT; }
static int16_t logo_w(const Layout& L)    { return L.small_icons ? LAYOUT_LOGO_W_SMALL : LAYOUT_LOGO_W; }
static int16_t batt_w(const Layout& L)    { return L.batt_w; }

static int16_t stack_bottom(const Layout& L) { return L.card[1].y + L.card[1].h; }
static int16_t status_top(const Layout& L) {
    return L.h + L.status_y - line_h(L.status_font);
}

// Header row: logo against `left`, battery against `right`, rows `dy`
// below the chrome's own.
static void place_header(Layout& L, const Chrome& c, int16_t left, int16_t right, int16_t dy) {
    L.small_icons = c.small_icons;
    L.batt_w = c.batt;
    L.logo_x = left;
    L.logo_y = c.logo_y + dy;
    L.batt_x = right - batt_w(L);
    L.batt_y = c.batt_y + dy;
    L.status_font = c.status_font;
}

// The two cards across `w` from `x`, the first at `top`: stacked, or side by
// side for a row design.
static void place_cards(Layout& L, const Design& d, int16_t x, int16_t w, int16_t top) {
    if (d.row) {
        const int16_t card_w = (w - d.gap) / 2;
        L.card[0] = { x, top, card_w, d.card_h };
        L.card[1] = { (int16_t)(x + card_w + d.gap), top, card_w, d.card_h };
    } else {
        L.card[0] = { x, top, w, d.card_h };
        L.card[1] = { x, (int16_t)(top + d.card_h + d.gap), w, d.card_h };
    }
    L.pad_x = d.pad_x;           L.pad_y = d.pad_y;
    L.bar_y = d.bar_y;           L.bar_h = d.bar_h;
    L.reset_y = d.reset_y;
    L.pill_pad_x = d.pill_pad_x; L.pill_pad_y = d.pill_pad_y;
    L.pct_font = d.pct;          L.ent_pct_font = d.ent_pct;
    L.pill_font = d.pill;        L.reset_font = d.reset;
    L.pace_font = d.pace;
    L.pills = PILL_TEXT;
}

// Both cards' rows fit: the percentage beside its pill (the spend-capped
// account's number and "%" beside "Spending"), and the widest reset line.
static bool cards_fit(const Layout& L) {
    const int16_t inner = L.card[0].w - 2 * L.pad_x;
    const int16_t pill = PILL_GAP + 2 * L.pill_pad_x;
    const char* const usage_pills[] = { L.pills[0], L.pills[1], L.pills[3] };
    const int16_t usage = layout_text_width(L.pct_font, "100%") + pill + widest(L.pill_font, usage_pills, 3);
    const int16_t spend = layout_text_width(L.ent_pct_font, "100") + 4
                        + layout_text_width(L.reset_font, "%") + pill
                        + layout_text_width(L.pill_font, L.pills[2]);
    const int n = sizeof(RESET_TEXT_WIDEST) / sizeof(RESET_TEXT_WIDEST[0]);
    return usage <= inner && spend <= inner && widest(L.reset_font, RESET_TEXT_WIDEST, n) <= inner;
}

// Title fonts: per clock format, the largest that fits between the logo
// and the battery around title_cx, centred on the chrome's title line.
static void fit_title(Layout& L, const Chrome& c) {
    const int16_t top = L.logo_y + c.title_y - c.logo_y;
    const int16_t mid = 2 * top + line_h(first_title(c));
    const int16_t left = L.title_cx - (L.logo_x + logo_w(L));
    const int16_t right = L.batt_x - L.title_cx;
    const int16_t room = 2 * ((left < right ? left : right) - TITLE_GAP);
    for (int fmt = 0; fmt < 2; fmt++) {
        L.title_font[fmt] = nullptr;
        if (c.title_first && widest_clock(c.title_first, fmt == 1) <= room) {
            L.title_font[fmt] = c.title_first;
        } else for (int i = c.title_font; i < TITLE_FONT_COUNT; i++) {
            if (widest_clock(TITLE_FONTS[i], fmt == 1) <= room) {
                L.title_font[fmt] = TITLE_FONTS[i];
                break;
            }
        }
        L.title_y[fmt] = L.title_font[fmt] ? (mid - line_h(L.title_font[fmt])) / 2 : top;
    }
}

// The followed computer's number in its ring, left of the battery and centred
// on it. The title is fitted again for the room that leaves.
static void fit_host(Layout& L, const Chrome& c) {
    L.host_font = c.host_font;
    L.host_border = c.small_icons ? 1 : 2;
    L.host_w = line_h(L.host_font) + 2 * L.host_border;
    L.host_x = L.batt_x - 2 * L.host_border - L.host_w;
    L.host_y = L.batt_y + (batt_w(L) - L.host_w) / 2;
    Layout beside = L;
    beside.batt_x = L.host_x;
    fit_title(beside, c);
    for (int fmt = 0; fmt < 2; fmt++) {
        L.host_title_font[fmt] = beside.title_font[fmt];
        L.host_title_y[fmt] = beside.title_y[fmt];
    }
}

// Lines `text` wraps to at width `w`, breaking at spaces like LVGL.
static int wrapped_lines(const lv_font_t* f, const char* text, int16_t w) {
    if (layout_text_width(f, text) <= w) return 1;
    char line[64] = "", word[32];
    int lines = 1;
    for (const char* p = text; *p;) {
        int n = 0;
        while (*p == ' ') p++;
        while (*p && *p != ' ' && n < (int)sizeof(word) - 1) word[n++] = *p++;
        word[n] = 0;
        if (!n) break;
        char next[64];
        snprintf(next, sizeof(next), line[0] ? "%s %s" : "%s%s", line, word);
        if (line[0] && layout_text_width(f, next) > w) {
            lines++;
            snprintf(line, sizeof(line), "%s", word);
        } else {
            snprintf(line, sizeof(line), "%s", next);
        }
    }
    return lines;
}

// Pairing hint: the heading in TEXT_FONTS[t], the steps one size down, the
// note two (or the smallest), for the largest t whose widest step fits
// pair_w (else the smallest t, wrapping). The lines sit at the design's
// offsets below the first card's top, lower where a wrapped line above
// needs the room.
static void fit_pairing(Layout& L, const Design& d) {
    static const char* const* const SETS[] = { PAIR_TEXT_PWR, PAIR_TEXT_BOOT, PAIR_TEXT_TOUCH, PAIR_TEXT_RELEASE,
                                               PAIR_TEXT_RELEASE_STOP, PAIR_TEXT_READY, PAIR_TEXT_FULL };
    static const char* const NOTES[] = { PAIR_NOTE_HOLDING, PAIR_NOTE_EARLY, PAIR_NOTE_LATE };
    int t = 0;
    for (; t + 2 < TEXT_FONT_COUNT; t++) {
        int16_t w = 0;
        for (const char* const* s : SETS) {
            const int16_t sw = widest(TEXT_FONTS[t + 1], s + 1, 2);
            if (sw > w) w = sw;
        }
        if (w <= L.pair_w) break;
    }
    L.pair_font[0] = TEXT_FONTS[t];
    L.pair_font[1] = L.pair_font[2] = TEXT_FONTS[t + 1];
    L.pair_font[3] = TEXT_FONTS[t + 2 < TEXT_FONT_COUNT ? t + 2 : TEXT_FONT_COUNT - 1];
    L.pair_y = L.card[0].y;
    L.pair_wrap = false;
    int16_t shift = 0, bottom = 0;
    for (int i = 0; i < 4; i++) {
        int lines = 1;
        const auto fit = [&](const char* s) {
            const int n = wrapped_lines(L.pair_font[i], s, L.pair_w);
            if (n > lines) lines = n;
        };
        if (i < 3) for (const char* const* s : SETS) fit(s[i]);
        else       for (const char* s : NOTES) fit(s);
        if (lines > 1) L.pair_wrap = true;
        int16_t y = d.pair_y[i] + shift;
        if (y < bottom) { shift += bottom - y; y = bottom; }
        L.pair_line_y[i] = y;
        bottom = y + lines * line_h(L.pair_font[i]);
    }
}

// The spend-capped account's period line steps down from the reset font
// until it fits the card; where none fits, it drops the pace word (the bar
// and the date's colour still show the pace).
static void fit_period(Layout& L) {
    const int16_t inner = L.card[0].w - 2 * L.pad_x;
    L.period_short = false;
    for (const lv_font_t* f : TEXT_FONTS) {
        if (line_h(f) > line_h(L.reset_font)) continue;
        L.period_font = f;
        if (layout_text_width(f, PERIOD_TEXT_WIDEST) <= inner) return;
    }
    L.period_short = true;
    L.period_font = L.reset_font;
}

// ─── Rectangular panels: top-down ────────────────────────────────────────────

static void fit_height(Layout& L, const Chrome& c);

// The design as tuned: header at the top, cards from d.top, the status line
// at the bottom. False when the cards, the title or the status line don't
// fit this panel. A row design is the strip's only one, so it is fitted to
// the panel's height first.
static bool place_flow(Layout& L, const Design& d, const Chrome** chrome) {
    const Chrome& c = *(*chrome = d.chrome);
    place_header(L, c, c.margin, L.w - c.margin, 0);
    L.title_cx = L.w / 2 + c.title_nudge;
    L.status_y = -c.status_inset;
    L.status_w = L.w - 2 * d.margin;
    L.pair_w = L.w - d.margin;     // free text keeps half a margin off the edges
    place_cards(L, d, d.margin, L.w - 2 * d.margin, d.top);
    if (d.row) fit_height(L, c);
    fit_title(L, c);
    // A chrome with its own clock size takes the panel only where that size
    // fits: a narrower one keeps the smaller design's header.
    const bool title_ok = c.title_first ? L.title_font[0] == c.title_first : L.title_font[0] != nullptr;
    return cards_fit(L) && title_ok && status_top(L) - stack_bottom(L) >= c.band_min;
}

// Narrow panels give up decoration before information: short pill labels,
// then tighter spacing, then smaller pill and reset type, then smaller
// numbers.
static void fit_narrow(Layout& L) {
    if (cards_fit(L)) return;
    L.pills = PILL_TEXT_SHORT;
    if (cards_fit(L)) return;
    const int16_t m = 6;
    L.logo_x = m;
    L.batt_x = L.w - m - batt_w(L);
    for (LayoutRect& r : L.card) { r.x = m; r.w = L.w - 2 * m; }
    L.status_w = L.w - 2;          // the status line runs almost to the edges
    L.pair_w = L.w - m;
    L.pad_x = 6;
    L.pill_pad_x = 6;
    if (cards_fit(L)) return;
    L.pill_font = &font_styrene_12;
    L.reset_font = &font_styrene_12;
    if (cards_fit(L)) return;
    L.pct_font = &font_styrene_20;
    L.ent_pct_font = &font_styrene_20;
}

static bool side_by_side(const Layout& L) { return L.card[1].y == L.card[0].y; }

// Space between stacked cards; side by side, their gap is horizontal and
// height has none to give.
static int16_t card_gap(const Layout& L) {
    return side_by_side(L) ? 0 : L.card[1].y - (L.card[0].y + L.card[0].h);
}

// Both cards `dy` lower and `grow` taller; stacked, the gap between them
// changes by `gap_add`.
static void move_cards(Layout& L, int16_t dy, int16_t grow, int16_t gap_add) {
    const bool row = side_by_side(L);
    const int16_t gap = card_gap(L) + gap_add;
    L.card[0].y += dy;
    L.card[0].h += grow;
    L.card[1].h += grow;
    L.card[1].y = row ? L.card[0].y : L.card[0].y + L.card[0].h + gap;
}

// Height the design wasn't tuned for. A tall panel shares its spare height
// beyond band_max out (stacked: a quarter to each card, an eighth each to
// the gap and above the cards; side by side: half to the cards, a quarter
// above them; the rest stays under them), so there's no empty band. One too
// short squeezes, in turn: the status line's inset down to 4 px, each card
// up to 10 px shorter (a slimmer bar, the reset line higher), the gap down
// to 4 px, the cards up to the header.
static void fit_height(Layout& L, const Chrome& c) {
    const bool row = side_by_side(L);
    const int16_t band = status_top(L) - stack_bottom(L);
    if (band > c.band_max) {
        const int16_t spare = band - c.band_max;
        const int16_t grow = row ? spare / 2 : spare / 4;
        move_cards(L, row ? spare / 4 : spare / 8, grow, spare / 8);
        L.bar_y += grow / 3;
        L.reset_y += 2 * grow / 3;
        return;
    }
    int16_t need = c.band_min - band;
    if (need <= 0) return;
    auto take = [&need](int16_t room) -> int16_t {
        const int16_t t = room < need ? (room > 0 ? room : 0) : need;
        need -= t;
        return t;
    };
    L.status_y += take(-L.status_y - 4);
    const int16_t shrink = row ? take(10) : take(20) / 2;
    move_cards(L, 0, -shrink, 0);
    L.bar_y -= shrink / 5;
    L.bar_h -= shrink / 5;
    L.reset_y -= 3 * shrink / 5;
    move_cards(L, 0, 0, -take(card_gap(L) - 4));
    move_cards(L, -take(L.card[0].y - (L.logo_y + logo_slot(L))), 0, 0);
}

// ─── Round panels: centred ───────────────────────────────────────────────────

// Half the glass's width across rows y0..y1 of a circle of radius r centred
// at (cx, cy): the chord at the row farthest from the centre.
static int16_t chord_half(float cy, float r, int16_t y0, int16_t y1) {
    const float a = fabsf(y0 + 0.5f - cy), b = fabsf(y1 - 0.5f - cy);
    const float dy = a > b ? a : b;
    return dy >= r ? 0 : (int16_t)sqrtf(r * r - dy * dy);
}

// The cards centred on the circle, as wide as the glass allows at their
// corners, the header right above them and the status line right under
// them. False when the design can't fit this circle.
static bool place_round_with(Layout& L, const Design& d, const Chrome& c) {
    const float cx = L.w / 2.0f, cy = L.h / 2.0f;
    const float r = (L.w < L.h ? L.w : L.h) / 2.0f;
    const int16_t stack_h = 2 * d.card_h + d.gap;
    const int16_t top = (int16_t)(cy - stack_h / 2.0f + 0.5f);
    const int16_t card_half = chord_half(cy, r, top, top + stack_h) - ROUND_INSET;
    place_cards(L, d, (int16_t)(cx - card_half), 2 * card_half, top);

    // Header: right above the cards, logo and battery against the glass
    // across the slot's rows; it must fit the title between them.
    L.small_icons = c.small_icons;
    const int16_t slot = logo_slot(L);
    const int16_t y = top - slot - 2;
    const int16_t half = y < 0 ? 0 : chord_half(cy, r, y, y + slot) - ROUND_INSET;
    place_header(L, c, (int16_t)(cx - half), (int16_t)(cx + half), y - c.logo_y);
    L.title_cx = (L.logo_x + logo_w(L) + L.batt_x) / 2;
    const int16_t room = L.batt_x - (L.logo_x + logo_w(L)) - 2 * TITLE_GAP;

    // Status line just under the cards, as wide as the chord at its bottom.
    const int16_t s_top = stack_bottom(L) + c.band_min;
    const int16_t s_bottom = s_top + line_h(c.status_font);
    L.status_y = s_bottom - L.h;
    L.status_w = 2 * (chord_half(cy, r, s_top, s_bottom) - ROUND_INSET);
    L.pair_w = L.card[0].w;

    const int n = sizeof(STATUS_TEXT_REQUIRED) / sizeof(STATUS_TEXT_REQUIRED[0]);
    return y >= 0 && room >= widest_clock(TITLE_FONTS[c.title_font], false) && cards_fit(L)
        && widest(c.status_font, STATUS_TEXT_REQUIRED, n) <= L.status_w;
}

// The design's own chrome, else the small one: the circle's top and bottom
// are narrow, the cards keep their type either way.
static bool place_round(Layout& L, const Design& d, const Chrome** chrome) {
    *chrome = d.chrome;
    if (place_round_with(L, d, *d.chrome)) return true;
    if (d.chrome == &CHROME_SMALL) return false;
    *chrome = &CHROME_SMALL;
    return place_round_with(L, d, CHROME_SMALL);
}

// ─── Entry point ─────────────────────────────────────────────────────────────

// ─── Codex Resets card ───────────────────────────────────────────────────────

// Height of a Styrene font's capitals (its 'H' glyph box in font_*.c),
// which the ticket art and the chips size by.
static int16_t cap_h(const lv_font_t* f) {
    if (f == &font_styrene_28) return 20;
    if (f == &font_styrene_24) return 17;
    if (f == &font_styrene_20) return 14;
    if (f == &font_styrene_18) return 13;
    if (f == &font_styrene_16) return 11;
    if (f == &font_styrene_14) return 10;
    return 8;   // Styrene 12
}

// The ticket art (icons.h) per cap height: 20, 10 and 8 px tall.
static const int16_t TICKET_H[] = { 20, 10, 8 };
static const int16_t TICKET_W[] = { 28, 14, 11 };

// Chip fonts, largest first: the card's own reset-line font and those under it.
static const lv_font_t* const CHIP_FONTS[] = {
    &font_styrene_24, &font_styrene_20, &font_styrene_16, &font_styrene_14, &font_styrene_12,
};

// The Resets card in card[1]: a header row like the first card's value row
// (the title, the count pill with a ticket the pill text's cap height), then
// chips 'gap' under it: a cols x rows grid of equal cells, as many cells and
// as large a date as the card holds. The date stays at the reset line's size
// or one step under it before the grid gives up columns, then rows.
static void fit_resets(Layout& L) {
    const int16_t inner_w = L.card[1].w - 2 * L.pad_x;
    const int16_t inner_h = L.card[1].h - 2 * L.pad_y;
    const int16_t pill_cap = cap_h(L.pill_font);
    int t = 0;
    while (t < 2 && TICKET_H[t] > pill_cap) t++;
    L.resets_ticket = (int8_t)t;
    L.resets_icon_gap = TICKET_H[t] >= 16 ? 8 : 4;
    L.resets_gap = inner_w >= 300 ? 8 : 4;
    const int16_t pill_h = line_h(L.pill_font) + 2 * L.pill_pad_y;
    const int16_t pill_w = 2 * L.pill_pad_x + TICKET_W[t] + L.resets_icon_gap
                         + layout_text_width(L.pill_font, RESETS_COUNT_WIDEST);
    L.resets_title = RESETS_TITLE[2];
    for (const char* title : RESETS_TITLE) {
        if (layout_text_width(L.pill_font, title) + L.resets_gap + pill_w <= inner_w) {
            L.resets_title = title;
            break;
        }
    }
    L.resets_chips_y = 1 + pill_h + L.resets_gap;   // the pill sits 1 px down, as "Codex" does

    // The largest date, no bigger than the reset line and not under Styrene
    // 14 (unless the reset line is), that gets a row of three cells, with as
    // many cells as it holds; where none does, the size with the most.
    const int n_chip = sizeof(RESETS_CHIP_WIDEST) / sizeof(RESETS_CHIP_WIDEST[0]);
    int first = 0;
    while (first < 4 && cap_h(CHIP_FONTS[first]) > cap_h(L.reset_font)) first++;
    const int last = first > 3 ? first : 3;   // CHIP_FONTS[3] is Styrene 14
    int best = 0;
    for (int f = first; f <= last && best < 3; f++) {
        const lv_font_t* font = CHIP_FONTS[f];
        const int16_t chip_h = (int16_t)((cap_h(font) * 32 + 8) / 17);   // 32 at Styrene 24's 17 px caps
        const int16_t text_w = widest(font, RESETS_CHIP_WIDEST, n_chip) + chip_h / 2;   // a quarter chip each side
        for (int cols = 3; cols >= 1; cols--) {
            const int16_t cell_w = (inner_w - (cols - 1) * L.resets_gap) / cols;
            if (text_w > cell_w) continue;
            for (int rows = 2; rows >= 1; rows--) {
                if (L.resets_chips_y + rows * chip_h + (rows - 1) * L.resets_gap > inner_h) continue;
                if (cols * rows <= best) continue;
                best = cols * rows;
                L.resets_font = font;
                L.resets_chip_h = chip_h;
                L.resets_cols = (int8_t)cols;
                L.resets_rows = (int8_t)rows;
            }
        }
    }
    if (best) return;
    // Nothing holds a chip: the smallest, one cell.
    L.resets_font = &font_styrene_12;
    L.resets_chip_h = (int16_t)((cap_h(&font_styrene_12) * 32 + 8) / 17);
    L.resets_cols = 1;
    L.resets_rows = 1;
}

// ─── The Fable label ─────────────────────────────────────────────────────────

FableDot layout_fable_dot(const lv_font_t* f) {
    const int16_t cap = cap_h(f);
    const int16_t d = (int16_t)((cap * 3 + 2) / 5);
    return { d, (int16_t)layout_text_width(f, " "), (int16_t)(cap / 2) };
}

int16_t layout_fable_label_w(const lv_font_t* f) {
    // The widest digit, and the widest that can lead a three-digit number.
    int digit = 0, lead = 1;
    int32_t digit_w = 0, lead_w = 0;
    for (int n = 0; n <= 9; n++) {
        const char c[2] = { (char)('0' + n), 0 };
        const int32_t w = layout_text_width(f, c);
        if (w > digit_w) { digit = n; digit_w = w; }
        if (n > 0 && w > lead_w) { lead = n; lead_w = w; }
    }
    char text[16];
    snprintf(text, sizeof(text), FABLE_LABEL, lead * 100 + digit * 11);
    const FableDot dot = layout_fable_dot(f);
    return (int16_t)(dot.d + dot.gap + layout_text_width(f, text));
}

bool layout_fable_fits(const Layout& L, int room) {
    return layout_fable_label_w(L.reset_font) <= room;
}

// Two of the reset font's spaces: a word gap and then some, so the label
// reads as its own item.
static void fit_fable(Layout& L) {
    L.fable_gap = (int16_t)(2 * layout_text_width(L.reset_font, " "));
}

Layout layout_compute(const LayoutShape& shape) {
    Layout L = {};
    L.w = shape.w;
    L.h = shape.h;

    // The largest design that fits; else the small one, adapted to the
    // panel below.
    const Design* d = nullptr;
    const Chrome* c = nullptr;
    for (const Design* each : DESIGNS) {
        if (each->row && (shape.round || shape.w <= shape.h)) continue;
        if (shape.round ? place_round(L, *each, &c) : place_flow(L, *each, &c)) {
            d = each;
            break;
        }
    }
    if (!d) {
        d = &SMALL;
        if (shape.round) place_round(L, *d, &c);
        else             place_flow(L, *d, &c);
    }
    if (!shape.round && !d->row) {
        fit_narrow(L);
        fit_height(L, *c);
    }
    fit_title(L, *c);
    fit_host(L, *c);
    fit_pairing(L, *d);
    fit_period(L);
    fit_resets(L);
    fit_fable(L);
    return L;
}

int16_t layout_lone_card_x(const Layout& L) {
    return L.card[0].x + (L.card[1].x + L.card[1].w - L.card[0].x - L.card[0].w) / 2;
}

int16_t layout_lone_card_y(const Layout& L) {
    return L.card[0].y + (stack_bottom(L) - L.card[0].y - L.card[0].h) / 2;
}
