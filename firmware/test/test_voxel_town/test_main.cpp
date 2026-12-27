// world_town: which century it is, how far it is built, and what is on the sign.
//   pio test -d firmware -e native -f test_voxel_town
#include <unity.h>
#include <initializer_list>
#include "voxel/voxel_town.h"
#include "voxel/world_town.h"

static VgNow told;                     // what the computer says

void setUp(void) { told = {}; vg_town = vg_wear = 0; }
void tearDown(void) {}

static void test_the_centuries(void) {
    TEST_ASSERT_EQUAL(5999, TOWN_LAST);
    TEST_ASSERT_EQUAL(AGE_17TH, town_age());
    vg_town = 999;
    TEST_ASSERT_EQUAL(AGE_17TH, town_age());
    TEST_ASSERT_EQUAL_FLOAT(.999f, town_built());
    vg_town = 1000;
    TEST_ASSERT_EQUAL(AGE_18TH, town_age());
    TEST_ASSERT_EQUAL_FLOAT(0, town_built());
    vg_town = 5999;
    TEST_ASSERT_EQUAL(AGE_22ND, town_age());
    TEST_ASSERT_TRUE(town_built() < 1);
    vg_wear = 25;
    TEST_ASSERT_EQUAL_FLOAT(.25f, town_worn());
}

static void test_never_out_of_the_table(void) {
    for (int v : {-2147483647 - 1, -1, 6000, 2147483647}) {
        vg_town = vg_wear = v;
        TEST_ASSERT_TRUE(town_age() >= 0 && town_age() < TOWN_AGES);
        TEST_ASSERT_TRUE(town_built() >= 0 && town_built() < 1);
        TEST_ASSERT_TRUE(town_worn() >= 0 && town_worn() <= 1);
    }
}

static void test_the_sign(void) {
    char s[SIGN_ROOM];
    told.used[0] = 38;
    told.used[1] = 67;
    TEST_ASSERT_EQUAL(3, town_sign(s, &told));
    TEST_ASSERT_EQUAL_STRING("38%", s);
    told.used[0] = 0;                      // a use of 0 is one
    TEST_ASSERT_EQUAL(2, town_sign(s, &told));
    TEST_ASSERT_EQUAL_STRING("0%", s);
    told.used[0] = -1;                     // no reading is not 0
    TEST_ASSERT_EQUAL(0, town_sign(s, &told));
    TEST_ASSERT_EQUAL_STRING("", s);
    told.none = 1;                         // no session on this account: the week
    town_sign(s, &told);
    TEST_ASSERT_EQUAL_STRING("67%", s);
}

static void test_resets_for_one_day(void) {
    char s[SIGN_ROOM];
    TEST_ASSERT_EQUAL(0, SIGN_RESETS);     // off until there is a source
    sign_text(s, 1, 38, 3);
    TEST_ASSERT_EQUAL_STRING("3 resets", s);
    sign_text(s, 1, 38, 1);
    TEST_ASSERT_EQUAL_STRING("1 reset", s);
    sign_text(s, 1, 38, 0);
    TEST_ASSERT_EQUAL_STRING("0 resets", s);
    TEST_ASSERT_EQUAL(0, sign_text(s, 1, 38, -1));
    TEST_ASSERT_EQUAL(10, sign_text(s, 1, 38, 32767));
    TEST_ASSERT_EQUAL_STRING("999 resets", s);
}

static uint32_t pack(int town, int wear) { return (uint32_t)town | (uint32_t)wear << 16; }

static void test_kept_through_a_restart(void) {
    TownKeeper k;
    k.begin(TOWN_UNKNOWN, 0, 0);              // a new board: the beginning
    TEST_ASSERT_EQUAL(0, k.town);
    TEST_ASSERT_EQUAL(0, k.wear);
    TEST_ASSERT_FALSE(k.tell(-1, -1, 5));  // an app that doesn't know
    TEST_ASSERT_TRUE(k.tell(0, 0, 10));    // the first it hears, whatever it is
    TEST_ASSERT_TRUE(k.tell(2500, 60, 20));
    TownKeeper after;
    after.begin(k.packed(), 0, 0);
    TEST_ASSERT_EQUAL(2500, after.town);
    TEST_ASSERT_EQUAL(60, after.wear);
    TEST_ASSERT_FALSE(after.tell(-1, -1, 5));
    TEST_ASSERT_FALSE(after.tell(2500, 60, 10));
    TEST_ASSERT_EQUAL(2500, after.town);
    after.tell(2501, -1, 20);              // one without the other
    TEST_ASSERT_EQUAL(2501, after.town);
    TEST_ASSERT_EQUAL(60, after.wear);
    for (uint32_t bad : {pack(6000, 0), pack(0, 101), 0xFFFFFFFEu}) {
        after.begin(bad, 0, 0);
        TEST_ASSERT_EQUAL(0, after.town);
        TEST_ASSERT_EQUAL(0, after.wear);
    }
}

// Left alone for long the town falls back, and its great tree doesn't: also not with a restart.
static void test_the_furthest_it_has_been(void) {
    TownKeeper k;
    k.begin(TOWN_UNKNOWN, 0, 0);
    TEST_ASSERT_EQUAL(0, k.most);
    k.tell(3100, 0, 10);
    k.tell(1900, 100, 20);
    TEST_ASSERT_EQUAL(1900, k.town);
    TEST_ASSERT_EQUAL(3100, k.most);
    TownKeeper after;
    after.begin(k.packed(), k.kept_most(), 0);
    TEST_ASSERT_EQUAL(3100, after.most);
    after.attempt(500, 0);                 // somebody looks at a young one,
    TEST_ASSERT_EQUAL(500, after.most);
    after.follow();                        // and at his own again
    TEST_ASSERT_EQUAL(3100, after.most);
    after.begin(pack(1000, 0), 0, 0);      // kept by a version from before it
    TEST_ASSERT_EQUAL(1000, after.most);
    after.begin(pack(1000, 0), 0xFFFFFFFFu, 0);
    TEST_ASSERT_EQUAL(1000, after.most);
}

static void test_written_seldom(void) {
    TownKeeper k;
    const uint32_t start = 0xFFFFFF00u;    // the clock of the board goes over the top on the way
    k.begin(pack(1000, 0), 0, start);
    TEST_ASSERT_TRUE(k.tell(2000, 0, start + 1));      // another century
    TEST_ASSERT_TRUE(k.tell(2000, 1, start + 2));      // no longer in good order
    TEST_ASSERT_TRUE(k.tell(2000, 0, start + 3));      // and again
    // A day of work, told every minute.
    int written = 0;
    for (int m = 1; m <= 24 * 60; m++) written += k.tell(2000 + m / 5, 0, start + 3 + m * 60000u);
    TEST_ASSERT_EQUAL(24, written);
    TEST_ASSERT_EQUAL_UINT32(pack(2288, 0), k.packed());
    // Nothing new, nothing written; what came in between is, once it is time.
    k.begin(pack(100, 0), 0, 0);
    TEST_ASSERT_FALSE(k.tell(120, 0, 1000));
    TEST_ASSERT_FALSE(k.tell(120, 0, TOWN_KEEP_EVERY_MS - 1));
    TEST_ASSERT_TRUE(k.tell(120, 0, TOWN_KEEP_EVERY_MS));
    TEST_ASSERT_FALSE(k.tell(120, 0, 9 * TOWN_KEEP_EVERY_MS));
}

static void test_trying_one(void) {
    TownKeeper k;
    k.begin(pack(1000, 0), 0, 0);
    k.attempt(4200, 80);
    TEST_ASSERT_EQUAL(4200, k.town);
    TEST_ASSERT_EQUAL(80, k.wear);
    TEST_ASSERT_TRUE(k.tell(2000, 5, 10)); // the app goes on behind it, and only that is kept
    TEST_ASSERT_EQUAL(4200, k.town);
    TEST_ASSERT_EQUAL_UINT32(pack(2000, 5), k.packed());
    k.follow();
    TEST_ASSERT_EQUAL(2000, k.town);
    TEST_ASSERT_EQUAL(5, k.wear);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_the_centuries);
    RUN_TEST(test_never_out_of_the_table);
    RUN_TEST(test_the_sign);
    RUN_TEST(test_resets_for_one_day);
    RUN_TEST(test_kept_through_a_restart);
    RUN_TEST(test_the_furthest_it_has_been);
    RUN_TEST(test_written_seldom);
    RUN_TEST(test_trying_one);
    return UNITY_END();
}
