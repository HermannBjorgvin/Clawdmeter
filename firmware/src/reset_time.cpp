#include "reset_time.h"
#include <stdio.h>
#include <time.h>

static const char* const DAYS[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

ResetTimeMode reset_time_mode_clamp(int v) {
    return v == RESET_TIME_TIME || v == RESET_TIME_BOTH ? (ResetTimeMode)v : RESET_TIME_COUNTDOWN;
}

static void format_count(char* buf, size_t len, int mins) {
    if (mins < 60) snprintf(buf, len, "%dm", mins);
    else if (mins < 1440) snprintf(buf, len, "%dh %dm", mins / 60, mins % 60);
    else snprintf(buf, len, "%dd %dh", mins / 1440, (mins % 1440) / 60);
}

// "14:32", or "2:32pm" on a 12-hour clock.
static void format_clock(char* buf, size_t len, int clock_fmt, int hour, int min) {
    if (clock_fmt != 12) {
        snprintf(buf, len, "%02d:%02d", hour, min);
        return;
    }
    const int h12 = hour % 12 == 0 ? 12 : hour % 12;
    snprintf(buf, len, "%d:%02d%s", h12, min, hour < 12 ? "am" : "pm");
}

// The clock part, with the weekday a day or more out.
static void compose(char* buf, size_t len, ResetTimeMode mode, const char* count, const char* day, const char* clock) {
    if (mode == RESET_TIME_TIME) {
        if (day) snprintf(buf, len, "Resets %s %s", day, clock);
        else snprintf(buf, len, "Resets at %s", clock);
    } else {
        if (day) snprintf(buf, len, "Resets %s (%s %s)", count, day, clock);
        else snprintf(buf, len, "Resets %s (%s)", count, clock);
    }
}

void reset_time_format(char* buf, size_t len, ResetTimeMode mode, int mins, long epoch, int shift,
                       int clock_fmt, const char* none) {
    if (mins < 0) {
        snprintf(buf, len, "%s", none);
        return;
    }
    char count[16];
    format_count(count, sizeof(count), mins);
    // At 0 the reset is due or past (a poll that missed it): the clock would
    // only echo the current minute.
    if (mode == RESET_TIME_COUNTDOWN || epoch <= 0 || mins == 0) {
        snprintf(buf, len, "Resets in %s", count);
        return;
    }
    // The app rounds `mins` to the nearest minute (half up) and the epoch
    // carries seconds, so the reset is in [sum - 30 s, sum + 30 s). Resets fall
    // on whole minutes: the one minute in that range is (sum + 29) / 60. A
    // daylight-saving change before the reset moves its wall clock by `shift`.
    const time_t at = (time_t)((epoch + (long)mins * 60 + 29) / 60 * 60 + (long)shift * 60);
    struct tm t;
    gmtime_r(&at, &t);   // the epoch is local wall-clock already
    char clock[12];
    format_clock(clock, sizeof(clock), clock_fmt, t.tm_hour, t.tm_min);
    compose(buf, len, mode, count, mins >= 1440 ? DAYS[t.tm_wday] : nullptr, clock);
}

// The widest digit from lo to hi.
static char widest_digit(char lo, char hi, ResetTimeWidth width, void* ctx) {
    char best = lo;
    for (char c = lo + 1; c <= hi; c++) {
        const char a[2] = {best, 0}, b[2] = {c, 0};
        if (width(b, ctx) > width(a, ctx)) best = c;
    }
    return best;
}

// Placeholders for the digits a position can hold: # any, D days 1-7, N an
// unpadded minute's tens 1-5, M a padded minute's tens 0-5, F the units of
// hours 20-23, Z the units of the 12-hour clock's 10-12. A two-digit hour is
// 1# or 2F (and 0# on the padded 24-hour clock), so templates come in each;
// one-digit forms are narrower.
static void fill(char* s, ResetTimeWidth width, void* ctx) {
    for (; *s; s++) {
        if (*s == '#') *s = widest_digit('0', '9', width, ctx);
        else if (*s == 'D') *s = widest_digit('1', '7', width, ctx);
        else if (*s == 'N') *s = widest_digit('1', '5', width, ctx);
        else if (*s == 'M') *s = widest_digit('0', '5', width, ctx);
        else if (*s == 'F') *s = widest_digit('0', '3', width, ctx);
        else if (*s == 'Z') *s = widest_digit('0', '2', width, ctx);
    }
}

int reset_time_widest(ResetTimeMode mode, int clock_fmt, bool day, ResetTimeWidth width, void* ctx) {
    const char* wday = nullptr;
    if (day) {
        wday = DAYS[0];
        for (const char* d : DAYS)
            if (width(d, ctx) > width(wday, ctx)) wday = d;
    }
    const char* const counts_short[] = {"N#m", "1#h N#m", "2Fh N#m"};
    const char* const counts_day[] = {"Dd 1#h", "Dd 2Fh"};
    const char* const* counts = day ? counts_day : counts_short;
    const int n_counts = day ? 2 : 3;
    const char* const clocks12[] = {"1Z:M#am", "1Z:M#pm"};
    const char* const clocks24[] = {"0#:M#", "1#:M#", "2F:M#"};   // padded: 00-09
    const char* const* clocks = clock_fmt == 12 ? clocks12 : clocks24;
    const int n_clocks = clock_fmt == 12 ? 2 : 3;
    int widest = 0;
    for (int c = 0; c < n_counts; c++) {
        char count[16];
        snprintf(count, sizeof(count), "%s", counts[c]);
        fill(count, width, ctx);
        char line[64];
        if (mode == RESET_TIME_COUNTDOWN) {
            snprintf(line, sizeof(line), "Resets in %s", count);
            const int w = width(line, ctx);
            if (w > widest) widest = w;
            continue;
        }
        for (int i = 0; i < n_clocks; i++) {
            char clock[12];
            snprintf(clock, sizeof(clock), "%s", clocks[i]);
            fill(clock, width, ctx);
            compose(line, sizeof(line), mode, count, wday, clock);
            const int w = width(line, ctx);
            if (w > widest) widest = w;
        }
    }
    return widest;
}

bool reset_time_fits(ResetTimeMode mode, int clock_fmt, bool day, ResetTimeWidth width, void* ctx, int max_w) {
    return mode == RESET_TIME_COUNTDOWN || reset_time_widest(mode, clock_fmt, day, width, ctx) <= max_w;
}

ResetTimeMode reset_time_shown(ResetTimeMode mode, int clock_fmt, bool day, ResetTimeWidth width, void* ctx,
                               int max_w) {
    if (reset_time_fits(mode, clock_fmt, day, width, ctx, max_w)) return mode;
    if (mode == RESET_TIME_BOTH && reset_time_fits(RESET_TIME_TIME, clock_fmt, day, width, ctx, max_w))
        return RESET_TIME_TIME;
    return RESET_TIME_COUNTDOWN;
}

long clock_steady(long told, long shown) { return shown > told && shown - told <= 3 ? shown : told; }
