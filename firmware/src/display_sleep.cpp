#include "display_sleep.h"
#include "idle_cfg.h"

DisplaySleepMode display_sleep_mode_clamp(int v) {
    switch (v) {
    case DISPLAY_SLEEP_QUIET_HOURS:   return DISPLAY_SLEEP_QUIET_HOURS;
    case DISPLAY_SLEEP_WITH_COMPUTER: return DISPLAY_SLEEP_WITH_COMPUTER;
    default:                          return DISPLAY_SLEEP_OFF;
    }
}

static bool in_day(int minutes) {
    return minutes >= 1 && minutes <= QUIET_DAY_MIN;
}

QuietHours quiet_hours_clamp(int begins_in_min, int ends_in_min) {
    if (!in_day(begins_in_min) || !in_day(ends_in_min)) return QuietHours{ 0, 0 };
    return QuietHours{ (int16_t)begins_in_min, (int16_t)ends_in_min };
}

// Minutes from now until a moment that was `in_min` away `elapsed_min` ago
// and comes round every day: 1..QUIET_DAY_MIN, a moment that is now counting
// as a whole day away.
static int next_in(int in_min, uint32_t elapsed_min) {
    const int elapsed = (int)(elapsed_min % QUIET_DAY_MIN);
    return (in_min - 1 - elapsed + QUIET_DAY_MIN) % QUIET_DAY_MIN + 1;
}

bool quiet_hours_running(QuietHours q, uint32_t elapsed_min) {
    if (!in_day(q.begins_in_min) || !in_day(q.ends_in_min)) return false;
    // Inside them the end comes before the next beginning.
    return next_in(q.ends_in_min, elapsed_min) < next_in(q.begins_in_min, elapsed_min);
}

bool quiet_hours_next(QuietHours q, uint32_t elapsed_min, int* begins_in_min, int* ends_in_min) {
    if (!in_day(q.begins_in_min) || !in_day(q.ends_in_min)) return false;
    *begins_in_min = next_in(q.begins_in_min, elapsed_min);
    *ends_in_min = next_in(q.ends_in_min, elapsed_min);
    return true;
}

bool display_sleep_wanted(const DisplaySleepInputs* in) {
    if (in->update_on_screen) return false;
    const bool peeking = in->input_idle_ms < SLEEP_PEEK_MS;
    if (in->mode == DISPLAY_SLEEP_QUIET_HOURS && in->quiet_hours) return !peeking;
    if (in->mode == DISPLAY_SLEEP_WITH_COMPUTER && !in->computer_linked &&
        in->computer_gone_ms >= SLEEP_COMPUTER_GONE_MS)
        return !peeking;
    return in->idle_timeout_applies && in->idle_ms >= IDLE_TIMEOUT_MS;
}
