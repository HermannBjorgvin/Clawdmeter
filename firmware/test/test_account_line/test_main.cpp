// account_line: when the account's name takes the status line (a moment
// after a switch, the reminder every third verb shown) and how it fits.
//   pio test -d firmware -e native -f test_account_line
#include <unity.h>
#include <stdint.h>
#include "account_line.h"

void setUp(void) {}
void tearDown(void) {}

static const char* GLYPH = "\xE2\x9C\xBB";   // a spinner frame
static const uint32_t VERB_MS = 8000;

// 10 px a character (UTF-8 continuation bytes don't count).
static int32_t width(const char* text, void*) {
    int32_t w = 0;
    for (const char* p = text; *p; p++)
        if ((*p & 0xC0) != 0x80) w += 10;
    return w;
}

static void test_no_moment_at_boot(void) {
    AccountMoments m = {};
    for (uint32_t t = 0; t < ACCOUNT_SHOW_MS + 10; t += 500) TEST_ASSERT_FALSE(account_moment_on(&m, t));
}

static void test_a_moment_lasts_its_time(void) {
    AccountMoments m = {};
    account_moment_start(&m, 10000);
    TEST_ASSERT_TRUE(account_moment_on(&m, 10000));
    TEST_ASSERT_TRUE(account_moment_on(&m, 10000 + ACCOUNT_SHOW_MS - 1));
    TEST_ASSERT_FALSE(account_moment_on(&m, 10000 + ACCOUNT_SHOW_MS));
    // Once over, the clock coming round to the same value doesn't bring it back.
    TEST_ASSERT_FALSE(account_moment_on(&m, 10000 + 0x80000000u));
    TEST_ASSERT_FALSE(account_moment_on(&m, 10000));
}

static void test_a_moment_across_the_wrap(void) {
    AccountMoments m = {};
    account_moment_start(&m, 0xFFFFFC00u);
    TEST_ASSERT_TRUE(account_moment_on(&m, 0x00000100u));
    TEST_ASSERT_FALSE(account_moment_on(&m, 0x00000C00u));
}

static void test_every_third_verb_shown(void) {
    AccountMoments m = {};
    uint32_t t = 0;
    for (int round = 0; round < 3; round++) {
        TEST_ASSERT_FALSE(account_verb_turn(&m, t += VERB_MS, true));
        TEST_ASSERT_FALSE(account_verb_turn(&m, t += VERB_MS, true));
        TEST_ASSERT_TRUE(account_verb_turn(&m, t += VERB_MS, true));
        TEST_ASSERT_TRUE(account_moment_on(&m, t));
        // The next verb waits for the moment to end, then counts as the first.
        TEST_ASSERT_EQUAL_UINT32(t + ACCOUNT_SHOW_MS, account_verb_start(t, VERB_MS) + VERB_MS);
        t += ACCOUNT_SHOW_MS - VERB_MS;
    }
}

static void test_verbs_not_shown_dont_count(void) {
    AccountMoments m = {};
    uint32_t t = 0;
    // Stale, waiting or just connected: the line shows something else.
    for (int i = 0; i < 7; i++) TEST_ASSERT_FALSE(account_verb_turn(&m, t += VERB_MS, false));
    TEST_ASSERT_FALSE(account_moment_on(&m, t));
    TEST_ASSERT_FALSE(account_verb_turn(&m, t += VERB_MS, true));
    TEST_ASSERT_FALSE(account_verb_turn(&m, t += VERB_MS, true));
    TEST_ASSERT_TRUE(account_verb_turn(&m, t += VERB_MS, true));
}

static void test_verbs_under_a_switch_dont_count(void) {
    AccountMoments m = {};
    TEST_ASSERT_FALSE(account_verb_turn(&m, 1000, true));
    TEST_ASSERT_FALSE(account_verb_turn(&m, 2000, true));
    account_moment_start(&m, 2500);               // a switch, named now
    TEST_ASSERT_FALSE(account_verb_turn(&m, 4000, true));   // under the name
    TEST_ASSERT_FALSE(account_verb_turn(&m, 6000, true));   // first after it
    TEST_ASSERT_FALSE(account_verb_turn(&m, 8000, true));
    TEST_ASSERT_TRUE(account_verb_turn(&m, 10000, true));
}

static void test_fast_verbs_start_now(void) {
    TEST_ASSERT_EQUAL_UINT32(5000, account_verb_start(5000, ACCOUNT_SHOW_MS));
    TEST_ASSERT_EQUAL_UINT32(5000, account_verb_start(5000, 2000));
}

static void fit(char* out, const char* name, bool auto_mode, int32_t chars) {
    account_fit(out, 40, name, auto_mode, GLYPH, chars * 10, width, nullptr);
}

static void test_fit_whole(void) {
    char out[40];
    // "✻ Auto: ~/.claude-personal" is 26 characters.
    fit(out, "~/.claude-personal", true, 26);
    TEST_ASSERT_EQUAL_STRING("Auto: ~/.claude-personal", out);
    fit(out, "~/.claude-personal", false, 26);
    TEST_ASSERT_EQUAL_STRING("~/.claude-personal", out);
}

static void test_fit_keeps_the_end(void) {
    char out[40];
    fit(out, "~/.claude-personal", true, 20);
    TEST_ASSERT_EQUAL_STRING("Auto: \xE2\x80\xA6" "de-personal", out);
    fit(out, "~/.claude-personal", false, 13);
    TEST_ASSERT_EQUAL_STRING("\xE2\x80\xA6" "e-personal", out);
}

static void test_fit_drops_auto_under_six(void) {
    char out[40];
    // "✻ Auto: …" leaves 5 of 14 for the name: the name alone keeps 11.
    fit(out, "~/.claude-personal", true, 14);
    TEST_ASSERT_EQUAL_STRING("\xE2\x80\xA6" "de-personal", out);
    // Six exactly keeps it.
    fit(out, "~/.claude-personal", true, 15);
    TEST_ASSERT_EQUAL_STRING("Auto: \xE2\x80\xA6" "rsonal", out);
    // A shorter name has to fit whole beside "Auto: ".
    fit(out, "~/.x", true, 12);
    TEST_ASSERT_EQUAL_STRING("Auto: ~/.x", out);
    fit(out, "~/.x", true, 11);
    TEST_ASSERT_EQUAL_STRING("~/.x", out);
}

static void test_fit_no_name(void) {
    char out[40] = "stale";
    fit(out, "", true, 26);
    TEST_ASSERT_EQUAL_STRING("", out);
    account_fit(out, 40, nullptr, false, GLYPH, 260, width, nullptr);
    TEST_ASSERT_EQUAL_STRING("", out);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_no_moment_at_boot);
    RUN_TEST(test_a_moment_lasts_its_time);
    RUN_TEST(test_a_moment_across_the_wrap);
    RUN_TEST(test_every_third_verb_shown);
    RUN_TEST(test_verbs_not_shown_dont_count);
    RUN_TEST(test_verbs_under_a_switch_dont_count);
    RUN_TEST(test_fast_verbs_start_now);
    RUN_TEST(test_fit_whole);
    RUN_TEST(test_fit_keeps_the_end);
    RUN_TEST(test_fit_drops_auto_under_six);
    RUN_TEST(test_fit_no_name);
    return UNITY_END();
}
