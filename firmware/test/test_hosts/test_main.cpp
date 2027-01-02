// hosts: which computers may pair, and which one the board follows.
//   pio test -d firmware -e native -f test_hosts
#include <unity.h>
#include "hosts.h"
#include "payload.h"

static HostList l;
static HostControl c;

void setUp(void) {
    l = {};
    host_control_clear(&c);
}
void tearDown(void) {}

static bool feed(int slot, const char* json) {
    UsageData d;
    TEST_ASSERT_TRUE(payload_parse(json, &d, nullptr));
    return host_control_payload(&c, slot, &d);
}

static const char* A = "aa:aa:aa:aa:aa:aa";
static const char* B = "bb:bb:bb:bb:bb:bb";
static const char* C = "cc:cc:cc:cc:cc:cc";
static const char* D = "dd:dd:dd:dd:dd:dd";

static void test_first_computer_pairs_without_opening(void) {
    int slot;
    TEST_ASSERT_EQUAL(HOST_ADDED, host_admit(&l, A, false, &slot));
    TEST_ASSERT_EQUAL(0, slot);
    TEST_ASSERT_EQUAL(HOST_KNOWN, host_admit(&l, A, false, &slot));
    TEST_ASSERT_EQUAL(0, slot);
}

static void test_others_need_pairing_open(void) {
    int slot;
    host_admit(&l, A, false, &slot);
    TEST_ASSERT_EQUAL(HOST_REFUSED_CLOSED, host_admit(&l, B, false, &slot));
    TEST_ASSERT_EQUAL(HOST_NONE, slot);
    TEST_ASSERT_EQUAL(HOST_ADDED, host_admit(&l, B, true, &slot));
    TEST_ASSERT_EQUAL(1, slot);
}

static void test_fourth_is_refused_and_known_ones_stay(void) {
    int slot;
    host_admit(&l, A, true, &slot);
    host_admit(&l, B, true, &slot);
    host_admit(&l, C, true, &slot);
    TEST_ASSERT_EQUAL(HOST_REFUSED_FULL, host_admit(&l, D, true, &slot));
    TEST_ASSERT_EQUAL(HOST_KNOWN, host_admit(&l, B, false, &slot));
    TEST_ASSERT_EQUAL(1, slot);
    TEST_ASSERT_EQUAL(3, host_count(&l));
}

static void test_pairing_closes_for_whoever_paired(void) {
    int slot;
    TEST_ASSERT_TRUE(host_ends_pairing(host_admit(&l, A, true, &slot), true));
    // Removed on the computer and paired again: new keys for a known one.
    TEST_ASSERT_TRUE(host_ends_pairing(host_admit(&l, A, true, &slot), true));
    // It only reconnects while somebody is adding another one.
    TEST_ASSERT_FALSE(host_ends_pairing(host_admit(&l, A, true, &slot), false));
    TEST_ASSERT_TRUE(host_ends_pairing(host_admit(&l, B, true, &slot), true));
    host_admit(&l, C, true, &slot);
    TEST_ASSERT_FALSE(host_ends_pairing(host_admit(&l, D, true, &slot), true));
}

static void test_a_freed_place_is_reused_without_moving_others(void) {
    int slot;
    host_admit(&l, A, true, &slot);
    host_admit(&l, B, true, &slot);
    l.addr[0][0] = '\0';
    TEST_ASSERT_EQUAL(1, host_find(&l, B));
    TEST_ASSERT_EQUAL(HOST_ADDED, host_admit(&l, C, true, &slot));
    TEST_ASSERT_EQUAL(0, slot);
    TEST_ASSERT_EQUAL(HOST_NONE, host_find(&l, ""));
}

static void test_one_computer_keeps_control_across_a_drop(void) {
    host_control_links(&c, 1);
    TEST_ASSERT_TRUE(feed(0, "{\"s\":1,\"ok\":true}"));
    host_control_links(&c, 0);
    TEST_ASSERT_EQUAL(0, c.active);
    host_control_links(&c, 1);
    TEST_ASSERT_EQUAL(0, c.active);
}

static void test_a_new_prompt_takes_control_a_finish_does_not(void) {
    host_control_links(&c, 3);
    TEST_ASSERT_TRUE(feed(0, "{\"s\":1,\"ok\":true}"));
    TEST_ASSERT_FALSE(feed(1, "{\"s\":2,\"ok\":true}"));
    TEST_ASSERT_FALSE(feed(1, "{\"s\":2,\"e\":\"s\",\"es\":1,\"ok\":true}"));
    TEST_ASSERT_TRUE(feed(1, "{\"s\":2,\"e\":\"p\",\"es\":2,\"rp\":1,\"ok\":true}"));
    TEST_ASSERT_TRUE(feed(0, "{\"s\":1,\"e\":\"b\",\"es\":9,\"ok\":true}"));
    // The same event again changes nothing.
    TEST_ASSERT_FALSE(feed(1, "{\"s\":2,\"e\":\"p\",\"es\":2,\"ok\":true}"));
}

static void test_an_event_on_arrival_is_a_baseline(void) {
    host_control_links(&c, 3);
    feed(0, "{\"s\":1,\"ok\":true}");
    TEST_ASSERT_FALSE(feed(1, "{\"s\":2,\"e\":\"p\",\"es\":5,\"ok\":true}"));
    TEST_ASSERT_TRUE(feed(1, "{\"s\":2,\"e\":\"p\",\"es\":6,\"ok\":true}"));
}

static void test_another_account_takes_control(void) {
    host_control_links(&c, 3);
    feed(0, "{\"s\":1,\"an\":\"~/.claude\",\"al\":1,\"ok\":true}");
    // The first account named is a baseline.
    TEST_ASSERT_FALSE(feed(1, "{\"s\":2,\"an\":\"~/.claude\",\"al\":1,\"ok\":true}"));
    TEST_ASSERT_TRUE(feed(1, "{\"s\":9,\"an\":\"~/.codex\",\"pv\":\"codex\",\"rp\":1,\"ok\":true}"));
    TEST_ASSERT_FALSE(feed(0, "{\"s\":1,\"an\":\"~/.claude\",\"al\":1,\"ok\":true}"));
    // The same account, now chosen instead of the most recent.
    TEST_ASSERT_TRUE(feed(0, "{\"s\":1,\"an\":\"~/.claude\",\"rp\":1,\"ok\":true}"));
}

static void test_an_account_changed_while_away_does_not(void) {
    host_control_links(&c, 3);
    feed(0, "{\"s\":1,\"an\":\"~/.claude\",\"ok\":true}");
    feed(1, "{\"s\":2,\"an\":\"~/.claude\",\"ok\":true}");
    host_control_links(&c, 1);
    host_control_links(&c, 3);
    TEST_ASSERT_FALSE(feed(1, "{\"s\":9,\"an\":\"~/.codex\",\"ok\":true}"));
}

static void test_a_changed_setting_takes_control(void) {
    host_control_links(&c, 3);
    feed(0, "{\"s\":1,\"lv\":3,\"ok\":true}");
    TEST_ASSERT_FALSE(feed(1, "{\"s\":2,\"lv\":3,\"k1\":1,\"t\":100,\"qs\":60,\"qe\":90,\"ok\":true}"));
    // Numbers, the time and the countdown to the quiet hours aren't settings.
    TEST_ASSERT_FALSE(feed(1, "{\"s\":9,\"lv\":3,\"k1\":1,\"t\":160,\"qs\":59,\"qe\":89,\"ok\":true}"));
    TEST_ASSERT_FALSE(feed(1, "{\"ok\":false}"));
    TEST_ASSERT_TRUE(feed(1, "{\"s\":9,\"lv\":3,\"k1\":2,\"t\":160,\"rp\":1,\"ok\":true}"));
    TEST_ASSERT_TRUE(feed(0, "{\"s\":1,\"lv\":4,\"rp\":1,\"ok\":true}"));
}

static void test_a_prompt_behind_a_chosen_codex_account_does_not(void) {
    host_control_links(&c, 3);
    feed(0, "{\"s\":1,\"ok\":true}");
    feed(1, "{\"s\":2,\"pv\":\"codex\",\"an\":\"~/.codex\",\"ok\":true}");
    TEST_ASSERT_FALSE(feed(1, "{\"s\":2,\"pv\":\"codex\",\"an\":\"~/.codex\",\"e\":\"p\",\"es\":1,\"ok\":true}"));
    TEST_ASSERT_TRUE(feed(1, "{\"s\":2,\"pv\":\"codex\",\"an\":\"~/.codex\",\"m\":\"Question for you\",\"ok\":true}"));
    feed(0, "{\"s\":1,\"m\":\"1\",\"ok\":true}");
    feed(1, "{\"s\":2,\"pv\":\"codex\",\"an\":\"~/.codex\",\"al\":1,\"ok\":true}");
    feed(0, "{\"s\":1,\"m\":\"1\",\"ok\":true}");
    TEST_ASSERT_TRUE(feed(1, "{\"s\":2,\"pv\":\"codex\",\"an\":\"~/.codex\",\"al\":1,\"e\":\"p\",\"es\":2,\"ok\":true}"));
}

static void test_a_restarted_app_counts_from_one_again(void) {
    host_control_links(&c, 3);
    feed(0, "{\"s\":1,\"ok\":true}");
    feed(1, "{\"s\":2,\"ok\":true}");
    TEST_ASSERT_TRUE(feed(1, "{\"s\":2,\"e\":\"p\",\"es\":1,\"ok\":true}"));
    TEST_ASSERT_TRUE(feed(0, "{\"s\":1,\"m\":\"1\",\"ok\":true}"));
    TEST_ASSERT_FALSE(feed(1, "{\"s\":2,\"ok\":true}"));
    TEST_ASSERT_TRUE(feed(1, "{\"s\":2,\"e\":\"p\",\"es\":1,\"ok\":true}"));
}

static void test_an_alert_takes_and_keeps_control(void) {
    host_control_links(&c, 3);
    feed(0, "{\"s\":1,\"ok\":true}");
    TEST_ASSERT_TRUE(feed(1, "{\"s\":2,\"m\":\"Permission needed!\",\"rp\":1,\"ok\":true}"));
    TEST_ASSERT_TRUE(feed(1, "{\"s\":2,\"x\":1,\"rp\":1,\"ok\":true}"));
    TEST_ASSERT_FALSE(feed(0, "{\"s\":1,\"ok\":true}"));
}

static void test_an_alert_without_numbers_keeps_control(void) {
    host_control_links(&c, 3);
    TEST_ASSERT_TRUE(feed(1, "{\"m\":\"Permission needed!\",\"ok\":false}"));
    TEST_ASSERT_FALSE(feed(0, "{\"s\":1,\"ok\":true}"));
}

static void test_no_data_does_not_take_control(void) {
    host_control_links(&c, 3);
    TEST_ASSERT_FALSE(feed(1, "{\"ok\":false}"));
    TEST_ASSERT_TRUE(feed(1, "{\"s\":2,\"ok\":true}"));
}

static void test_a_quiet_computer_gives_way_to_one_with_numbers(void) {
    host_control_links(&c, 3);
    feed(0, "{\"s\":1,\"ok\":true}");
    TEST_ASSERT_FALSE(feed(1, "{\"s\":2,\"ok\":true}"));
    host_control_quiet(&c);
    TEST_ASSERT_FALSE(feed(1, "{\"ok\":false}"));
    TEST_ASSERT_TRUE(feed(1, "{\"s\":2,\"rp\":1,\"ok\":true}"));
    TEST_ASSERT_FALSE(feed(0, "{\"s\":1,\"ok\":true}"));
}

static void test_a_drop_falls_back_to_the_last_in_control(void) {
    host_control_links(&c, 7);
    feed(0, "{\"s\":1,\"ok\":true}");
    feed(1, "{\"s\":1,\"ok\":true}");
    feed(2, "{\"s\":1,\"ok\":true}");
    feed(2, "{\"s\":1,\"e\":\"p\",\"es\":1,\"ok\":true}");
    feed(1, "{\"s\":1,\"e\":\"p\",\"es\":1,\"ok\":true}");
    TEST_ASSERT_EQUAL(1, c.active);
    host_control_links(&c, 5);
    TEST_ASSERT_EQUAL(2, c.active);
    host_control_links(&c, 7);
    TEST_ASSERT_EQUAL(2, c.active);
    host_control_links(&c, 1);
    TEST_ASSERT_EQUAL(0, c.active);
}

static void test_a_short_drop_keeps_the_order_of_control(void) {
    host_control_links(&c, 7);
    feed(0, "{\"s\":1,\"ok\":true}");
    feed(1, "{\"m\":\"1\",\"ok\":true}");
    feed(2, "{\"m\":\"1\",\"ok\":true}");
    host_control_links(&c, 5);
    host_control_links(&c, 7);
    host_control_links(&c, 3);
    TEST_ASSERT_EQUAL(1, c.active);
}

static void test_a_fallback_counts_as_control(void) {
    host_control_links(&c, 7);
    feed(0, "{\"s\":1,\"ok\":true}");
    feed(1, "{\"m\":\"1\",\"ok\":true}");
    feed(2, "{\"m\":\"1\",\"ok\":true}");
    host_control_links(&c, 3);
    host_control_links(&c, 7);
    feed(0, "{\"m\":\"1\",\"ok\":true}");
    host_control_links(&c, 6);
    TEST_ASSERT_EQUAL(1, c.active);
}

static void test_a_fallback_prefers_a_computer_running_the_app(void) {
    host_control_links(&c, 7);
    feed(1, "{\"s\":1,\"ok\":true}");
    feed(2, "{\"s\":1,\"ok\":true}");
    host_control_links(&c, 5);
    TEST_ASSERT_EQUAL(2, c.active);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_first_computer_pairs_without_opening);
    RUN_TEST(test_others_need_pairing_open);
    RUN_TEST(test_fourth_is_refused_and_known_ones_stay);
    RUN_TEST(test_pairing_closes_for_whoever_paired);
    RUN_TEST(test_a_freed_place_is_reused_without_moving_others);
    RUN_TEST(test_one_computer_keeps_control_across_a_drop);
    RUN_TEST(test_a_new_prompt_takes_control_a_finish_does_not);
    RUN_TEST(test_an_event_on_arrival_is_a_baseline);
    RUN_TEST(test_another_account_takes_control);
    RUN_TEST(test_an_account_changed_while_away_does_not);
    RUN_TEST(test_a_changed_setting_takes_control);
    RUN_TEST(test_a_prompt_behind_a_chosen_codex_account_does_not);
    RUN_TEST(test_a_restarted_app_counts_from_one_again);
    RUN_TEST(test_an_alert_takes_and_keeps_control);
    RUN_TEST(test_an_alert_without_numbers_keeps_control);
    RUN_TEST(test_no_data_does_not_take_control);
    RUN_TEST(test_a_quiet_computer_gives_way_to_one_with_numbers);
    RUN_TEST(test_a_drop_falls_back_to_the_last_in_control);
    RUN_TEST(test_a_short_drop_keeps_the_order_of_control);
    RUN_TEST(test_a_fallback_counts_as_control);
    RUN_TEST(test_a_fallback_prefers_a_computer_running_the_app);
    return UNITY_END();
}
