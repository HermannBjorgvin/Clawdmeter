// The meters as the firmware lays them out, without LVGL: layout.cpp gives the
// places, and what ui.cpp makes of them is repeated here. Only for the laptop:
// the board measures its live widgets (ui.cpp ui_measure).
#include "icons.h"
#include "layout.h"
#include "clawd_anim.h"
#include "splash_animations.h"         // made by world.py
#include "theme_palette.cpp"
#include "ui_text.h"
#include "world.h"
#include "world_dial.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern "C" int32_t lv_font_get_line_height(const lv_font_t* f) { return f->line_height; }
extern "C" int32_t lv_font_get_glyph_width(const lv_font_t* f, uint32_t ch, uint32_t next) { return vg_advance(vg_face(f), ch, next); }

static int width(const lv_font_t* f, const char* s) {
    int w = 0;
    while (*s) {
        uint32_t c[2] = {0, 0};
        const char* p = s;
        for (int i = 0; i < 2 && *p; i++) {
            const uint8_t* q = (const uint8_t*)p;
            const int n = *q >= 0xE0 ? 3 : *q >= 0xC0 ? 2 : 1;
            c[i] = n == 3 ? (q[0] & 15) << 12 | (q[1] & 63) << 6 | (q[2] & 63) : n == 2 ? (q[0] & 31) << 6 | (q[1] & 63) : q[0];
            p += n;
            if (!i) s = p;
        }
        w += vg_advance(vg_face(f), c[0], c[1]);
    }
    return w;
}
static void line(VgLine* l, const lv_font_t* f, const char* s, int x, int top, uint32_t c) {
    snprintf(l->s, sizeof(l->s), "%s", s);
    l->font = f;
    l->x = x;
    l->y = top + f->line_height - f->base_line;
    l->c = c;
}
static void box(VgBox* b, int x, int y, int w, int h, int r, uint32_t c) { *b = {(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, (int16_t)r, c}; }

extern "C" const lv_font_t font_styrene_20, font_tiempos_34, font_tiempos_56, font_mono_20;
extern "C" int glyph_of(int face, uint32_t ch, VgGlyph* g);
// The classic screen of a round glass, as ui_round.cpp has it. The spinner, the
// rings and the clock in their opening are the world's own. The battery stands
// upright between the names of the two; one number alone stands a little lower
// and has it lying above it.
enum { ROUND_BATTERY_Y = 117, ROUND_BATTERY_LYING_Y = 105, ROUND_LONE_LOWER = 12 };
static void round_meters(int w, const VgNow* n, const char* reset0, const char* reset1, const char* word, VgMeters* m) {
    const int c = w / 2, over = (w - 466) / 2, lone = n->none & 1;
    VgDial dial;
    vg_dial(w, w, &dial);
    m->round = 1;
    m->opa = n->stale ? 115 : 255;
    m->count = lone ? 1 : 2;
#ifdef CLOCK_UNDER_RINGS               // same_pixels.py with a commit from before the opening
    line(&m->clock, &font_tiempos_34, n->clock, c - width(&font_tiempos_34, n->clock) / 2, 0, theme_hex(TH_TEXT));
    m->clock.y = 94 + over;
#else
    const VgDialClock clock = vg_dial_clock(dial.clock_face, dial.half_face, dial.middle, dial.clock, n->clock);
    line(&m->clock, &font_tiempos_56, clock.figures, clock.x, 0, theme_hex(TH_TEXT));
    line(&m->half, &font_styrene_20, clock.half, clock.half_x, 0, theme_hex(TH_DIM));
    m->clock.y = m->half.y = dial.clock;
#endif
    line(&m->word, &font_mono_20, word, 0, 0, theme_hex(TH_ACCENT));
    for (int i = 0; i < m->count; i++) {
        VgMeter* q = &m->meter[i];
        const int r = lone ? 1 : i, x = lone ? c : i ? c + 92 : c - 92, low = over + (lone ? ROUND_LONE_LOWER : 0);
        const auto centred = [&](VgLine* l, const lv_font_t* f, const char* s, int y, uint32_t rgb) {
            line(l, f, s, x - width(f, s) / 2, 0, rgb);
            l->y = y + low;
        };
        char s[48];
        centred(&q->title, &font_styrene_20, r ? "Week" : "Session", 124, theme_hex(TH_DIM));
        if (n->used[r] < 0) box(&q->bar, x - 13, 165 + low, 26, 4, 2, theme_mix(theme_hex(TH_BG), theme_hex(TH_DIM), .5f));
        else {
            snprintf(s, sizeof(s), "%d%%", n->used[r]);
            centred(&q->percent, &font_tiempos_56, s, 184, theme_hex(TH_TEXT));
        }
        const char* reset = r ? reset1 : reset0;       // "Resets in 2h 5m" is "2h 5m left" here
        const char* both = strchr(reset, '(');
        if (!strncmp(reset, "Resets in ", 10)) snprintf(s, sizeof(s), "%s left", reset + 10);
        else if (both) snprintf(s, sizeof(s), "%s%.*s", isdigit(both[1]) ? "at " : "", (int)strcspn(both + 1, ")"), both + 1);
        else snprintf(s, sizeof(s), "%s", strncmp(reset, "Resets ", 7) ? reset : reset + 7);
        if (strcmp(reset, "---")) centred(&q->reset, &font_styrene_20, s, 216, theme_hex(TH_DIM));
    }
#ifndef NO_FLOOR                       // the same for one from before the floor
    m->floor = theme_mix(theme_hex(TH_BG), theme_hex(TH_DIM), .5f);
#endif
    m->him.cell = dial.cell;
    m->him.home = m->him.x = c;
    m->him.feet = dial.feet;
    m->him.here = 1;
}
static void battery(VgMeters* m, int x, int y, int bw, uint32_t c, int upright = 0) {
    static uint8_t up[48 * 48];
    m->battery.alpha = (bw == ICON_BATTERY_W ? icon_battery_medium_data : bw == ICON_BATTERY_MID_W ? icon_battery_medium_mid_data : icon_battery_medium_small_data) + 2 * bw * bw;
    if (upright) {                     // a quarter turn to the left
        for (int j = 0; j < bw; j++) for (int i = 0; i < bw; i++) up[(bw - 1 - i) * bw + j] = m->battery.alpha[j * bw + i];
        m->battery.alpha = up;
    }
    m->battery.x = x;
    m->battery.y = y;
    m->battery.w = m->battery.h = bw;
    m->battery.c = c;
}

static uint16_t his_colours(uint16_t art565) { return theme_clawd_art(art565, theme_hex(TH_CLAWD)); }
// Another theme for them, as the app sends it (th, fc), and for the world's bars (voxel.cpp).
extern "C" int tool_theme(const char* th, const char* fc, int round) {
    uint32_t p[TH_COUNT], fable;
    if (!theme_parse_hex(th, p) || !theme_parse_rgb(fc, &fable)) return 0;
    theme_palette_set(p);
    theme_fable_set(fable);
    const uint32_t c[6] = {round ? theme_ring_track() : theme_hex(TH_BAR_BG), theme_hex(TH_GREEN), theme_hex(TH_AMBER), theme_hex(TH_RED), theme_fable_hex(), theme_hex(TH_TEXT)};
    vg_colours(c);
    return 1;
}

extern "C" void tool_meters(int w, int h, int round, const VgNow* n, const char* reset0, const char* reset1, const char* word, VgMeters* m) {
    memset(m, 0, sizeof(*m));
    m->bg = theme_hex(TH_BG);
    m->paint = his_colours;
    if (round) {
        round_meters(w, n, reset0, reset1, word, m);
        if (m->count > 1) battery(m, w / 2 - ICON_BATTERY_MID_W / 2, ROUND_BATTERY_Y - ICON_BATTERY_MID_W / 2 + (w - 466) / 2, ICON_BATTERY_MID_W, theme_hex(TH_DIM), 1);
        else battery(m, w / 2 - ICON_BATTERY_SMALL_W / 2, ROUND_BATTERY_LYING_Y - ICON_BATTERY_SMALL_W / 2 + (w - 466) / 2, ICON_BATTERY_SMALL_W, theme_hex(TH_DIM));
        return;
    }
    const Layout L = layout_compute({(int16_t)w, (int16_t)h, false});
    const int lone = n->none & 1;
    m->opa = n->stale ? 102 : 255;
    m->count = lone ? 1 : 2;
    const uint32_t levels[4] = {theme_hex(TH_GREEN), theme_hex(TH_GREEN), theme_hex(TH_AMBER), theme_hex(TH_RED)};
    const int ampm = strchr(n->clock, 'M') != 0;
    if (L.title_font[ampm]) line(&m->clock, L.title_font[ampm], n->clock, L.title_cx - width(L.title_font[ampm], n->clock) / 2, L.title_y[ampm], theme_hex(TH_TEXT));
    for (int i = 0; i < m->count; i++) {
        VgMeter* q = &m->meter[i];
        const int r = lone ? 1 : i, used = n->used[r];
        LayoutRect c = L.card[i];
        if (lone) { c.x = layout_lone_card_x(L); c.y = layout_lone_card_y(L); }
        box(&q->card, c.x, c.y, c.w, c.h, 8, theme_hex(TH_PANEL));
        const int x = c.x + L.pad_x, y = c.y + L.pad_y, inner = c.w - 2 * L.pad_x;
        char s[16];
        if (used < 0) strcpy(s, "--%"); else snprintf(s, sizeof(s), "%d%%", used);
        line(&q->percent, L.pct_font, s, x, y, theme_hex(TH_TEXT));
        const char* title = L.pills[r];
        const int pw = width(L.pill_font, title) + 2 * L.pill_pad_x, ph = L.pill_font->line_height + 2 * L.pill_pad_y;
        box(&q->pill, x + inner - pw, y + 1, pw, ph, ph / 2, theme_hex(TH_BAR_BG));
        line(&q->title, L.pill_font, title, x + inner - pw + L.pill_pad_x, y + 1 + L.pill_pad_y, theme_hex(TH_TEXT));
        line(&q->reset, L.reset_font, r ? reset1 : reset0, x, y + L.reset_y, theme_hex(TH_DIM));
        box(&q->bar, x, y + L.bar_y, inner, L.bar_h, 6, theme_hex(TH_BAR_BG));
        const int fill = used > 0 ? inner * used / 100 : 0;
        if (fill) box(&q->fill, x, y + L.bar_y, fill, L.bar_h, 6, levels[n->level[r] & 3]);
        if (r && n->fable > 0 && fill) {
            const int to = (inner * n->fable + 100) / 200;
            box(&q->strip, x, y + L.bar_y, fill, L.bar_h, 6, theme_fable_hex());
            q->strip_to = to < fill ? to : fill;
        }
        if (n->pace[r] >= 0) {
            const int pw2 = L.bar_h >= 20 ? 3 : 2;
            int at = (int)(n->pace[r] * inner / 100 + .5f) - pw2 / 2;
            if (at < 3) at = 3;
            if (at > inner - 3 - pw2) at = inner - 3 - pw2;
            box(&q->pace, x + at, y + L.bar_y, pw2, L.bar_h, 1, theme_hex(TH_TEXT));
        }
    }
    line(&m->word, L.status_font, word, w / 2 - width(L.status_font, word) / 2, h + L.status_y - L.status_font->line_height, theme_hex(TH_ACCENT));
    battery(m, L.batt_x, L.batt_y, L.batt_w, theme_hex(TH_TEXT));
    const int cell = L.small_icons ? 2 : 3, slot = L.small_icons ? 40 : 80;
    m->him.cell = cell;
    m->him.home = m->him.x = L.logo_x + 12 * cell;
    m->him.feet = L.logo_y + (slot - 16 * cell) / 2 + 16 * cell;
    m->him.here = 1;
}

// Whether the reset lines fit on their cards; ui.cpp takes a shorter form if not.
extern "C" int tool_fits(const VgMeters* m) {
    for (int i = 0; i < m->count; i++) if (width((const lv_font_t*)m->meter[i].reset.font, m->meter[i].reset.s) > m->meter[i].bar.w) return 0;
    return 1;
}
// What else he may be busy with when somebody taps (mascot.cpp): looking in over
// the right edge, in a jump, on a walk home or out, large and leaving after an alert.
// On a round glass the name of an official animation, somewhere in it, or walks.
extern "C" void tool_him(const char* how, int w, int h, VgMeters* m) {
    if (m->round) {
        m->act.frames = 0;
        if (!strcmp(how, "walks")) { m->him.here = 2; m->him.x = w / 2 - 90; }
        for (const splash_anim_def_t& a : splash_anims) {
            if (strcmp(a.name, how) || vg_anim(how) < 0) continue;
            m->act = {a.holds, (int16_t)vg_anim(how), (int16_t)a.frame_count, (int16_t)(a.frame_count / 3), 0};
        }
        return;
    }
    m->big.bits = 0;
    m->him.up = m->him.left = 0;
    m->him.large_cell = 0;
    if (!strcmp(how, "back")) { m->him.here = 2; m->him.left = 1; m->him.x = w * 3 / 4; }
    if (!strcmp(how, "large")) {
        m->him.here = 2;
        m->him.left = 1;
        m->him.x = w / 2;
        m->him.large_cell = (w < h ? w : h) / 60 * 3 / 2;
        m->him.large_feet = h * 7 / 8;
    }
    if (!strcmp(how, "jumps")) m->him.up = 5;
    if (!strcmp(how, "walks")) { m->him.here = 2; m->him.x -= 12 * m->him.cell; }
    if (strcmp(how, "looks")) return;
    const splash_anim_def_t* a = splash_anims;
    while (strcmp(a->name, "lurking")) a++;
    const int q = (w < h ? w : h) / 60, pw = a->w * q, ph = a->h * q;
    static uint8_t* bits;
    if (!bits) bits = (uint8_t*)malloc(pw * ph * 3);
    const ClawdAnim art = {a->name, a->w, a->h, a->ox, a->oy, a->frame_count, a->loop_start, a->loop_end, a->palette, a->frames, a->rows, a->holds};
    uint8_t cells[CLAWD_ART_W];
    for (int y = 0; y < ph; y++) for (int x = 0; x < pw; x++) {
        if (!x) clawd_frame_row(&art, 7, y / q, cells);
        const int c = cells[a->w - 1 - x / q];
        ((uint16_t*)bits)[y * pw + x] = a->palette[c];
        bits[2 * pw * ph + y * pw + x] = c ? 255 : 0;
    }
    m->him.here = 0;
    m->big = {bits, (int16_t)(w - pw), (int16_t)(((60 - 37) / 2 + a->oy) * q), (int16_t)pw, (int16_t)ph};
}

// One picture of whatever there is, dt ms after the last, all of the panel.
extern "C" void tool_frame(float dt, int w, int h, uint16_t* pixels) {
    vg_step(dt);
    vg_blocks_share();
    vg_prep();
    vg_shapes(0);
    vg_shapes(1);
    for (int y = 0; y < h; y += 16) vg_rows(y, y + 16 < h ? y + 16 : h, pixels + y * w, 0, w);
    int a, b, c, d;
    while (vg_dirty(&a, &b, &c, &d)) {}
}
