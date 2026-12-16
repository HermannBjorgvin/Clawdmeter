#include <unity.h>
#include "boards/diy_esp32/profile.h"

static void test_supported_panels(void) {
    diy::Profile p{};
    // Shared with clawdmeter-flash's uPesy fixture.
    TEST_ASSERT_TRUE(diy::decode("spi1-000612170f020420ab", p));
    TEST_ASSERT_EQUAL_INT(170, p.width());
    TEST_ASSERT_EQUAL_INT(320, p.height());
    TEST_ASSERT_EQUAL_INT(2, p.rotation);
    TEST_ASSERT_TRUE(p.inverted);
    const uint8_t pins[] = {18, 23, 15, 2, 4, 32};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(pins, p.pins, 6);
    TEST_ASSERT_TRUE(diy::decode("spi1-010412171b1affff5d", p));
    TEST_ASSERT_EQUAL_INT(240, p.height());
    TEST_ASSERT_EQUAL_UINT8(diy::NC, p.pins[diy::RESET_PIN]);
    TEST_ASSERT_TRUE(diy::decode("spi1-020412171b1a0420f8", p));
    TEST_ASSERT_EQUAL_INT(240, p.width());
    TEST_ASSERT_EQUAL_INT(320, p.height());
    TEST_ASSERT_TRUE(diy::decode("spi1-030012171b1a04209e", p));
    TEST_ASSERT_EQUAL_INT(diy::ILI320, p.panel);
    TEST_ASSERT_FALSE(p.inverted);
}

static void test_invalid_wiring_never_activates(void) {
    diy::Profile p{};
    TEST_ASSERT_FALSE(diy::decode("", p));
    TEST_ASSERT_FALSE(diy::decode("spi1-000612170f020420abx", p));
    TEST_ASSERT_FALSE(diy::decode("spi1-000612170f020420aa", p)); // bad CRC
    TEST_ASSERT_FALSE(diy::decode("spi2-000612170f020420ab", p)); // unknown version
    TEST_ASSERT_FALSE(diy::decode("spi1-000412171b1204208f", p)); // SCK and DC both GPIO18
    TEST_ASSERT_FALSE(diy::decode("spi1-000412171b0c042001", p)); // GPIO12, flash voltage
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_supported_panels);
    RUN_TEST(test_invalid_wiring_never_activates);
    return UNITY_END();
}
