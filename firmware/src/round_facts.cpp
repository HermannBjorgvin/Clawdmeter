#include "round_facts.h"
#include "pace.h"
#include "ui_text.h"
#include <stdio.h>
#include <string.h>

enum { SESSION, WEEK, SPEND, PERIOD, CODEX, RESETS };   // ROUND_TEXT

static int minutes_left(int mins, uint32_t since_ms) {   // counted on since the last payload
    if (mins < 0) return -1;
    const int left = mins - (int)(since_ms / 60000);
    return left < 0 ? 0 : left;
}

// "2h 5m left", "at 4:40pm" or "Fri 9:00am". Both a time and a countdown have
// no room in a column: then it is the time.
static void write_left(char* buf, size_t len, ResetTimeMode mode, int mins, long now, int shift, int clock_fmt, const char* none) {
    if (mins >= 0 && mins < 60) snprintf(buf, len, "%dm left", mins);
    else if (mins >= 0 && mins < 1440) snprintf(buf, len, "%dh %dm left", mins / 60, mins % 60);
    else if (mins >= 0) snprintf(buf, len, "%dd %dh left", mins / 1440, mins % 1440 / 60);
    if (mins >= 0 && (mode == RESET_TIME_COUNTDOWN || now <= 0 || mins == 0)) return;
    char line[40];
    reset_time_format(line, sizeof(line), RESET_TIME_TIME, mins, now, shift, clock_fmt, none);
    snprintf(buf, len, "%s", strncmp(line, "Resets ", 7) ? line : line + 7);
}

// The colour of a fill, 1 green to 3 red: against the pace when the marker is
// on, else by how full it is (ui.cpp bar_color).
static uint8_t fill_level(int used, float elapsed, bool pace_marker) {
    if (pace_marker) {
        switch (pace_level(used, elapsed)) {
        case PACE_ON:    return 1;
        case PACE_AHEAD: return 2;
        case PACE_LIMIT: return 3;
        case PACE_UNKNOWN: break;
        }
    }
    return used >= 80 ? 3 : used >= 50 ? 2 : 1;
}

static void write_clock(char* buf, size_t len, long now, int clock_fmt) {
    const int m = now / 60 % 60, h = now / 3600 % 24;
    if (clock_fmt == 12) snprintf(buf, len, "%d:%02d %s", h % 12 ? h % 12 : 12, m, h < 12 ? "AM" : "PM");
    else                 snprintf(buf, len, "%d:%02d", h, m);
}

static void spend_facts(const UsageData* d, const RoundSettings& s, RoundFacts* out) {
    VgNow& n = out->rings;
    out->look = ROUND_SPEND;
    out->columns = 2;
    const int spent = (int)(d->session_pct + 0.5f);
    n.used[0] = spent;
    n.used[1] = d->time_pct;
    n.pace[0] = s.pace_marker ? d->time_pct : -1;
    n.pace[1] = -1;
    // As ui.cpp apply_period_colors has it.
    const float ahead = d->session_pct - d->time_pct;
    const uint8_t pace = ahead > 15 ? 3 : ahead > -15 ? 2 : 1;
    n.level[0] = spent >= 100 ? 3 : pace;
    n.level[1] = 1;
    RoundColumn& money = out->column[0];
    money.label = ROUND_TEXT[SPEND];
    snprintf(money.number, sizeof(money.number), "%d%%", spent);
    snprintf(money.under, sizeof(money.under), "%s", pace == 3 ? "Over pace" : pace == 2 ? "On pace" : "Under pace");
    money.under_pace = pace;
    RoundColumn& period = out->column[1];
    period.label = ROUND_TEXT[PERIOD];
    snprintf(period.number, sizeof(period.number), "%d%%", d->time_pct);
    if (d->reset_date[0]) snprintf(period.under, sizeof(period.under), "Resets %s", d->reset_date);
}

void round_facts(const UsageData* d, uint32_t since_ms, bool live, const RoundSettings& s, RoundFacts* out) {
    memset(out, 0, sizeof(*out));
    VgNow& n = out->rings;
    n.fable = -1;
    n.pace[0] = n.pace[1] = -1;
    n.level[0] = n.level[1] = 1;
    n.hour = -1;
    out->look = ROUND_CLAUDE;
    out->columns = 2;
    out->column[0].label = ROUND_TEXT[SESSION];
    out->column[1].label = ROUND_TEXT[WEEK];
    if (!d) return;

    n.stale = !live;
    const long base = d->clock_epoch > 0 ? d->clock_epoch : d->reset_epoch;
    const long now = base > 0 ? base + (long)(since_ms / 1000) : 0;
    if (d->clock_epoch > 0) write_clock(n.clock, sizeof(n.clock), now, d->clock_fmt);
    if (d->enterprise) {
        spend_facts(d, s, out);
        return;
    }

    const bool lone = d->weekly_only;  // no 5-hour limit: only the week's ring
    out->look = d->codex ? ROUND_CODEX : ROUND_CLAUDE;
    n.none = lone ? 1 : 0;
    n.used[0] = lone ? -1 : (int)(d->session_pct + 0.5f);
    n.used[1] = (int)((lone ? d->session_pct : d->weekly_pct) + 0.5f);
    n.fable = d->codex ? -1 : d->fable_pct;
    const int mins[2]  = {minutes_left(d->session_reset_mins, since_ms), minutes_left(lone ? d->session_reset_mins : d->weekly_reset_mins, since_ms)};
    const int shift[2] = {d->session_shift, lone ? d->session_shift : d->weekly_shift};
    for (int r = 0; r < 2; r++) {
        const float el = pace_elapsed_pct(mins[r], r ? PACE_WEEK_MINS : PACE_SESSION_MINS);
        n.pace[r] = s.pace_marker ? el : -1;
        n.level[r] = fill_level(n.used[r], el, s.pace_marker);
    }

    out->columns = lone ? 1 : 2;
    for (int i = 0; i < out->columns; i++) {
        const int r = lone ? 1 : i;
        RoundColumn& c = out->column[i];
        c.label = ROUND_TEXT[i == 0 && d->codex ? CODEX : r ? WEEK : SESSION];
        snprintf(c.number, sizeof(c.number), "%d%%", n.used[r]);
        write_left(c.under, sizeof(c.under), s.reset_time, mins[r], now, shift[r], d->clock_fmt, r ? "" : "Not started");
    }
    if (!d->codex || !lone || d->resets_held < 0) return;
    // A Codex account's reset credits, and when the first of them runs out.
    out->columns = 2;
    RoundColumn& c = out->column[1];
    c.label = ROUND_TEXT[RESETS];
    snprintf(c.number, sizeof(c.number), "%d", d->resets_held);
    if (d->resets_held > 0 && d->resets_expiry_n > 0) snprintf(c.under, sizeof(c.under), "next %s", d->resets_expiry[0]);
}
