// orientation.h: which `ro` a board takes, its fallback, the geometry of a
// turn, and the touch map that follows Arduino_GFX's setRotation.
//   pio test -d firmware -e native -f test_orientation
#include <unity.h>
#include "orientation.h"

void setUp(void) {}
void tearDown(void) {}

static const uint8_t ALL = 0x0F;
static const uint8_t CYD_28R = 0x03;   // portrait + its landscape (turn 1)
static const uint8_t CYD_24C = 0x03;   // portrait + its landscape (turn 1, MADCTL 0x88 -> 0xE8)

static void test_supported(void) {
    // A square IMU board: auto and all four.
    for (int ro = -1; ro <= 3; ro++) TEST_ASSERT_TRUE(orient_supported(ALL, 1, ro));
    // No Auto source: -1 is refused, never turned into something else.
    TEST_ASSERT_FALSE(orient_supported(CYD_28R, 0, -1));
    TEST_ASSERT_TRUE(orient_supported(CYD_28R, 0, 1));
    TEST_ASSERT_FALSE(orient_supported(CYD_28R, 0, 3));
    TEST_ASSERT_TRUE(orient_supported(CYD_24C, 0, 1));
    TEST_ASSERT_FALSE(orient_supported(CYD_24C, 0, 3));
    // Out of range, and a board that never turns.
    TEST_ASSERT_FALSE(orient_supported(ALL, 1, 4));
    TEST_ASSERT_FALSE(orient_supported(ALL, 1, -2));
    TEST_ASSERT_FALSE(orient_supported(0, 0, 0));
}

static void test_default_and_resolve(void) {
    TEST_ASSERT_EQUAL_INT(-1, orient_default(ALL, 1));   // IMU / button boards start on Auto
    TEST_ASSERT_EQUAL_INT(0, orient_default(CYD_28R, 0)); // the rest start upright
    TEST_ASSERT_EQUAL_INT(3, orient_default(0x08, 0));
    TEST_ASSERT_EQUAL_INT(-2, orient_default(0, 0));      // never turns
    // A stored value this board can't show falls back; one it can is kept.
    TEST_ASSERT_EQUAL_INT(0, orient_resolve(CYD_28R, 0, -1));
    TEST_ASSERT_EQUAL_INT(0, orient_resolve(CYD_24C, 0, 3));   // a stale pre-release 3
    TEST_ASSERT_EQUAL_INT(1, orient_resolve(CYD_24C, 0, 1));
    TEST_ASSERT_EQUAL_INT(2, orient_resolve(ALL, 1, 2));
    TEST_ASSERT_EQUAL_INT(-1, orient_resolve(ALL, 1, 7));
}

static void test_size(void) {
    int w, h;
    orient_size(0, 320, 480, &w, &h); TEST_ASSERT_EQUAL_INT(320, w); TEST_ASSERT_EQUAL_INT(480, h);
    orient_size(1, 320, 480, &w, &h); TEST_ASSERT_EQUAL_INT(480, w); TEST_ASSERT_EQUAL_INT(320, h);
    orient_size(2, 320, 480, &w, &h); TEST_ASSERT_EQUAL_INT(320, w); TEST_ASSERT_EQUAL_INT(480, h);
    orient_size(3, 240, 320, &w, &h); TEST_ASSERT_EQUAL_INT(320, w); TEST_ASSERT_EQUAL_INT(240, h);
}

// Every native point lands inside the turned frame, and no two land on the
// same point: the map is a bijection onto the rotated panel.
static void check_bijection(int nw, int nh) {
    static unsigned char seen[64 * 64];
    for (uint8_t t = 0; t < 4; t++) {
        int w, h;
        orient_size(t, nw, nh, &w, &h);
        for (int i = 0; i < w * h; i++) seen[i] = 0;
        for (int py = 0; py < nh; py++)
            for (int px = 0; px < nw; px++) {
                int x, y;
                orient_map_touch(t, nw, nh, px, py, &x, &y);
                TEST_ASSERT_TRUE(x >= 0 && x < w && y >= 0 && y < h);
                TEST_ASSERT_EQUAL_UINT8(0, seen[y * w + x]);
                seen[y * w + x] = 1;
            }
    }
}

static void test_touch_bijection(void) {
    check_bijection(5, 7);    // non-square, like 320x480 / 240x320
    check_bijection(6, 6);    // square, like the AMOLED-2.16 / LCD-1.54
}

// Turns compose: four quarter turns of the map bring a point home, and two
// equal the half turn.
static void test_touch_turns_compose(void) {
    const int nw = 240, nh = 320;
    int x, y;
    orient_map_touch(1, nw, nh, 10, 20, &x, &y);        // in a 320x240 frame
    int x2, y2;
    orient_map_touch(1, nh, nw, x, y, &x2, &y2);        // turn that frame once more
    int hx, hy;
    orient_map_touch(2, nw, nh, 10, 20, &hx, &hy);
    TEST_ASSERT_EQUAL_INT(hx, x2);
    TEST_ASSERT_EQUAL_INT(hy, y2);
}

// Corners of the native frame land where setRotation draws them: native
// top-left is the turned frame's bottom-left at turn 1, bottom-right at 2,
// top-right at 3.
static void test_touch_corners(void) {
    int x, y;
    orient_map_touch(1, 320, 480, 0, 0, &x, &y);   TEST_ASSERT_EQUAL_INT(0, x);   TEST_ASSERT_EQUAL_INT(319, y);
    orient_map_touch(2, 320, 480, 0, 0, &x, &y);   TEST_ASSERT_EQUAL_INT(319, x); TEST_ASSERT_EQUAL_INT(479, y);
    orient_map_touch(3, 320, 480, 0, 0, &x, &y);   TEST_ASSERT_EQUAL_INT(479, x); TEST_ASSERT_EQUAL_INT(0, y);
    // Out-of-range raw points clamp to the panel first.
    orient_map_touch(0, 320, 480, 999, -5, &x, &y); TEST_ASSERT_EQUAL_INT(319, x); TEST_ASSERT_EQUAL_INT(0, y);
}

// The shipped CYD 2.8R landscape image mapped XPT2046 counts with
// TP_SWAP_XY 1 / TP_INVERT_Y 1 straight into 320x240. The helper, fed the
// portrait-calibrated point, must agree to within the integer scaling.
static void test_matches_cyd_28r_landscape_image(void) {
    for (uint32_t a = 0; a <= 4095; a += 91)
        for (uint32_t b = 0; b <= 4095; b += 117) {
            const int old_x = (int)((b * 319u) / 4095u);
            const int old_y = (int)(((4095u - a) * 239u) / 4095u);
            const int px = (int)((a * 239u) / 4095u);
            const int py = (int)((b * 319u) / 4095u);
            int x, y;
            orient_map_touch(1, 240, 320, px, py, &x, &y);
            TEST_ASSERT_INT_WITHIN(1, old_x, x);
            TEST_ASSERT_INT_WITHIN(1, old_y, y);
        }
}

// The LCD-1.54's own switch (PR #286, hardware-tested) for a square panel.
static void test_matches_lcd_154_switch(void) {
    const int W = 240, H = 240;
    for (int px = 0; px < W; px += 17)
        for (int py = 0; py < H; py += 13)
            for (uint8_t t = 0; t < 4; t++) {
                int ex, ey;
                switch (t) {
                case 1:  ex = py;         ey = W - 1 - px; break;
                case 2:  ex = W - 1 - px; ey = H - 1 - py; break;
                case 3:  ex = H - 1 - py; ey = px;         break;
                default: ex = px;         ey = py;         break;
                }
                int x, y;
                orient_map_touch(t, W, H, px, py, &x, &y);
                TEST_ASSERT_EQUAL_INT(ex, x);
                TEST_ASSERT_EQUAL_INT(ey, y);
            }
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_supported);
    RUN_TEST(test_default_and_resolve);
    RUN_TEST(test_size);
    RUN_TEST(test_touch_bijection);
    RUN_TEST(test_touch_turns_compose);
    RUN_TEST(test_touch_corners);
    RUN_TEST(test_matches_cyd_28r_landscape_image);
    RUN_TEST(test_matches_lcd_154_switch);
    return UNITY_END();
}
