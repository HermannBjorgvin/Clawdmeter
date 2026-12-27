// voxel_link: how long the world stays once the computer is gone.
//   pio test -d firmware -e native -f test_voxel_link
#include <unity.h>
#include "voxel/voxel_link.h"

void setUp(void) {}
void tearDown(void) {}

static void test_five_minutes_and_no_longer(void) {
    LinkGrace g;
    TEST_ASSERT_FALSE(g.step(false, 1000));            // never had one
    TEST_ASSERT_TRUE(g.step(true, 2000));
    TEST_ASSERT_TRUE(g.step(false, 2000 + LinkGrace::GRACE_MS - 1));
    TEST_ASSERT_FALSE(g.step(false, 2000 + LinkGrace::GRACE_MS));
    TEST_ASSERT_TRUE(g.step(true, 9000000));           // and is back at once
    TEST_ASSERT_TRUE(g.step(false, 9000001));
}
// Two months away, over the 2^32 ms at which millis() starts again: the world
// isn't back for another five minutes, with the numbers from before.
static void test_it_stays_gone(void) {
    LinkGrace g;
    const uint64_t lost = 86400000ull * 3;
    g.step(true, (uint32_t)lost);
    for (uint64_t t = lost; t < lost + 86400000ull * 60; t += 30000)
        TEST_ASSERT_EQUAL(t - lost < LinkGrace::GRACE_MS, g.step(false, (uint32_t)t));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_five_minutes_and_no_longer);
    RUN_TEST(test_it_stays_gone);
    return UNITY_END();
}
