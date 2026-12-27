#pragma once

// The Fable weekly limit, drawn inside the weekly bar (payload `wf`, Fable's
// own % of its limit). Pure: no LVGL, so it runs in the native unit tests.
//
// Fable's weekly limit is half the overall weekly limit, so the overlay is
// fable_pct x FABLE_WEEKLY_SHARE_PCT % of the bar: a used-up Fable limit fills
// it to the halfway point. The app has the same constant,
// `usage::FABLE_WEEKLY_SHARE_PCT` (docs/protocol.md).
#define FABLE_WEEKLY_SHARE_PCT 50

// The overlay's colour until the app sends one (`fc`, kept in NVS by
// clawd_prefs.cpp; theme_fable_hex() in theme_palette.h): the Dark theme's
// violet, at the brand accents' saturation and lightness, about 4:1 on the
// dark bar track. Each app theme has its own (`themes.rs`); it travels
// apart from `th` so the palette stays the eleven colours older firmware
// accepts.
#define FABLE_COLOR_DEFAULT 0x9775c7

// The overlay's shape (ui.cpp place_fable): its left end follows the bar's
// rounded end, its right end is straight, and it never runs past the weekly
// fill; at the fill's end it takes the fill's rounded corner. fable_fill_w()
// is lv_bar's own indicator width for `value` (0-100) on a bar `bar_w` wide;
// fable_overlay_w() is the overlay's width, clamped to that fill.
//
// Fable usage is part of the weekly usage, so a week spent only on Fable
// fills the whole fill. `wf` and `w` are rounded apart (week 31 %, Fable
// 61 %: 30.5 % of the bar), so an overlay that stops within
// FABLE_SNAP_HUNDREDTHS hundredths of a point of the fill's end runs to it
// instead of leaving a sliver of fill beside a straight end. A fixed number
// of points, so it means the same on every bar width; the app has the same
// rule in integer arithmetic (`usage::fable_reaches_week`).
#define FABLE_SNAP_HUNDREDTHS 150

// How much of the bar the overlay covers, 0..FABLE_WEEKLY_SHARE_PCT (Fable
// past its limit stays at the halfway point). -1 when there's nothing to
// draw: `wf` absent (unknown, or no Fable limit) parses to -1.
static inline float fable_bar_pct(int fable_pct) {
    if (fable_pct < 0) return -1.0f;
    const int pct = fable_pct > 100 ? 100 : fable_pct;
    return pct * (FABLE_WEEKLY_SHARE_PCT / 100.0f);
}

static inline int fable_fill_w(int bar_w, int value) {
    if (value < 0) value = 0;
    if (value > 100) value = 100;
    return bar_w * value / 100;
}

// Fable at `fable_pct` (0-100+) runs to the end of a weekly fill at `value`
// (0-100): its share of the bar is within FABLE_SNAP_HUNDREDTHS of it, or
// past it.
static inline bool fable_reaches_fill(int fable_pct, int value) {
    const int f = fable_pct > 100 ? 100 : fable_pct;
    const int v = value < 0 ? 0 : value > 100 ? 100 : value;
    return f * FABLE_WEEKLY_SHARE_PCT + FABLE_SNAP_HUNDREDTHS >= v * 100;
}

// The overlay's width on a weekly fill at `value` (fill_w px of a bar
// bar_w px wide). 0 = nothing to draw: `wf` absent or 0.
static inline int fable_overlay_w(int fable_pct, int value, int bar_w, int fill_w) {
    if (fable_pct <= 0) return 0;
    if (fable_reaches_fill(fable_pct, value)) return fill_w;
    const int w = (int)(fable_bar_pct(fable_pct) * bar_w / 100.0f + 0.5f);
    return w < fill_w ? w : fill_w;
}

// Whether the device prints Fable's number beside the reset line under the
// strip (ui.cpp draw_fable_label), from the payload's `wf`, `pv` and `acct`.
// From 1 %: a 0 % has no strip for the dot to name, and can be a reading
// rolled over at the weekly reset that trails until the next full one (the
// app still shows it). Never on a Codex screen or a spend-capped account (no
// weekly bar), nor on a 1-bit panel, where the dot has no colour. The strip
// also waits for a weekly fill wider than its rounded ends (place_fable), so
// on a nearly empty weekly bar the number can show with no strip yet.
static inline bool fable_label_shown(int fable_pct, bool codex, bool spend, bool mono) {
    return fable_pct >= 1 && !codex && !spend && !mono;
}
