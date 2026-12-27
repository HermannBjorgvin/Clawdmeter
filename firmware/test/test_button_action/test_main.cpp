// button_action: the values the app sends (`k1`..`k3`) and what they do.
//   pio test -d firmware -e native -f test_button_action
#include <unity.h>
#include <initializer_list>
#include "button_action.h"

void setUp(void) {}
void tearDown(void) {}

static void assert_key(int32_t v, uint8_t key, uint8_t mods, bool hold) {
    const ButtonBinding b = button_action_decode(v);
    TEST_ASSERT_EQUAL(BTN_KIND_KEY, b.kind);
    TEST_ASSERT_EQUAL_HEX8(key, b.key);
    TEST_ASSERT_EQUAL_HEX8(mods, b.modifiers);
    TEST_ASSERT_EQUAL(hold, b.hold);
    TEST_ASSERT_FALSE(b.repeat);
}

static void test_presets(void) {
    assert_key(BTN_ACT_SPACE, 0x2C, 0x00, true);       // push to talk: held
    assert_key(BTN_ACT_SHIFT_TAB, 0x2B, 0x02, false);
    assert_key(BTN_ACT_TAB, 0x2B, 0x00, false);
    assert_key(BTN_ACT_ENTER, 0x28, 0x00, false);
    assert_key(BTN_ACT_ESCAPE, 0x29, 0x00, false);
    TEST_ASSERT_EQUAL(BTN_KIND_NONE, button_action_decode(BTN_ACT_NONE).kind);
    TEST_ASSERT_EQUAL(BTN_KIND_BRIGHTNESS, button_action_decode(BTN_ACT_BRIGHTNESS).kind);
    // Next account: the app's to act on ({"next":true} on TX), never a key.
    TEST_ASSERT_EQUAL(7, BTN_ACT_NEXT_ACCOUNT);
    TEST_ASSERT_TRUE(button_action_valid(BTN_ACT_NEXT_ACCOUNT));
    TEST_ASSERT_EQUAL(BTN_KIND_NEXT_ACCOUNT, button_action_decode(BTN_ACT_NEXT_ACCOUNT).kind);
    // World / meters: the board's own to act on, never a key.
    TEST_ASSERT_EQUAL(8, BTN_ACT_WORLD_METERS);
    TEST_ASSERT_TRUE(button_action_valid(BTN_ACT_WORLD_METERS));
    TEST_ASSERT_EQUAL(BTN_KIND_WORLD_METERS, button_action_decode(BTN_ACT_WORLD_METERS).kind);
    for (int32_t d : {BTN_ACT_PRIMARY_DEFAULT, BTN_ACT_SECONDARY_DEFAULT, BTN_ACT_PWR_DEFAULT})
        TEST_ASSERT_NOT_EQUAL(BTN_ACT_WORLD_METERS, d);
}

// The main button of a board without touch, as main.cpp asks about it: every
// press with its time, and in between whether a waiting action is due.
static const ButtonBinding SPACE = button_action_decode(BTN_ACT_SPACE), ENTER = button_action_decode(BTN_ACT_ENTER),
                           BRIGHTNESS = button_action_decode(BTN_ACT_BRIGHTNESS), NOTHING = button_action_decode(BTN_ACT_NONE),
                           SWAP = button_action_decode(BTN_ACT_WORLD_METERS);

static void test_a_double_press_swaps(void) {
    // From any start, also across the wrap of millis().
    for (uint32_t t : {0u, 5000u, 0xFFFFFF00u}) {
        MainPress m = {};
        TEST_ASSERT_EQUAL(MAIN_PRESS_WAIT, main_press(&m, true, BRIGHTNESS, true, t));
        TEST_ASSERT_FALSE(main_press_due(&m, t + 200));
        TEST_ASSERT_EQUAL(MAIN_PRESS_SWAP, main_press(&m, true, BRIGHTNESS, true, t + 250));
        TEST_ASSERT_FALSE_MESSAGE(main_press_due(&m, t + 5000), "the brightness stays as it was");
        // Two more go back again; the third press is no second one.
        TEST_ASSERT_EQUAL(MAIN_PRESS_WAIT, main_press(&m, true, BRIGHTNESS, true, t + 400));
        TEST_ASSERT_EQUAL(MAIN_PRESS_SWAP, main_press(&m, true, BRIGHTNESS, true, t + 400 + BTN_DOUBLE_PRESS_MS));
    }
}

static void test_a_single_press_keeps_its_action(void) {
    MainPress m = {};
    // Tapped: once, as soon as no second press can follow.
    TEST_ASSERT_EQUAL(MAIN_PRESS_WAIT, main_press(&m, true, ENTER, true, 1000));
    TEST_ASSERT_FALSE(main_press_due(&m, 1000 + BTN_DOUBLE_PRESS_MS));
    TEST_ASSERT_TRUE(main_press_due(&m, 1001 + BTN_DOUBLE_PRESS_MS));
    TEST_ASSERT_FALSE(main_press_due(&m, 1002 + BTN_DOUBLE_PRESS_MS));
    // Two slow ones are two.
    TEST_ASSERT_EQUAL(MAIN_PRESS_WAIT, main_press(&m, true, ENTER, true, 2000));
    TEST_ASSERT_TRUE(main_press_due(&m, 2600));
    TEST_ASSERT_EQUAL(MAIN_PRESS_WAIT, main_press(&m, true, ENTER, true, 2600));
    TEST_ASSERT_TRUE(main_press_due(&m, 3100));
    // Held keys don't wait: push to talk hears the first word. A long hold and
    // the next one are no double press either.
    TEST_ASSERT_EQUAL(MAIN_PRESS_RUN, main_press(&m, true, SPACE, true, 10000));
    TEST_ASSERT_FALSE(main_press_due(&m, 11000));
    TEST_ASSERT_EQUAL(MAIN_PRESS_RUN, main_press(&m, true, SPACE, true, 11000));
    TEST_ASSERT_EQUAL(MAIN_PRESS_SWAP, main_press(&m, true, SPACE, true, 11200));
    // PWR can't hold, so there Space is tapped like the rest.
    TEST_ASSERT_EQUAL(MAIN_PRESS_WAIT, main_press(&m, true, SPACE, false, 20000));
    TEST_ASSERT_TRUE(main_press_due(&m, 21000));
    // Nothing to run, nothing to wait for; twice still swaps.
    TEST_ASSERT_EQUAL(MAIN_PRESS_RUN, main_press(&m, true, NOTHING, true, 30000));
    TEST_ASSERT_FALSE(main_press_due(&m, 31000));
    TEST_ASSERT_EQUAL(MAIN_PRESS_RUN, main_press(&m, true, NOTHING, true, 32000));
    TEST_ASSERT_EQUAL(MAIN_PRESS_SWAP, main_press(&m, true, NOTHING, true, 32100));
}

static void test_without_voxel_world_every_press_runs(void) {
    MainPress m = {};
    for (uint32_t t = 0; t < 3000; t += 100) {
        TEST_ASSERT_EQUAL(MAIN_PRESS_RUN, main_press(&m, false, t % 200 ? BRIGHTNESS : SPACE, true, t));
        TEST_ASSERT_FALSE(main_press_due(&m, t + 50));
    }
    // Switched on between two quick presses: the first was a press like any.
    TEST_ASSERT_EQUAL(MAIN_PRESS_WAIT, main_press(&m, true, BRIGHTNESS, true, 3000));
    // Switched off while one waits: it still happens.
    TEST_ASSERT_TRUE(main_press_due(&m, 3500));
    // One press is enough on a button that swaps with one, and two are two.
    TEST_ASSERT_EQUAL(MAIN_PRESS_RUN, main_press(&m, true, SWAP, true, 4000));
    TEST_ASSERT_EQUAL(MAIN_PRESS_RUN, main_press(&m, true, SWAP, true, 4100));
    TEST_ASSERT_FALSE(main_press_due(&m, 5000));
}

static void test_a_press_something_else_took(void) {
    // It woke the screen, dismissed an alert or went to an update's question:
    // the next one is a first one.
    MainPress m = {};
    main_press_taken(&m);
    TEST_ASSERT_EQUAL(MAIN_PRESS_WAIT, main_press(&m, true, BRIGHTNESS, true, 100));
    // An alert between the two: the first keeps its action, the second is the alert's.
    main_press_taken(&m);
    TEST_ASSERT_TRUE(main_press_due(&m, 600));
    TEST_ASSERT_EQUAL(MAIN_PRESS_RUN, main_press(&m, true, SPACE, true, 1000));
    main_press_taken(&m);
    TEST_ASSERT_EQUAL(MAIN_PRESS_RUN, main_press(&m, true, SPACE, true, 1300));
}

static void test_chords(void) {
    // Ctrl+Shift+M, tapped (Teams mute).
    assert_key(0x10000 | (0x3 << 8) | 0x10, 0x10, 0x03, false);
    // Ctrl+Space held (push to talk).
    assert_key(0x10000 | 0x1000 | (0x1 << 8) | 0x2C, 0x2C, 0x01, true);
    // Win+Alt+K: GUI 8 | Alt 4.
    assert_key(0x10000 | (0xC << 8) | 0x0E, 0x0E, 0x0C, false);
    // F24, the last usage in the report.
    assert_key(0x10000 | 0x73, 0x73, 0x00, false);
}

static void test_consumer(void) {
    ButtonBinding b = button_action_decode(0x20000 | HID_CONSUMER_PLAY_PAUSE);
    TEST_ASSERT_EQUAL(BTN_KIND_CONSUMER, b.kind);
    TEST_ASSERT_EQUAL_HEX16(0xCD, b.consumer);
    TEST_ASSERT_FALSE(b.repeat);
    b = button_action_decode(0x20000 | HID_CONSUMER_VOL_UP);
    TEST_ASSERT_TRUE(b.repeat);                          // volume repeats while held
    b = button_action_decode(0x20000 | HID_CONSUMER_VOL_DOWN);
    TEST_ASSERT_TRUE(b.repeat);
    b = button_action_decode(0x20000 | HID_CONSUMER_MUTE);
    TEST_ASSERT_FALSE(b.repeat);
}

static void test_invalid(void) {
    const int32_t bad[] = {
        -1, 9, 99, 0xFFFF,
        0x10000,                       // keyboard, usage 0
        0x10000 | 0x03,                // keyboard error usage
        0x10000 | 0x74,                // past F24
        0x10000 | 0x2000 | 0x04,       // a bit outside the fields
        0x20000,                       // consumer usage 0
        0x20000 | 0x400,               // past the consumer range
        0x30000 | 0x04,                // both kinds
        0x40000,
    };
    for (int32_t v : bad) {
        TEST_ASSERT_FALSE_MESSAGE(button_action_valid(v), "should be invalid");
        TEST_ASSERT_EQUAL(BTN_ACT_SPACE, button_action_clamp(v, BTN_ACT_SPACE));
        TEST_ASSERT_EQUAL(BTN_KIND_NONE, button_action_decode(v).kind);
    }
    TEST_ASSERT_EQUAL(BTN_ACT_TAB, button_action_clamp(BTN_ACT_TAB, BTN_ACT_SPACE));
    TEST_ASSERT_EQUAL(0x10F10, button_action_clamp(0x10F10, BTN_ACT_SPACE));
    TEST_ASSERT_EQUAL(0x203FF, button_action_clamp(0x203FF, BTN_ACT_SPACE));
}

static void test_keyboard_report(void) {
    KeyboardHeld held = {};
    uint8_t r[8];
    keyboard_report(&held, 0, 0, r);
    const uint8_t empty[8] = {0};
    TEST_ASSERT_EQUAL_HEX8_ARRAY(empty, r, 8);
    // Primary holds Ctrl+Space; Secondary taps Shift+Tab on top of it.
    held.mods[0] = 0x01;
    held.keys[0] = 0x2C;
    keyboard_report(&held, 0x02, 0x2B, r);
    const uint8_t both[8] = {0x03, 0, 0x2C, 0x2B, 0, 0, 0, 0};
    TEST_ASSERT_EQUAL_HEX8_ARRAY(both, r, 8);
    // After the tap the held chord is still down.
    keyboard_report(&held, 0, 0, r);
    const uint8_t held_only[8] = {0x01, 0, 0x2C, 0, 0, 0, 0, 0};
    TEST_ASSERT_EQUAL_HEX8_ARRAY(held_only, r, 8);
    // The same key twice is listed once.
    held.keys[1] = 0x2C;
    keyboard_report(&held, 0, 0x2C, r);
    TEST_ASSERT_EQUAL_HEX8(0x2C, r[2]);
    TEST_ASSERT_EQUAL_HEX8(0x00, r[3]);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_presets);
    RUN_TEST(test_a_double_press_swaps);
    RUN_TEST(test_a_single_press_keeps_its_action);
    RUN_TEST(test_without_voxel_world_every_press_runs);
    RUN_TEST(test_a_press_something_else_took);
    RUN_TEST(test_chords);
    RUN_TEST(test_consumer);
    RUN_TEST(test_invalid);
    RUN_TEST(test_keyboard_report);
    return UNITY_END();
}
