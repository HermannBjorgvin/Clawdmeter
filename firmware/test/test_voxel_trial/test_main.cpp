// voxel_trial: a board that hangs in Voxel World gets out of it by a restart.
//   pio test -d firmware -e native -f test_voxel_trial
#include <unity.h>
#include "voxel/voxel_trial.h"

// What NVS keeps, and a power cut: after so many writes nothing is kept any more.
static bool setting, mark, broken;
static int  writes, left;
static bool kept(bool& what, bool v) {
    if (broken || left == 0) return false;
    if (left > 0) left--;
    writes++;
    what = v;
    return true;
}
static const VoxelTrial::Keep KEEP = {[](bool v) { return kept(setting, v); }, [](bool v) { return kept(mark, v); }};

static VoxelTrial t;
static bool on;
static void restart(void) {
    t = VoxelTrial();
    left = -1;
    on = t.start(KEEP, setting, mark);
}
static void pictures(uint32_t ms) { for (uint32_t i = 0; i < ms; i += 25) { t.begins(); t.picture(25); } }

void setUp(void) { setting = true; mark = broken = false; writes = 0; restart(); }
void tearDown(void) {}

static void test_a_hang_before_the_first_picture(void) {
    TEST_ASSERT_TRUE(on);
    TEST_ASSERT_TRUE(t.begins());
    restart();
    TEST_ASSERT_FALSE(on);
    TEST_ASSERT_FALSE(setting);
    TEST_ASSERT_FALSE(mark);
    restart();                             // and it stays off, until somebody tries again
    TEST_ASSERT_FALSE(on);
    setting = true;
    restart();
    TEST_ASSERT_TRUE(on);
}
static void test_a_hang_at_any_time_in_the_trial(void) {
    for (uint32_t ms = 0; ms < VoxelTrial::TRIAL_MS; ms += 475) {
        setUp();
        pictures(ms);
        t.begins();
        restart();
        TEST_ASSERT_FALSE(on);
    }
}
static void test_after_the_trial_it_stays(void) {
    pictures(VoxelTrial::TRIAL_MS);
    TEST_ASSERT_FALSE(mark);
    TEST_ASSERT_EQUAL(2, writes);
    pictures(60000);
    t.rests();
    TEST_ASSERT_TRUE(t.begins());
    TEST_ASSERT_EQUAL(2, writes);          // one mark a start, not one a trip
    restart();
    TEST_ASSERT_TRUE(on);
}
static void test_every_start_has_its_trial(void) {
    pictures(VoxelTrial::TRIAL_MS);
    restart();
    t.begins();
    TEST_ASSERT_TRUE(mark);
    restart();
    TEST_ASSERT_FALSE(on);
}
static void test_not_on_the_glass_is_no_danger(void) {
    pictures(3000);
    t.rests();                             // back to the meters, or the panel goes dark
    TEST_ASSERT_FALSE(mark);
    restart();
    TEST_ASSERT_TRUE(on);
    pictures(3000);
    t.rests();
    pictures(3000);                        // and up again
    TEST_ASSERT_TRUE(mark);
    pictures(4000);                        // the seconds add up
    TEST_ASSERT_FALSE(mark);
}
static void test_a_gap_is_no_pictures(void) {
    t.begins();
    t.picture(3600000);
    TEST_ASSERT_TRUE(mark);
}
static void test_the_power_goes_while_it_gives_up(void) {
    for (int n = 0; n < 2; n++) {
        setUp();
        t.begins();
        left = n;                          // only so many of its writes are kept
        on = VoxelTrial().start(KEEP, setting, mark);
        TEST_ASSERT_FALSE(on);
        restart();
        TEST_ASSERT_FALSE(on);
        TEST_ASSERT_FALSE(setting);
        TEST_ASSERT_FALSE(mark);
    }
}
static void test_without_a_mark_it_is_not_shown(void) {
    broken = true;
    TEST_ASSERT_FALSE(t.begins());
}
static void test_a_mark_that_will_not_go_is_tried_again(void) {
    pictures(VoxelTrial::TRIAL_MS - 25);
    broken = true;
    pictures(100);
    broken = false;
    pictures(25);
    TEST_ASSERT_FALSE(mark);
}
static void test_a_board_that_has_been_seen_keeps_nothing(void) {
    VoxelTrial seen;
    writes = 0;
    TEST_ASSERT_TRUE(seen.begins());
    seen.picture(25);
    seen.rests();
    TEST_ASSERT_EQUAL(0, writes);
    TEST_ASSERT_FALSE(mark);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_a_hang_before_the_first_picture);
    RUN_TEST(test_a_hang_at_any_time_in_the_trial);
    RUN_TEST(test_after_the_trial_it_stays);
    RUN_TEST(test_every_start_has_its_trial);
    RUN_TEST(test_not_on_the_glass_is_no_danger);
    RUN_TEST(test_a_gap_is_no_pictures);
    RUN_TEST(test_the_power_goes_while_it_gives_up);
    RUN_TEST(test_without_a_mark_it_is_not_shown);
    RUN_TEST(test_a_mark_that_will_not_go_is_tried_again);
    RUN_TEST(test_a_board_that_has_been_seen_keeps_nothing);
    return UNITY_END();
}
