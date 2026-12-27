// theme_clawd_art: Clawd's sprite follows TH_CLAWD by a palette swap, and
// the default palette leaves the official art exactly as it is. The default
// palette on a 1-bit panel (hal/mono_panel.h).
//   pio test -d firmware -e native -f test_theme
#include <unity.h>
#include "theme_palette.h"
#include "fable.h"
#include "clawd_anim.h"
#include "hal/mono_panel.h"
#include <string.h>

void setUp(void) {}
void tearDown(void) {}

// The live palettes the sprites draw with (clawd_anim.cpp), copied out.
static uint16_t art[64][CLAWD_PALETTE_SIZE];
static void snapshot(void) {
    for (int i = 0; i < clawd_anim_count() && i < 64; i++)
        memcpy(art[i], clawd_anim_at(i)->palette, sizeof(art[i]));
}

static void test_default_clawd_keeps_the_official_colours(void) {
    TEST_ASSERT_EQUAL_HEX16(CLAWD_ART_BODY, theme_rgb565(THEME_DEFAULTS[TH_CLAWD]));
    TEST_ASSERT_TRUE(clawd_anim_count() > 0 && clawd_anim_count() <= 64);
    snapshot();
    bool body = false;
    for (int i = 0; i < clawd_anim_count(); i++)
        for (int c = 0; c < CLAWD_PALETTE_SIZE; c++) {
            TEST_ASSERT_EQUAL_HEX16_MESSAGE(art[i][c], theme_clawd_art(art[i][c], THEME_DEFAULTS[TH_CLAWD]),
                                            clawd_anim_at(i)->name);
            body |= art[i][c] == CLAWD_ART_BODY;
        }
    TEST_ASSERT_TRUE_MESSAGE(body, "the art still uses the body orange this recolours");
}

// A new TH_CLAWD repaints every animation's body, and the default brings
// the official colours back.
static void test_sprites_follow_the_palette(void) {
    snapshot();
    uint32_t p[TH_COUNT];
    memcpy(p, THEME_DEFAULTS, sizeof(p));
    p[TH_CLAWD] = 0x647d99;
    theme_palette_set(p);
    clawd_anim_recolor();
    for (int i = 0; i < clawd_anim_count(); i++)
        for (int c = 0; c < CLAWD_PALETTE_SIZE; c++)
            TEST_ASSERT_EQUAL_HEX16(theme_clawd_art(art[i][c], 0x647d99), clawd_anim_at(i)->palette[c]);
    TEST_ASSERT_EQUAL_HEX16(theme_rgb565(0x647d99), clawd_anim("walking")->palette[1]);
    theme_palette_set(THEME_DEFAULTS);
    clawd_anim_recolor();
    for (int i = 0; i < clawd_anim_count(); i++)
        TEST_ASSERT_EQUAL_HEX16_ARRAY(art[i], clawd_anim_at(i)->palette, CLAWD_PALETTE_SIZE);
}

static void test_new_clawd_recolours_only_his_body(void) {
    const uint32_t blue = 0x647d99;
    const uint16_t body = theme_clawd_art(CLAWD_ART_BODY, blue);
    const uint16_t shade = theme_clawd_art(CLAWD_ART_SHADE, blue);
    TEST_ASSERT_EQUAL_HEX16(theme_rgb565(blue), body);
    // The shaded side is darker in every channel, as in the art.
    TEST_ASSERT_TRUE((shade >> 11) < (body >> 11));
    TEST_ASSERT_TRUE(((shade >> 5) & 0x3f) < ((body >> 5) & 0x3f));
    TEST_ASSERT_TRUE((shade & 0x1f) < (body & 0x1f));
    // Eyes, outlines and props keep their own colours.
    TEST_ASSERT_EQUAL_HEX16(0x0000, theme_clawd_art(0x0000, blue));
    TEST_ASSERT_EQUAL_HEX16(0x10A2, theme_clawd_art(0x10A2, blue));
    TEST_ASSERT_EQUAL_HEX16(0xBAA6, theme_clawd_art(0xBAA6, blue));   // the basketball
    // Black stays black, white stays bright.
    TEST_ASSERT_EQUAL_HEX16(0x0000, theme_clawd_art(CLAWD_ART_SHADE, 0x000000));
    TEST_ASSERT_EQUAL_HEX16(0xFFFF, theme_clawd_art(CLAWD_ART_BODY, 0xffffff));
}

// The empty rings of a round panel are Dark's card there, and to be seen in every theme (the app's themes.rs).
static void test_ring_track(void) {
    TEST_ASSERT_EQUAL_HEX32(THEME_DEFAULTS[TH_PANEL], theme_ring_track());
    uint32_t light[TH_COUNT];
    memcpy(light, THEME_DEFAULTS, sizeof(light));
    light[TH_BG] = 0xfaf9f5;
    light[TH_DIM] = 0x5e5d59;
    theme_palette_set(light);
    TEST_ASSERT_EQUAL_HEX32(0xdeddd9, theme_ring_track());
    theme_palette_set(THEME_DEFAULTS);
}

static void test_rgb565(void) {
    TEST_ASSERT_EQUAL_HEX16(0xF800, theme_rgb565(0xff0000));
    TEST_ASSERT_EQUAL_HEX16(0x07E0, theme_rgb565(0x00ff00));
    TEST_ASSERT_EQUAL_HEX16(0x001F, theme_rgb565(0x0000ff));
    TEST_ASSERT_EQUAL_HEX16(0x10A2, theme_rgb565(0x141413));   // the face's eyes, as in the art
}

// `fc`: six hex digits, apart from `th`; the live value starts at the
// Dark theme's violet and reports a change once.
static void test_fable_colour(void) {
    uint32_t v = 7;
    TEST_ASSERT_FALSE(theme_parse_rgb("", &v));
    TEST_ASSERT_FALSE(theme_parse_rgb("12345", &v));
    TEST_ASSERT_FALSE(theme_parse_rgb("1234567", &v));
    TEST_ASSERT_FALSE(theme_parse_rgb("12345g", &v));
    TEST_ASSERT_FALSE(theme_parse_rgb(nullptr, &v));
    TEST_ASSERT_EQUAL_HEX32(7, v);   // untouched
    TEST_ASSERT_TRUE(theme_parse_rgb("BD93f9", &v));
    TEST_ASSERT_EQUAL_HEX32(0xbd93f9, v);
    TEST_ASSERT_EQUAL_HEX32(FABLE_COLOR_DEFAULT, theme_fable_hex());
    TEST_ASSERT_FALSE(theme_fable_set(FABLE_COLOR_DEFAULT));
    TEST_ASSERT_TRUE(theme_fable_set(0xbd93f9));
    TEST_ASSERT_FALSE(theme_fable_set(0xbd93f9));
    TEST_ASSERT_EQUAL_HEX32(0xbd93f9, theme_fable_hex());
    theme_fable_set(FABLE_COLOR_DEFAULT);
}

// A mono_panel board keeps the default palette: backgrounds print as paper,
// everything drawn on them as ink, and the mono pill's grey as ink too, but
// closer to the threshold than any palette ink (theme_palette.h says why).
static void test_mono_panel_prints_the_default_palette(void) {
    const ThemeColor paper[] = { TH_BG, TH_PANEL, TH_BAR_BG };
    const ThemeColor ink[] = { TH_TEXT, TH_DIM, TH_ACCENT, TH_GREEN, TH_AMBER, TH_RED };
    for (ThemeColor c : paper)
        TEST_ASSERT_FALSE(mono_ink565(theme_rgb565(THEME_DEFAULTS[c])));
    const uint8_t pill = mono_luma565(theme_rgb565(THEME_MONO_PILL_HEX));
    TEST_ASSERT_TRUE(pill >= MONO_INK_LUMA);
    for (ThemeColor c : ink) {
        TEST_ASSERT_TRUE(mono_ink565(theme_rgb565(THEME_DEFAULTS[c])));
        TEST_ASSERT_TRUE(pill < mono_luma565(theme_rgb565(THEME_DEFAULTS[c])));
    }
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_default_clawd_keeps_the_official_colours);
    RUN_TEST(test_sprites_follow_the_palette);
    RUN_TEST(test_new_clawd_recolours_only_his_body);
    RUN_TEST(test_ring_track);
    RUN_TEST(test_rgb565);
    RUN_TEST(test_mono_panel_prints_the_default_palette);
    RUN_TEST(test_fable_colour);
    return UNITY_END();
}
