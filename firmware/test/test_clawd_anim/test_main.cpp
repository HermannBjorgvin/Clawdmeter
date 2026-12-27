// Clawd's frames as the build packs them (pack_clawd.py), read back row by row.
//   pio test -d firmware -e native -f test_clawd_anim
#include <unity.h>
#include "clawd_anim.h"
#include <string.h>

void setUp(void) {}
void tearDown(void) {}

// Whoever draws gives a buffer one stage wide.
static void test_every_row_is_as_wide_as_its_frame(void) {
    TEST_ASSERT_TRUE(clawd_anim_count() > 0);
    for (int i = 0; i < clawd_anim_count(); i++) {
        const ClawdAnim* a = clawd_anim_at(i);
        TEST_ASSERT_TRUE_MESSAGE(a->ox + a->w <= CLAWD_ART_W && a->oy + a->h <= CLAWD_ART_H, a->name);
        TEST_ASSERT_TRUE_MESSAGE(a->loop_start <= a->loop_end && a->loop_end < a->frame_count, a->name);
        for (int f = 0; f < a->frame_count; f++)
            for (int r = 0; r < a->h; r++) {
                uint8_t cells[CLAWD_ART_W + 16];
                memset(cells, 0xEE, sizeof(cells));
                clawd_frame_row(a, f, r, cells);
                for (int x = 0; x < a->w; x++) TEST_ASSERT_TRUE_MESSAGE(cells[x] < CLAWD_PALETTE_SIZE, a->name);
                for (size_t x = a->w; x < sizeof(cells); x++) TEST_ASSERT_EQUAL_HEX8_MESSAGE(0xEE, cells[x], a->name);
            }
    }
}

// The core poses begin with the same Clawd in the same place, so one follows
// the other without a jump.
static void test_the_core_poses_begin_alike(void) {
    const ClawdAnim *walk = clawd_anim("walking"), *wave = clawd_anim("waving");
    TEST_ASSERT_NOT_NULL(walk);
    TEST_ASSERT_NOT_NULL(wave);
    for (int y = 21; y < CLAWD_ART_H; y++) {
        uint8_t a[CLAWD_ART_W], b[CLAWD_ART_W];
        clawd_frame_row(walk, 0, y - walk->oy, a);
        clawd_frame_row(wave, 0, y - wave->oy, b);
        for (int x = 15; x < 39; x++)
            TEST_ASSERT_EQUAL(a[x - walk->ox] == 1, b[x - wave->ox] == 1);      // 1: his orange
    }
    uint8_t feet[CLAWD_ART_W];
    clawd_frame_row(walk, 0, walk->h - 1, feet);
    static const uint8_t legs[24] = {0,0,0,0,1,1,0,0,1,1,0,0,0,0,1,1,0,0,1,1,0,0,0,0};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(legs, feet, 24);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_every_row_is_as_wide_as_its_frame);
    RUN_TEST(test_the_core_poses_begin_alike);
    return UNITY_END();
}
