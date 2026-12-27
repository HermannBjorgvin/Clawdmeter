// round_facts: what the two rings and two columns of a round panel say for every
// kind of account, how the minutes go on between two payloads, and that nothing
// unknown ever becomes a zero.
//   pio test -d firmware -e native -f test_round_facts
#include <unity.h>
#include <initializer_list>
#include <string.h>
#include "payload.h"
#include "round_facts.h"

void setUp(void) {}
void tearDown(void) {}

static const RoundSettings PLAIN = { true, RESET_TIME_COUNTDOWN };
static RoundFacts of(const char* json, uint32_t since_ms = 0, bool live = true, RoundSettings s = PLAIN) {
    UsageData d;
    memset(&d, 0, sizeof(d));
    TEST_ASSERT_TRUE(payload_parse(json, &d, nullptr));
    RoundFacts f;
    round_facts(&d, since_ms, live, s, &f);
    return f;
}
static void says(const RoundColumn& c, const char* label, const char* number, const char* under) {
    TEST_ASSERT_EQUAL_STRING(label, c.label);
    TEST_ASSERT_EQUAL_STRING(number, c.number);
    TEST_ASSERT_EQUAL_STRING(under, c.under);
}
#define EPOCH "1785480660"             // 6:51 in the morning

static void test_session_and_week(void) {
    const RoundFacts f = of("{\"s\":42,\"sr\":125,\"w\":57,\"wr\":5220,\"wf\":22,\"t\":" EPOCH ",\"tf\":12,\"ok\":true}");
    TEST_ASSERT_EQUAL(2, f.columns);
    says(f.column[0], "Session", "42%", "2h 5m left");
    says(f.column[1], "Week", "57%", "3d 15h left");
    TEST_ASSERT_EQUAL_STRING("6:51 AM", f.rings.clock);
    TEST_ASSERT_EQUAL(42, f.rings.used[0]);
    TEST_ASSERT_EQUAL(22, f.rings.fable);
    TEST_ASSERT_FLOAT_WITHIN(.1f, 58.3f, f.rings.pace[0]);
    TEST_ASSERT_EQUAL(1, f.rings.level[0]);
    TEST_ASSERT_EQUAL(2, f.rings.level[1]);            // 57 of 48.2
    TEST_ASSERT_FALSE(f.rings.stale);
}
static void test_the_minutes_and_the_clock_go_on(void) {
    const char* const p = "{\"s\":42,\"sr\":125,\"w\":57,\"wr\":5220,\"t\":" EPOCH ",\"tf\":24,\"ok\":true}";
    RoundFacts f = of(p, 10 * 60000);
    says(f.column[0], "Session", "42%", "1h 55m left");
    TEST_ASSERT_EQUAL_STRING("7:01", f.rings.clock);
    f = of(p, 500 * 60000, false);
    says(f.column[0], "Session", "42%", "0m left");
    TEST_ASSERT_TRUE(f.rings.stale);
}
static void test_a_window_that_has_not_started(void) {
    const RoundFacts f = of("{\"s\":0,\"sr\":-1,\"w\":57,\"wr\":-1,\"ok\":true}");
    says(f.column[0], "Session", "0%", "Not started");
    says(f.column[1], "Week", "57%", "");
    TEST_ASSERT_EQUAL_FLOAT(-1, f.rings.pace[0]);
    TEST_ASSERT_EQUAL(-1, f.rings.fable);              // not sent: no strip, not one of 0
    TEST_ASSERT_EQUAL_STRING("", f.rings.clock);
}
static void test_no_numbers_yet(void) {
    RoundFacts f;
    round_facts(nullptr, 0, false, PLAIN, &f);
    TEST_ASSERT_EQUAL(2, f.columns);
    says(f.column[0], "Session", "", "");
    says(f.column[1], "Week", "", "");
    TEST_ASSERT_EQUAL(-1, f.rings.fable);
    TEST_ASSERT_FALSE(f.rings.stale);
}
static void test_only_a_week(void) {
    const RoundFacts f = of("{\"s\":0,\"sr\":-1,\"w\":31,\"wr\":1500,\"acct\":\"week\",\"ok\":true}");
    TEST_ASSERT_EQUAL(1, f.columns);
    says(f.column[0], "Week", "31%", "1d 1h left");
    TEST_ASSERT_EQUAL(1, f.rings.none);                // no session ring
    TEST_ASSERT_EQUAL(31, f.rings.used[1]);
}
static void test_codex(void) {
    RoundFacts f = of("{\"pv\":\"codex\",\"s\":38,\"sr\":192,\"w\":21,\"wr\":7320,\"wf\":9,\"ok\":true}");
    TEST_ASSERT_EQUAL(ROUND_CODEX, f.look);
    says(f.column[0], "Codex", "38%", "3h 12m left");
    says(f.column[1], "Week", "21%", "5d 2h left");
    TEST_ASSERT_EQUAL(-1, f.rings.fable);
    f = of("{\"pv\":\"codex\",\"acct\":\"week\",\"s\":0,\"sr\":-1,\"w\":21,\"wr\":7320,\"rc\":3,\"rx\":[\"Jan 3\",\"Jan 9\"],\"ok\":true}");
    TEST_ASSERT_EQUAL(2, f.columns);
    says(f.column[0], "Codex", "21%", "5d 2h left");
    says(f.column[1], "Resets", "3", "next Jan 3");
    f = of("{\"pv\":\"codex\",\"acct\":\"week\",\"s\":0,\"sr\":-1,\"w\":21,\"wr\":7320,\"ok\":true}");
    TEST_ASSERT_EQUAL_MESSAGE(1, f.columns, "a count nobody sent was shown");
}
static void test_spending(void) {
    const RoundFacts f = of("{\"s\":34,\"acct\":\"ent\",\"tp\":61,\"pd\":30,\"rd\":\"Jan 1\",\"ok\":true}");
    TEST_ASSERT_EQUAL(ROUND_SPEND, f.look);
    says(f.column[0], "Spend", "34%", "Under pace");
    says(f.column[1], "Period", "61%", "Resets Jan 1");
    TEST_ASSERT_EQUAL(1, f.column[0].under_pace);
    TEST_ASSERT_EQUAL_FLOAT(61, f.rings.pace[0]);
}
static void test_reset_times(void) {
    const char* const p = "{\"s\":42,\"sr\":125,\"w\":57,\"wr\":5220,\"t\":" EPOCH ",\"tf\":12,\"ok\":true}";
    for (ResetTimeMode m : { RESET_TIME_TIME, RESET_TIME_BOTH }) {       // no room for both
        const RoundFacts f = of(p, 0, true, { true, m });
        TEST_ASSERT_EQUAL_STRING("at 8:56am", f.column[0].under);
        TEST_ASSERT_NOT_NULL(strstr(f.column[1].under, "9:51pm"));
    }
}
static void test_without_the_pace_marker(void) {
    const RoundFacts f = of("{\"s\":85,\"sr\":10,\"w\":49,\"wr\":9000,\"ok\":true}", 0, true, { false, RESET_TIME_COUNTDOWN });
    TEST_ASSERT_EQUAL_FLOAT(-1, f.rings.pace[0]);
    TEST_ASSERT_EQUAL(3, f.rings.level[0]);
    TEST_ASSERT_EQUAL(1, f.rings.level[1]);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_session_and_week);
    RUN_TEST(test_the_minutes_and_the_clock_go_on);
    RUN_TEST(test_a_window_that_has_not_started);
    RUN_TEST(test_no_numbers_yet);
    RUN_TEST(test_only_a_week);
    RUN_TEST(test_codex);
    RUN_TEST(test_spending);
    RUN_TEST(test_reset_times);
    RUN_TEST(test_without_the_pace_marker);
    return UNITY_END();
}
