// world_sun.h: short days in winter, long ones in summer, and never a jump.
//   pio test -d firmware -e native -f test_voxel_sun
#include <unity.h>
#include "voxel/world_sun.h"

#define DAY 86400u
static const uint32_t YEAR = 1798761600u;      // 1 January 2027, a midnight
static uint32_t on(int month_day) {            // the noon of a day of 2027: 1221 is 21 December
    static const int before[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
    return YEAR + (before[month_day / 100 - 1] + month_day % 100 - 1) * DAY + DAY / 2;
}
static float sun_at(uint32_t epoch) { return sun_hour(epoch % DAY / 3600.0f, sun_season(epoch)); }

void setUp(void) {}
void tearDown(void) {}

// Four years a minute at a time: it only ever goes on, by at most as much as
// three minutes, over every midnight as well.
static void test_it_never_jumps(void) {
    float was = sun_at(YEAR), least = 9, most = 0;
    for (uint32_t t = YEAR + 60; t < YEAR + 4 * 366 * DAY; t += 60) {
        const float is = sun_at(t), on = is < was - 12 ? is + 24 - was : is - was;
        TEST_ASSERT_TRUE(is >= 0 && is <= 24);
        if (on < least) least = on;
        if (on > most) most = on;
        was = is;
    }
    TEST_ASSERT_TRUE(least > .3f / 60);
    TEST_ASSERT_TRUE(most < 3.1f / 60);
}
// And at the same hour the next day it is where it was, but for a few minutes.
static void test_a_day_is_like_the_one_before(void) {
    for (int minute = 0; minute < 1440; minute += 7) {
        for (uint32_t t = YEAR + minute * 60; t < YEAR + 366 * DAY; t += DAY) {
            float d = fabsf(sun_at(t + DAY) - sun_at(t));
            if (d > 12) d = 24 - d;
            TEST_ASSERT_TRUE(d < .2f);
            TEST_ASSERT_TRUE(fabsf(sun_sets(sun_season(t + DAY)) - sun_sets(sun_season(t))) < .1f);
        }
    }
}
static void test_a_winter_day(void) {
    const float season = sun_season(on(1221));
    TEST_ASSERT_FLOAT_WITHIN(.05f, 9.2f, sun_rises(season));
    TEST_ASSERT_FLOAT_WITHIN(.05f, 16.0f, sun_sets(season));
    TEST_ASSERT_TRUE(sun_hour(17.2f, season) >= LAST_LIGHT);           // deep night while somebody is still at work
    TEST_ASSERT_TRUE(sun_hour(12.6f, season) > 9.2f && sun_hour(12.6f, season) < 15.5f);
    TEST_ASSERT_TRUE(sun_hour(8.5f, season) <= FIRST_LIGHT);
    TEST_ASSERT_TRUE(sun_sets(sun_season(on(1101))) < 18.2f);          // and already in November
}
static void test_a_summer_day(void) {
    const float season = sun_season(on(621));
    TEST_ASSERT_FLOAT_WITHIN(.05f, 3.4f, sun_rises(season));
    TEST_ASSERT_FLOAT_WITHIN(.05f, 22.8f, sun_sets(season));
    TEST_ASSERT_TRUE(sun_hour(21.5f, season) < SUN_DOWN);
    TEST_ASSERT_TRUE(sun_hour(.5f, season) >= LAST_LIGHT || sun_hour(.5f, season) <= FIRST_LIGHT);
}
// In spring and in autumn, and without a date, the clock's hour is the sun's.
static void test_the_hours_as_they_were(void) {
    const uint32_t days[] = {on(320), on(923), 0};
    for (int i = 0; i < 3; i++) {
        TEST_ASSERT_TRUE(sun_season(days[i]) == 0);
        for (float hour = 0; hour < 24; hour += .01f) TEST_ASSERT_TRUE(sun_hour(hour, sun_season(days[i])) == hour);
    }
}
// The world walks its clock slower by that much, so that the sun isn't too fast for the eye.
static void test_its_haste(void) {
    for (float season = -1; season <= 1; season += .25f) {
        float most = 0;
        for (float hour = .01f; hour < 24; hour += .01f) {
            const float on = sun_hour(hour, season) - sun_hour(hour - .01f, season);
            if (on > most) most = on;
        }
        TEST_ASSERT_FLOAT_WITHIN(.03f, sun_haste(season), most / .01f);
    }
}
// Seasons only take the hours apart: sunrise is sunrise.
static void test_its_marks(void) {
    for (float season = -1; season <= 1; season += .1f) {
        if (fabsf(season) < .01f) continue;
        TEST_ASSERT_FLOAT_WITHIN(.01f, SUN_UP, sun_hour(sun_rises(season), season));
        TEST_ASSERT_FLOAT_WITHIN(.01f, SUN_DOWN, sun_hour(sun_sets(season), season));
        TEST_ASSERT_FLOAT_WITHIN(.01f, LAST_LIGHT, sun_hour(sun_sets(season) + TWILIGHT, season));
        TEST_ASSERT_FLOAT_WITHIN(.01f, FIRST_LIGHT, sun_hour(sun_rises(season) - DAWN, season));
    }
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_it_never_jumps);
    RUN_TEST(test_a_day_is_like_the_one_before);
    RUN_TEST(test_a_winter_day);
    RUN_TEST(test_a_summer_day);
    RUN_TEST(test_the_hours_as_they_were);
    RUN_TEST(test_its_haste);
    RUN_TEST(test_its_marks);
    return UNITY_END();
}
