// display_sleep: when the panel goes dark on its own (`ds`, `qs`/`qe`).
//   pio test -d firmware -e native -f test_display_sleep
#include <unity.h>
#include "display_sleep.h"
#include "idle_cfg.h"

void setUp(void) {}
void tearDown(void) {}

static void test_mode_clamp(void) {
    TEST_ASSERT_EQUAL(DISPLAY_SLEEP_OFF, display_sleep_mode_clamp(0));
    TEST_ASSERT_EQUAL(DISPLAY_SLEEP_QUIET_HOURS, display_sleep_mode_clamp(1));
    TEST_ASSERT_EQUAL(DISPLAY_SLEEP_WITH_COMPUTER, display_sleep_mode_clamp(2));
    TEST_ASSERT_EQUAL(DISPLAY_SLEEP_OFF, display_sleep_mode_clamp(3));
    TEST_ASSERT_EQUAL(DISPLAY_SLEEP_OFF, display_sleep_mode_clamp(-1));
}

// 23:00 to 07:00, told at 22:00: they begin in 60 minutes and end in 540.
static const QuietHours NIGHT = { 60, 540 };

static void test_quiet_hours_count_down(void) {
    TEST_ASSERT_FALSE(quiet_hours_running(NIGHT, 0));
    TEST_ASSERT_FALSE(quiet_hours_running(NIGHT, 59));     // 22:59
    TEST_ASSERT_TRUE(quiet_hours_running(NIGHT, 60));      // 23:00, the first quiet minute
    TEST_ASSERT_TRUE(quiet_hours_running(NIGHT, 539));     // 06:59
    TEST_ASSERT_FALSE(quiet_hours_running(NIGHT, 540));    // 07:00, the first minute after
}

static void test_quiet_hours_repeat_daily(void) {
    for (uint32_t day = 1; day <= 60; day++) {
        const uint32_t d = day * QUIET_DAY_MIN;
        TEST_ASSERT_FALSE(quiet_hours_running(NIGHT, d + 59));
        TEST_ASSERT_TRUE(quiet_hours_running(NIGHT, d + 60));
        TEST_ASSERT_TRUE(quiet_hours_running(NIGHT, d + 539));
        TEST_ASSERT_FALSE(quiet_hours_running(NIGHT, d + 540));
    }
}

static void test_quiet_hours_told_while_running(void) {
    // Told at 23:00 sharp: they end in 480, and next begin a whole day on.
    const QuietHours at_start = { QUIET_DAY_MIN, 480 };
    TEST_ASSERT_TRUE(quiet_hours_running(at_start, 0));
    TEST_ASSERT_FALSE(quiet_hours_running(at_start, 480));
    // Told at 07:00 sharp: they have just ended.
    const QuietHours at_end = { 960, QUIET_DAY_MIN };
    TEST_ASSERT_FALSE(quiet_hours_running(at_end, 0));
    TEST_ASSERT_TRUE(quiet_hours_running(at_end, 960));
}

static void test_quiet_hours_within_one_day(void) {
    // 13:00 to 14:00, told at 12:00.
    const QuietHours nap = { 60, 120 };
    TEST_ASSERT_FALSE(quiet_hours_running(nap, 30));
    TEST_ASSERT_TRUE(quiet_hours_running(nap, 90));
    TEST_ASSERT_FALSE(quiet_hours_running(nap, 120));
}

static void test_quiet_hours_unknown(void) {
    TEST_ASSERT_FALSE(quiet_hours_running(QuietHours{ 0, 0 }, 0));
    TEST_ASSERT_FALSE(quiet_hours_running(QuietHours{ 0, 0 }, 600));
    const QuietHours none = quiet_hours_clamp(60, 0);
    TEST_ASSERT_EQUAL_INT(0, none.begins_in_min);
    TEST_ASSERT_EQUAL_INT(0, quiet_hours_clamp(60, QUIET_DAY_MIN + 1).begins_in_min);
    TEST_ASSERT_EQUAL_INT(0, quiet_hours_clamp(-5, 60).begins_in_min);
    TEST_ASSERT_EQUAL_INT(QUIET_DAY_MIN, quiet_hours_clamp(QUIET_DAY_MIN, 1).begins_in_min);
    // The same moment for both is no quiet hours.
    TEST_ASSERT_FALSE(quiet_hours_running(QuietHours{ 300, 300 }, 0));
    TEST_ASSERT_FALSE(quiet_hours_running(QuietHours{ 300, 300 }, 300));
}

// Plugged in, nothing touched for hours, the computer there.
static DisplaySleepInputs plugged_in(DisplaySleepMode mode) {
    return DisplaySleepInputs{ mode, false, 0, 6UL * 3600UL * 1000UL, false, true, 0 };
}

static void test_off_keeps_the_idle_timeout_only(void) {
    DisplaySleepInputs in = plugged_in(DISPLAY_SLEEP_OFF);
    in.quiet_hours = true;          // not this mode's business
    in.computer_linked = false;
    in.computer_gone_ms = 10 * SLEEP_COMPUTER_GONE_MS;
    TEST_ASSERT_FALSE(display_sleep_wanted(&in));
    // On battery the timeout runs as it always did.
    in.idle_timeout_applies = true;
    in.idle_ms = IDLE_TIMEOUT_MS - 1;
    TEST_ASSERT_FALSE(display_sleep_wanted(&in));
    in.idle_ms = IDLE_TIMEOUT_MS;
    TEST_ASSERT_TRUE(display_sleep_wanted(&in));
}

static void test_quiet_hours_darken_whatever_the_computer_does(void) {
    DisplaySleepInputs in = plugged_in(DISPLAY_SLEEP_QUIET_HOURS);
    TEST_ASSERT_FALSE(display_sleep_wanted(&in));   // outside them
    in.quiet_hours = true;
    TEST_ASSERT_TRUE(display_sleep_wanted(&in));
    in.idle_ms = 0;                                 // a prompt or an alert just came
    TEST_ASSERT_TRUE(display_sleep_wanted(&in));
}

static void test_a_touch_lights_a_dark_panel_for_a_moment(void) {
    DisplaySleepInputs in = plugged_in(DISPLAY_SLEEP_QUIET_HOURS);
    in.quiet_hours = true;
    in.input_idle_ms = 0;
    TEST_ASSERT_FALSE(display_sleep_wanted(&in));
    in.input_idle_ms = SLEEP_PEEK_MS - 1;
    TEST_ASSERT_FALSE(display_sleep_wanted(&in));
    in.input_idle_ms = SLEEP_PEEK_MS;
    TEST_ASSERT_TRUE(display_sleep_wanted(&in));

    in = plugged_in(DISPLAY_SLEEP_WITH_COMPUTER);
    in.computer_linked = false;
    in.computer_gone_ms = SLEEP_COMPUTER_GONE_MS;
    in.input_idle_ms = SLEEP_PEEK_MS - 1;
    TEST_ASSERT_FALSE(display_sleep_wanted(&in));
    in.input_idle_ms = SLEEP_PEEK_MS;
    TEST_ASSERT_TRUE(display_sleep_wanted(&in));
}

static void test_with_computer_follows_the_link(void) {
    DisplaySleepInputs in = plugged_in(DISPLAY_SLEEP_WITH_COMPUTER);
    in.quiet_hours = true;                          // not this mode's business
    TEST_ASSERT_FALSE(display_sleep_wanted(&in));   // linked
    in.computer_linked = false;
    in.computer_gone_ms = SLEEP_COMPUTER_GONE_MS - 1;
    TEST_ASSERT_FALSE(display_sleep_wanted(&in));   // a reconnect, a restart
    in.computer_gone_ms = SLEEP_COMPUTER_GONE_MS;
    TEST_ASSERT_TRUE(display_sleep_wanted(&in));
    in.computer_linked = true;                      // back
    TEST_ASSERT_FALSE(display_sleep_wanted(&in));
}

static void test_the_idle_timeout_still_runs_under_either(void) {
    const DisplaySleepMode modes[] = { DISPLAY_SLEEP_QUIET_HOURS, DISPLAY_SLEEP_WITH_COMPUTER };
    for (DisplaySleepMode mode : modes) {
        DisplaySleepInputs in = plugged_in(mode);
        in.idle_timeout_applies = true;
        in.idle_ms = IDLE_TIMEOUT_MS;
        TEST_ASSERT_TRUE(display_sleep_wanted(&in));
        in.idle_ms = 0;
        TEST_ASSERT_FALSE(display_sleep_wanted(&in));
    }
}

// Its question is answered on the board within seconds, whatever the mode.
static void test_an_update_screen_keeps_the_panel_lit(void) {
    DisplaySleepInputs in = plugged_in(DISPLAY_SLEEP_QUIET_HOURS);
    in.quiet_hours = true;
    in.update_on_screen = true;
    TEST_ASSERT_FALSE(display_sleep_wanted(&in));

    in = plugged_in(DISPLAY_SLEEP_WITH_COMPUTER);
    in.computer_linked = false;
    in.computer_gone_ms = SLEEP_COMPUTER_GONE_MS;
    in.update_on_screen = true;
    TEST_ASSERT_FALSE(display_sleep_wanted(&in));

    in = plugged_in(DISPLAY_SLEEP_OFF);
    in.idle_timeout_applies = true;
    in.idle_ms = IDLE_TIMEOUT_MS;
    in.update_on_screen = true;
    TEST_ASSERT_FALSE(display_sleep_wanted(&in));
    in.update_on_screen = false;
    TEST_ASSERT_TRUE(display_sleep_wanted(&in));
}

static void test_the_quiet_hours_next(void) {
    int begins = 0, ends = 0;
    TEST_ASSERT_TRUE(quiet_hours_next(NIGHT, 10, &begins, &ends));                // 22:10
    TEST_ASSERT_EQUAL_INT(50, begins);
    TEST_ASSERT_EQUAL_INT(530, ends);
    TEST_ASSERT_TRUE(quiet_hours_next(NIGHT, 61 + QUIET_DAY_MIN, &begins, &ends)); // 23:01 a day later: tomorrow again
    TEST_ASSERT_EQUAL_INT(QUIET_DAY_MIN - 1, begins);
    TEST_ASSERT_EQUAL_INT(479, ends);
    TEST_ASSERT_FALSE(quiet_hours_next(QuietHours{0, 0}, 0, &begins, &ends));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_the_quiet_hours_next);
    RUN_TEST(test_mode_clamp);
    RUN_TEST(test_quiet_hours_count_down);
    RUN_TEST(test_quiet_hours_repeat_daily);
    RUN_TEST(test_quiet_hours_told_while_running);
    RUN_TEST(test_quiet_hours_within_one_day);
    RUN_TEST(test_quiet_hours_unknown);
    RUN_TEST(test_off_keeps_the_idle_timeout_only);
    RUN_TEST(test_quiet_hours_darken_whatever_the_computer_does);
    RUN_TEST(test_a_touch_lights_a_dark_panel_for_a_moment);
    RUN_TEST(test_with_computer_follows_the_link);
    RUN_TEST(test_the_idle_timeout_still_runs_under_either);
    RUN_TEST(test_an_update_screen_keeps_the_panel_lit);
    return UNITY_END();
}
