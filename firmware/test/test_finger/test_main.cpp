// Touch readings as the chips really give them (finger.h), and the log of slow
// rounds (slow_log.h).
#include <unity.h>
#include "../../src/finger.h"
#include "../../src/slow_log.h"

void setUp() {}
void tearDown() {}

// How many taps are there in so many readings, one every step ms? '#' is down.
static int taps(const char* readings, uint32_t step, uint32_t start = 1000) {
    Finger f;
    int n = 0;
    bool was = false;
    for (uint32_t t = start; *readings; readings++, t += step) {
        const bool down = f.reading(*readings == '#', 100, 200, t);
        n += down && !was;
        was = down;
    }
    return n;
}
static void test_a_touch_with_holes_is_one(void) {
    TEST_ASSERT_EQUAL(1, taps("#####", 33));
    TEST_ASSERT_EQUAL(1, taps("#.#.##.#", 33));
    TEST_ASSERT_EQUAL(1, taps("##..##..##", 20));
    TEST_ASSERT_EQUAL(1, taps("#.......#", 7));
    TEST_ASSERT_EQUAL(0, taps(".........", 33));
}
static void test_two_taps_that_are_meant_are_two(void) {
    TEST_ASSERT_EQUAL(2, taps("##....##", 20));         // 100 ms up
    TEST_ASSERT_EQUAL(2, taps("##...##", 33));
    TEST_ASSERT_EQUAL(3, taps("#.........#.........#", 10));
}
static void test_when_the_clock_begins_again(void) {
    TEST_ASSERT_EQUAL(1, taps("#.#.##.#", 33, UINT32_MAX - 90));
    TEST_ASSERT_EQUAL(2, taps("##...##", 33, UINT32_MAX - 90));
}
// A chip that reports no place with no finger: it stays where it was.
static void test_it_stays_where_it_was(void) {
    Finger f;
    f.reading(true, 120, 240, 0);
    TEST_ASSERT_TRUE(f.reading(false, 0, 0, 30));
    TEST_ASSERT_EQUAL(120, f.x);
    TEST_ASSERT_EQUAL(240, f.y);
    TEST_ASSERT_FALSE(f.reading(false, 0, 0, FINGER_UP_MS));
}

static void round_of(SlowClock& c, uint32_t t, uint32_t draw, uint32_t touch, uint32_t ble, uint32_t rest) {
    c.begin(t);
    c.within(SLOW_TOUCH, touch);
    c.done(SLOW_DRAW, t += draw + touch);
    c.done(SLOW_BLE, t += ble);
    c.end(t + rest, (t + rest) / 1000, 3);
}
static void test_only_the_slow_rounds_are_kept(void) {
    SlowLog log = {};
    SlowClock c;
    round_of(c, 5, 90000, 0, 0, 0);     // no memory for it: nothing happens
    c.log = &log;
    round_of(c, 0, 30000, 3500, 200, 100);
    TEST_ASSERT_NULL(slow_round(&log, 0));
    round_of(c, UINT32_MAX - 20000, 30000, 64000, 200, 1000);
    const SlowRound* r = slow_round(&log, 0);
    TEST_ASSERT_NOT_NULL(r);
    TEST_ASSERT_EQUAL(95200, r->us);
    TEST_ASSERT_EQUAL(1000, r->part[SLOW_TOUCH]);
    TEST_ASSERT_EQUAL(30000 / 64, r->part[SLOW_DRAW]);
    TEST_ASSERT_EQUAL(1000 / 64, r->part[SLOW_REST]);
    TEST_ASSERT_EQUAL(3, r->what);
    TEST_ASSERT_NULL(slow_round(&log, 1));
}
static void test_the_last_ones_the_oldest_first(void) {
    SlowLog log = {};
    SlowClock c;
    c.log = &log;
    for (int i = 0; i < 40; i++) round_of(c, i * 1000000, 100000 + i, 0, 0, 0);
    TEST_ASSERT_EQUAL(40, log.count);
    for (int i = 0; i < SLOW_ROUNDS; i++) TEST_ASSERT_EQUAL(100000 + 24 + i, slow_round(&log, i)->us);
    TEST_ASSERT_NULL(slow_round(&log, SLOW_ROUNDS));
    c.begin(0);
    c.end(20000000, 0, 0);
    TEST_ASSERT_EQUAL(0xffff, slow_round(&log, SLOW_ROUNDS - 1)->part[SLOW_REST]);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_a_touch_with_holes_is_one);
    RUN_TEST(test_two_taps_that_are_meant_are_two);
    RUN_TEST(test_when_the_clock_begins_again);
    RUN_TEST(test_it_stays_where_it_was);
    RUN_TEST(test_only_the_slow_rounds_are_kept);
    RUN_TEST(test_the_last_ones_the_oldest_first);
    return UNITY_END();
}
