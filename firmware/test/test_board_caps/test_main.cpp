// board_loop_ms: the main loop's delay, with 0 meaning the 5 ms default.
//   pio test -d firmware -e native -f test_board_caps
#include <unity.h>
#include "hal/board_caps.h"

void setUp(void) {}
void tearDown(void) {}

static void test_zero_is_default(void) {
    BoardCaps c = {};
    c.loop_ms = 0;
    TEST_ASSERT_EQUAL_UINT16(5, board_loop_ms(c));
}

static void test_set_value_wins(void) {
    BoardCaps c = {};
    c.loop_ms = 50;
    TEST_ASSERT_EQUAL_UINT16(50, board_loop_ms(c));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_zero_is_default);
    RUN_TEST(test_set_value_wins);
    return UNITY_END();
}
