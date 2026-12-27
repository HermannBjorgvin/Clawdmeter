// The panel's light: the real idle.cpp and rotation_transition.h, and Voxel
// World dimming in between (idle_dim). Whatever ends while the world is dimmed,
// a turn, a fade into sleep or out of it, ends at the dimmed light.
//   pio test -d firmware -e native -f test_idle
#include <unity.h>
#include "../../src/idle.cpp"
#include "../../src/rotation_transition.h"

uint32_t   fake_now_ms = 1000;
bool       fake_serial_echo = false;
FakeSerial Serial;

static int  light = -1, brightest = 0;
static bool update_on_screen = false;
void display_hal_set_brightness(uint8_t level) {
    light = level;
    if (level > brightest) brightest = level;
}
bool power_hal_is_vbus_in(void) { return true; }
bool ota_ui_visible(void) { return update_on_screen; }
uint8_t display_turn_of_quadrant(uint8_t q) { return q; }
void display_geometry_apply_turn(uint8_t) { TEST_ASSERT_EQUAL_MESSAGE(0, light, "drawn anew while it is dark"); }

static uint8_t quadrant = 0;
static void run_for(uint32_t ms) {
    brightest = 0;
    for (uint32_t t = 0; t < ms; t += 5) {
        fake_now_ms += 5;
        idle_tick();
        if (!idle_is_asleep()) rotation_transition_tick(quadrant, nullptr);
    }
}

void setUp(void) {
    idle_set_sleep_mode(DISPLAY_SLEEP_OFF);
    update_on_screen = false;
    idle_set_awake_brightness(200);
    idle_dim(1);
    idle_init();
    run_for(1000);
}
void tearDown(void) {}

static void test_undimmed_it_is_what_it_was(void) {
    for (int level = 0; level < 256; level++) {
        idle_set_awake_brightness(level);
        TEST_ASSERT_EQUAL(level, light);
        TEST_ASSERT_EQUAL(level, idle_panel_brightness());
    }
}

static void test_a_turn_ends_at_the_dimmed_light(void) {
    idle_dim(.3f);
    TEST_ASSERT_EQUAL(60, light);
    quadrant ^= 1;
    run_for(500);
    TEST_ASSERT_EQUAL(60, light);
    TEST_ASSERT_EQUAL(60, brightest);
}

static void test_sleep_and_waking_never_flash(void) {
    idle_dim(.3f);
    idle_set_computer_linked(true);
    idle_set_computer_linked(false);
    run_for(SLEEP_COMPUTER_GONE_MS + 1000);
    TEST_ASSERT_EQUAL(60, light);
    idle_set_sleep_mode(DISPLAY_SLEEP_WITH_COMPUTER);
    run_for(1000);
    TEST_ASSERT_EQUAL(0, light);
    TEST_ASSERT_LESS_OR_EQUAL(60, brightest);
    idle_dim(.5f);
    TEST_ASSERT_EQUAL_MESSAGE(0, light, "dimmed is no reason to light up");
    idle_set_computer_linked(true);        // it is back
    run_for(1000);
    TEST_ASSERT_EQUAL(100, light);
    TEST_ASSERT_EQUAL(100, brightest);
}

static void test_an_update_wakes_it_and_the_meters_have_all_the_light(void) {
    idle_dim(.3f);
    idle_set_computer_linked(true);
    idle_set_computer_linked(false);
    idle_set_sleep_mode(DISPLAY_SLEEP_WITH_COMPUTER);
    run_for(SLEEP_COMPUTER_GONE_MS + 1000);
    TEST_ASSERT_EQUAL(0, light);
    update_on_screen = true;
    idle_dim(1);                           // the world gives the panel back for it
    run_for(1000);
    TEST_ASSERT_EQUAL(200, light);
}

static void test_dimmed_is_never_dark(void) {
    idle_set_awake_brightness(1);
    idle_dim(.3f);
    TEST_ASSERT_EQUAL(1, light);
    idle_dim(1);
    TEST_ASSERT_EQUAL(1, light);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_undimmed_it_is_what_it_was);
    RUN_TEST(test_a_turn_ends_at_the_dimmed_light);
    RUN_TEST(test_sleep_and_waking_never_flash);
    RUN_TEST(test_an_update_wakes_it_and_the_meters_have_all_the_light);
    RUN_TEST(test_dimmed_is_never_dark);
    return UNITY_END();
}
