#include "account_line.h"
#include <stdio.h>
#include <string.h>

// Pure: no LVGL, no Arduino. See account_line.h.

void account_moment_start(AccountMoments* m, uint32_t now_ms) {
    m->on = true;
    m->at_ms = now_ms;
    m->verbs = 0;
}

bool account_moment_on(AccountMoments* m, uint32_t now_ms) {
    if (m->on && now_ms - m->at_ms >= ACCOUNT_SHOW_MS) m->on = false;
    return m->on;
}

bool account_verb_turn(AccountMoments* m, uint32_t now_ms, bool shows) {
    if (!shows || account_moment_on(m, now_ms)) return false;
    if (++m->verbs < ACCOUNT_EVERY_VERBS) return false;
    account_moment_start(m, now_ms);
    return true;
}

uint32_t account_verb_start(uint32_t now_ms, uint32_t verb_ms) {
    return verb_ms > ACCOUNT_SHOW_MS ? now_ms - (verb_ms - ACCOUNT_SHOW_MS) : now_ms;
}

// "<mode><name>", or "<mode>…<the name's end>", the widest that fits after
// "<glyph> " (or the narrowest tried, its last character). Returns how many
// of the name's characters it kept.
static size_t fit(char* out, size_t cap, const char* name, const char* mode, const char* glyph, int32_t max_w,
                  AccountTextWidth width, void* ctx) {
    const size_t n = strlen(name);
    char line[80];
    for (size_t cut = 0; cut < n; cut++) {
        snprintf(out, cap, cut ? "%s\xE2\x80\xA6%s" : "%s%s", mode, name + cut);
        snprintf(line, sizeof(line), "%s %s", glyph, out);
        if (width(line, ctx) <= max_w) return n - cut;
    }
    return 1;
}

void account_fit(char* out, size_t cap, const char* name, bool auto_mode, const char* glyph, int32_t max_w,
                 AccountTextWidth width, void* ctx) {
    if (cap == 0) return;
    out[0] = '\0';
    if (!name || !name[0]) return;
    const size_t n = strlen(name);
    const size_t want = n < 6 ? n : 6;
    if (auto_mode && fit(out, cap, name, "Auto: ", glyph, max_w, width, ctx) >= want) return;
    fit(out, cap, name, "", glyph, max_w, width, ctx);
}
