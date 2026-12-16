#include <unity.h>
#include <initializer_list>
#include <stdio.h>
#include "boards/diy_esp32/profile.h"

static void test_supported_panels(void) {
    diy::Profile p{};
    // Shared with clawdmeter-flash's uPesy fixture.
    TEST_ASSERT_TRUE(diy::decode(diy::Esp32, "spi1-000612170f020420ab", p));
    TEST_ASSERT_EQUAL_INT(170, p.panel->width);
    TEST_ASSERT_EQUAL_INT(320, p.panel->height);
    TEST_ASSERT_EQUAL_INT(2, p.rotation);
    TEST_ASSERT_TRUE(p.inverted);
    const uint8_t pins[] = {18, 23, 15, 2, 4, 32};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(pins, p.pins, 6);
    TEST_ASSERT_TRUE(diy::decode(diy::Esp32, "spi1-010412171b1affff5d", p));
    TEST_ASSERT_EQUAL_INT(240, p.panel->height);
    TEST_ASSERT_EQUAL_UINT8(diy::NC, p.pins[diy::RESET_PIN]);
    TEST_ASSERT_EQUAL_UINT8(diy::NC, p.backlight());
    TEST_ASSERT_TRUE(diy::decode(diy::Esp32, "spi1-020412171b1a0420f8", p));
    TEST_ASSERT_EQUAL_INT(240, p.panel->width);
    TEST_ASSERT_EQUAL_INT(320, p.panel->height);
    TEST_ASSERT_TRUE(diy::decode(diy::Esp32, "spi1-030012171b1a04209e", p));
    TEST_ASSERT_TRUE(p.panel->driver == diy::Driver::ILI9341);
    TEST_ASSERT_FALSE(p.inverted);

    TEST_ASSERT_TRUE(diy::decode(diy::S3, "qspi1-08000c0b0a0908070639", p));
    TEST_ASSERT_TRUE(p.panel->driver == diy::Driver::SH8601);
    TEST_ASSERT_EQUAL_INT(368, p.panel->width);
    TEST_ASSERT_EQUAL_INT(448, p.panel->height);
    TEST_ASSERT_EQUAL_UINT8(7, p.pins[diy::D2_PIN]);
    TEST_ASSERT_EQUAL_UINT8(diy::NC, p.backlight());
    TEST_ASSERT_TRUE(diy::decode(diy::C6, "qspi1-0900070612131415168b", p));
    TEST_ASSERT_TRUE(p.panel->round);
    TEST_ASSERT_EQUAL_INT(6, p.panel->col1);
    TEST_ASSERT_TRUE(diy::decode(diy::Esp32, "qspi1-0b0012171b1a042021f5", p));
    TEST_ASSERT_TRUE(p.panel->driver == diy::Driver::CO5300);
    TEST_ASSERT_EQUAL_INT(16, p.panel->col1);
}

// Build a valid checksum even on deliberately malformed wiring. This tests
// the actual controller, panel and pin checks independently of the CRC.
static bool accepts(const diy::Controller& board, uint8_t id, bool quad, uint8_t flags = 0,
                    int replace = -1, uint8_t pin = diy::NC) {
    char wire[diy::MAX_WIRE_LEN + 1];
    int n = sprintf(wire, "%s", quad ? "qspi1-" : "spi1-");
    uint8_t bytes[9] = {id, flags};
    memcpy(bytes+2, board.defaults, sizeof(board.defaults));
    if (replace >= 0) bytes[2+replace] = pin;
    uint8_t crc = 0;
    for (int i = 0; i < (quad ? 9 : 8); ++i) {
        n += sprintf(wire + n, "%02x", bytes[i]);
        crc ^= bytes[i];
        for (int bit = 0; bit < 8; bit++)
            crc = (uint8_t)((crc << 1) ^ ((crc & 0x80) ? 7 : 0));
    }
    sprintf(wire + n, "%02x", crc);
    diy::Profile p{};
    return diy::decode(board, wire, p);
}

static void test_panel_variants(void) {
    // The desktop indexes this same catalog by wire ID. The two 466x466
    // CO5300 windows are physically different despite sharing a resolution.
    uint8_t id = 0;
    for (const auto& panel : diy::panels) {
        TEST_ASSERT_EQUAL_UINT8(id, panel.id);
        ++id;
        const bool oled = panel.driver == diy::Driver::CO5300 ||
                          panel.driver == diy::Driver::SH8601 ||
                          panel.driver == diy::Driver::RM690B0;
        TEST_ASSERT_EQUAL(oled, panel.bus == diy::Bus::QSPI);
        if (oled) {
            TEST_ASSERT_EQUAL_INT(0, (panel.width | panel.height) & 1);
            TEST_ASSERT_EQUAL_UINT8(1, panel.turns);
        }
    }
    TEST_ASSERT_EQUAL_INT(6, diy::panels[9].col1);
    TEST_ASSERT_EQUAL_INT(0, diy::panels[18].col1);
    TEST_ASSERT_EQUAL_INT(16, diy::panels[14].col1); // RM690B0
    TEST_ASSERT_TRUE(diy::panels[15].driver == diy::Driver::ILI9342C);
    TEST_ASSERT_TRUE(diy::panels[16].driver == diy::Driver::ILI9342E);
    TEST_ASSERT_TRUE(diy::panels[17].driver == diy::Driver::JD9853);
}

static void test_controller_screen_matrix(void) {
    for (const auto& board : {diy::Esp32, diy::S3, diy::C6}) {
        for (const auto& panel : diy::panels) {
            const bool quad = panel.bus == diy::Bus::QSPI;
            TEST_ASSERT_TRUE(accepts(board, panel.id, quad));
            TEST_ASSERT_FALSE(accepts(board, panel.id, !quad));
            TEST_ASSERT_FALSE(accepts(board, panel.id, quad, 8));
            TEST_ASSERT_FALSE(accepts(board, panel.id, quad, 0, diy::DC_PIN, board.boot));
            TEST_ASSERT_FALSE(accepts(board, panel.id, quad, 0, diy::DC_PIN, board.defaults[0]));
            TEST_ASSERT_EQUAL(!quad, accepts(board, panel.id, quad, 4));
            TEST_ASSERT_EQUAL(!quad, accepts(board, panel.id, quad, 0, diy::RESET_PIN));
        }
        TEST_ASSERT_TRUE(accepts(board, 4, false, 2));
        TEST_ASSERT_FALSE(accepts(board, 4, false, 1));
        TEST_ASSERT_FALSE(accepts(board, 8, true, 1));
        TEST_ASSERT_FALSE(accepts(board, 8, true, 0, diy::D3_PIN));
        TEST_ASSERT_FALSE(accepts(board, 8, true, 0, diy::D3_PIN, board.defaults[5]));
        TEST_ASSERT_FALSE(accepts(board, 255, false));
    }
}

static void test_invalid_wiring_never_activates(void) {
    diy::Profile p{};
    TEST_ASSERT_FALSE(diy::decode(diy::Esp32, "", p));
    TEST_ASSERT_FALSE(diy::decode(diy::Esp32, "spi1-000612170f020420abx", p));
    TEST_ASSERT_FALSE(diy::decode(diy::Esp32, "spi1-000612170f020420aa", p)); // bad CRC
    TEST_ASSERT_FALSE(diy::decode(diy::Esp32, "spi2-000612170f020420ab", p)); // unknown version
    TEST_ASSERT_FALSE(diy::decode(diy::Esp32, "spi1-000412171b1204208f", p)); // SCK and DC both GPIO18
    TEST_ASSERT_FALSE(diy::decode(diy::Esp32, "spi1-000412171b0c042001", p)); // GPIO12 flash voltage
    TEST_ASSERT_FALSE(diy::decode(diy::S3, "qspi1-08000c0b0a0908070630", p)); // bad CRC
    TEST_ASSERT_FALSE(diy::decode(diy::C6, "qspi1-08000c0b0a0908070639", p)); // S3 pins
    for (int pin : {0, 1, 3, 6, 11, 12, 16, 17, 34, 35, 255})
        TEST_ASSERT_FALSE(accepts(diy::Esp32, 0, false, 0, diy::CS_PIN, pin));
    for (int pin : {0, 3, 19, 20, 26, 33, 37, 43, 44, 45, 46, 255})
        TEST_ASSERT_FALSE(accepts(diy::S3, 8, true, 0, diy::D3_PIN, pin));
    for (int pin : {4, 5, 8, 9, 12, 13, 15, 16, 17, 24, 30, 255})
        TEST_ASSERT_FALSE(accepts(diy::C6, 0, false, 0, diy::CS_PIN, pin));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_supported_panels);
    RUN_TEST(test_panel_variants);
    RUN_TEST(test_controller_screen_matrix);
    RUN_TEST(test_invalid_wiring_never_activates);
    return UNITY_END();
}
