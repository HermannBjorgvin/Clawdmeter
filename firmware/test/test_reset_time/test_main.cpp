// reset_time: the meters' "Resets ..." line (`rt`).
//   pio test -d firmware -e native -f test_reset_time
#include <unity.h>
#include <string.h>
#include "reset_time.h"

void setUp(void) {}
void tearDown(void) {}

// Saturday 12 December 2026, 08:04:00 local wall-clock.
static const long SAT_0804 = 1797062640L;

static char buf[64];

static const char* line(ResetTimeMode mode, int mins, int fmt, long epoch = SAT_0804, int shift = 0) {
    reset_time_format(buf, sizeof(buf), mode, mins, epoch, shift, fmt, "Not started");
    return buf;
}

static void test_mode_clamp(void) {
    TEST_ASSERT_EQUAL(RESET_TIME_COUNTDOWN, reset_time_mode_clamp(0));
    TEST_ASSERT_EQUAL(RESET_TIME_TIME, reset_time_mode_clamp(1));
    TEST_ASSERT_EQUAL(RESET_TIME_BOTH, reset_time_mode_clamp(2));
    TEST_ASSERT_EQUAL(RESET_TIME_COUNTDOWN, reset_time_mode_clamp(3));
    TEST_ASSERT_EQUAL(RESET_TIME_COUNTDOWN, reset_time_mode_clamp(-1));
}

static void test_countdown(void) {
    TEST_ASSERT_EQUAL_STRING("Resets in 5m", line(RESET_TIME_COUNTDOWN, 5, 12));
    TEST_ASSERT_EQUAL_STRING("Resets in 2h 46m", line(RESET_TIME_COUNTDOWN, 166, 12));
    TEST_ASSERT_EQUAL_STRING("Resets in 4d 20h", line(RESET_TIME_COUNTDOWN, 6960, 24));
    TEST_ASSERT_EQUAL_STRING("Not started", line(RESET_TIME_COUNTDOWN, -1, 24));
}

static void test_clock(void) {
    TEST_ASSERT_EQUAL_STRING("Resets at 10:50am", line(RESET_TIME_TIME, 166, 12));
    TEST_ASSERT_EQUAL_STRING("Resets at 10:50", line(RESET_TIME_TIME, 166, 24));
    TEST_ASSERT_EQUAL_STRING("Resets at 12:00pm", line(RESET_TIME_TIME, 236, 12));    // noon
    TEST_ASSERT_EQUAL_STRING("Resets at 4:00pm", line(RESET_TIME_TIME, 476, 12));
    TEST_ASSERT_EQUAL_STRING("Resets at 12:00am", line(RESET_TIME_TIME, 956, 12));    // midnight, under a day out
    TEST_ASSERT_EQUAL_STRING("Resets at 00:00", line(RESET_TIME_TIME, 956, 24));
    // A day or more out: the weekday instead of "at".
    TEST_ASSERT_EQUAL_STRING("Resets Thu 4:04am", line(RESET_TIME_TIME, 6960, 12));
    TEST_ASSERT_EQUAL_STRING("Resets Thu 04:04", line(RESET_TIME_TIME, 6960, 24));
    TEST_ASSERT_EQUAL_STRING("Resets Sun 8:04am", line(RESET_TIME_TIME, 1440, 12));
    TEST_ASSERT_EQUAL_STRING("Not started", line(RESET_TIME_TIME, -1, 12));
}

static void test_both(void) {
    TEST_ASSERT_EQUAL_STRING("Resets 2h 46m (10:50am)", line(RESET_TIME_BOTH, 166, 12));
    TEST_ASSERT_EQUAL_STRING("Resets 2h 46m (10:50)", line(RESET_TIME_BOTH, 166, 24));
    TEST_ASSERT_EQUAL_STRING("Resets 5m (8:09am)", line(RESET_TIME_BOTH, 5, 12));
    TEST_ASSERT_EQUAL_STRING("Resets 4d 20h (Thu 4:04am)", line(RESET_TIME_BOTH, 6960, 12));
    TEST_ASSERT_EQUAL_STRING("Resets 4d 20h (Thu 04:04)", line(RESET_TIME_BOTH, 6960, 24));
}

// Without the app's clock every mode is the countdown.
static void test_no_clock_is_the_countdown(void) {
    TEST_ASSERT_EQUAL_STRING("Resets in 2h 46m", line(RESET_TIME_TIME, 166, 12, 0));
    TEST_ASSERT_EQUAL_STRING("Resets in 2h 46m", line(RESET_TIME_BOTH, 166, 12, 0));
}

// The app rounds the seconds left to the nearest minute, half up: a reset at
// 10:50:00 is 166 minutes away from 08:03:31 through 08:04:30, then 165.
// Every one of those reads 10:50.
static void test_rounds_to_the_minute(void) {
    TEST_ASSERT_EQUAL_STRING("Resets at 10:50", line(RESET_TIME_TIME, 166, 24, SAT_0804 - 29));
    TEST_ASSERT_EQUAL_STRING("Resets at 10:50", line(RESET_TIME_TIME, 166, 24, SAT_0804 + 29));
    TEST_ASSERT_EQUAL_STRING("Resets at 10:50", line(RESET_TIME_TIME, 166, 24, SAT_0804 + 30));
    TEST_ASSERT_EQUAL_STRING("Resets at 10:50", line(RESET_TIME_TIME, 165, 24, SAT_0804 + 31));
}

// A daylight-saving change before the reset moves its wall clock: to summer
// time an hour on, back to winter time an hour back. The countdown doesn't.
static void test_shift(void) {
    TEST_ASSERT_EQUAL_STRING("Resets 3d 20h (Wed 5:04am)", line(RESET_TIME_BOTH, 5520, 12, SAT_0804, 60));
    TEST_ASSERT_EQUAL_STRING("Resets Wed 3:04am", line(RESET_TIME_TIME, 5520, 12, SAT_0804, -60));
    TEST_ASSERT_EQUAL_STRING("Resets in 3d 20h", line(RESET_TIME_COUNTDOWN, 5520, 12, SAT_0804, 60));
}

static int ten_each(const char* s, void*) { return 10 * (int)strlen(s); }

// Every glyph 10 px, a 7 twice that.
static int wide_seven(const char* s, void*) {
    int w = 0;
    for (; *s; s++) w += *s == '7' ? 20 : 10;
    return w;
}

static void expect_fit(ResetTimeMode mode, int fmt, bool day, int glyphs) {
    TEST_ASSERT_TRUE(reset_time_fits(mode, fmt, day, ten_each, nullptr, glyphs * 10));
    TEST_ASSERT_FALSE(reset_time_fits(mode, fmt, day, ten_each, nullptr, glyphs * 10 - 1));
}

// The widest line of each mode and form decides, whatever the reset.
static void test_fits_the_widest_line(void) {
    TEST_ASSERT_TRUE(reset_time_fits(RESET_TIME_COUNTDOWN, 12, true, ten_each, nullptr, 0));
    expect_fit(RESET_TIME_BOTH, 12, true, 27);     // "Resets 7d 23h (Wed 10:00pm)"
    expect_fit(RESET_TIME_BOTH, 12, false, 24);    // "Resets 23h 59m (10:00pm)"
    expect_fit(RESET_TIME_BOTH, 24, true, 25);     // "Resets 7d 23h (Wed 23:00)"
    expect_fit(RESET_TIME_BOTH, 24, false, 22);    // "Resets 23h 59m (23:00)"
    expect_fit(RESET_TIME_TIME, 12, true, 18);    // "Resets Wed 10:00pm"
    expect_fit(RESET_TIME_TIME, 12, false, 17);   // "Resets at 10:00pm"
    expect_fit(RESET_TIME_TIME, 24, true, 16);    // "Resets Wed 23:00"
    expect_fit(RESET_TIME_TIME, 24, false, 15);   // "Resets at 23:00"
}

// Too narrow for Both, a line keeps its time and drops the countdown; too
// narrow for that, the countdown.
static void test_shown_falls_back_to_the_clock(void) {
    TEST_ASSERT_EQUAL(RESET_TIME_BOTH, reset_time_shown(RESET_TIME_BOTH, 12, true, ten_each, nullptr, 270));
    TEST_ASSERT_EQUAL(RESET_TIME_TIME, reset_time_shown(RESET_TIME_BOTH, 12, true, ten_each, nullptr, 269));
    TEST_ASSERT_EQUAL(RESET_TIME_BOTH, reset_time_shown(RESET_TIME_BOTH, 12, false, ten_each, nullptr, 269));
    TEST_ASSERT_EQUAL(RESET_TIME_TIME, reset_time_shown(RESET_TIME_BOTH, 12, true, ten_each, nullptr, 180));
    TEST_ASSERT_EQUAL(RESET_TIME_COUNTDOWN, reset_time_shown(RESET_TIME_BOTH, 12, true, ten_each, nullptr, 179));
    TEST_ASSERT_EQUAL(RESET_TIME_COUNTDOWN, reset_time_shown(RESET_TIME_TIME, 12, true, ten_each, nullptr, 179));
    TEST_ASSERT_EQUAL(RESET_TIME_COUNTDOWN, reset_time_shown(RESET_TIME_COUNTDOWN, 12, false, ten_each, nullptr, 999));
}

// Every glyph 10 px, a 9 twice that.
static int wide_nine(const char* s, void*) {
    int w = 0;
    for (; *s; s++) w += *s == '9' ? 20 : 10;
    return w;
}

// Each position takes the widest digit it can really hold: "Resets 7d 17h
// (Wed 17:07)" has four 7s (days 1-7, the hours' units, the clock's hours
// and minutes' units; a minute's tens is 0-5).
static void test_fits_takes_the_widest_digits(void) {
    TEST_ASSERT_TRUE(reset_time_fits(RESET_TIME_BOTH, 24, true, wide_seven, nullptr, 290));
    TEST_ASSERT_FALSE(reset_time_fits(RESET_TIME_BOTH, 24, true, wide_seven, nullptr, 289));
}

// A 12-hour clock's hours are 10-12 at their widest, never 19: "Resets 7d
// 19h (Wed 10:09pm)" has two 9s, the countdown's hours and the minutes' units.
static void test_fits_takes_only_real_hours(void) {
    TEST_ASSERT_TRUE(reset_time_fits(RESET_TIME_BOTH, 12, true, wide_nine, nullptr, 290));
    TEST_ASSERT_FALSE(reset_time_fits(RESET_TIME_BOTH, 12, true, wide_nine, nullptr, 289));
}

// Every glyph 10 px, a 0 twice that (Styrene's widest digit).
static int wide_zero(const char* s, void*) {
    int w = 0;
    for (; *s; s++) w += *s == '0' ? 20 : 10;
    return w;
}

// The 24-hour clock pads its hours: "Resets 7d 10h (Wed 00:00)" has five 0s.
static void test_fits_takes_padded_hours(void) {
    TEST_ASSERT_TRUE(reset_time_fits(RESET_TIME_BOTH, 24, true, wide_zero, nullptr, 300));
    TEST_ASSERT_FALSE(reset_time_fits(RESET_TIME_BOTH, 24, true, wide_zero, nullptr, 299));
}

// What a label beside the line has to clear: the widest line of the mode
// and form, the countdown's too (which always fits, so fits never measures
// it). With a 7 twice as wide, "Resets in 7d 17h" a day or more out and
// "Resets in 17h 17m" under a day; the other modes agree with fits.
static void test_widest(void) {
    TEST_ASSERT_EQUAL_INT(180, reset_time_widest(RESET_TIME_COUNTDOWN, 12, true, wide_seven, nullptr));
    TEST_ASSERT_EQUAL_INT(190, reset_time_widest(RESET_TIME_COUNTDOWN, 24, false, wide_seven, nullptr));
    TEST_ASSERT_EQUAL_INT(160, reset_time_widest(RESET_TIME_COUNTDOWN, 12, true, ten_each, nullptr));
    TEST_ASSERT_EQUAL_INT(270, reset_time_widest(RESET_TIME_BOTH, 12, true, ten_each, nullptr));
    TEST_ASSERT_EQUAL_INT(150, reset_time_widest(RESET_TIME_TIME, 24, false, ten_each, nullptr));
    TEST_ASSERT_EQUAL_INT(290, reset_time_widest(RESET_TIME_BOTH, 24, true, wide_seven, nullptr));
}

// Due or past (a poll missed the reset): the clock would only echo the
// current minute, so every mode counts down.
static void test_due_is_the_countdown(void) {
    TEST_ASSERT_EQUAL_STRING("Resets in 0m", line(RESET_TIME_TIME, 0, 12));
    TEST_ASSERT_EQUAL_STRING("Resets in 0m", line(RESET_TIME_BOTH, 0, 24));
}

// 2:10:00 on the board and 2:09:59 from the app: the clock doesn't go back.
static void test_the_clock_waits_for_the_app(void) {
    TEST_ASSERT_EQUAL(SAT_0804, clock_steady(SAT_0804 - 1, SAT_0804));
    TEST_ASSERT_EQUAL(SAT_0804, clock_steady(SAT_0804 - 3, SAT_0804));
    TEST_ASSERT_EQUAL(SAT_0804, clock_steady(SAT_0804, SAT_0804));
    TEST_ASSERT_EQUAL(SAT_0804 + 1, clock_steady(SAT_0804 + 1, SAT_0804));
    TEST_ASSERT_EQUAL(SAT_0804 - 4, clock_steady(SAT_0804 - 4, SAT_0804));
    TEST_ASSERT_EQUAL(SAT_0804 - 3600, clock_steady(SAT_0804 - 3600, SAT_0804));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_the_clock_waits_for_the_app);
    RUN_TEST(test_mode_clamp);
    RUN_TEST(test_countdown);
    RUN_TEST(test_clock);
    RUN_TEST(test_both);
    RUN_TEST(test_no_clock_is_the_countdown);
    RUN_TEST(test_rounds_to_the_minute);
    RUN_TEST(test_shift);
    RUN_TEST(test_fits_the_widest_line);
    RUN_TEST(test_shown_falls_back_to_the_clock);
    RUN_TEST(test_fits_takes_the_widest_digits);
    RUN_TEST(test_fits_takes_only_real_hours);
    RUN_TEST(test_fits_takes_padded_hours);
    RUN_TEST(test_due_is_the_countdown);
    RUN_TEST(test_widest);
    return UNITY_END();
}
