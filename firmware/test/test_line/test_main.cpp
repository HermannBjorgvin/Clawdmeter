// Clawd on the line of a round panel: the real mascot_line.cpp under the real
// director, whatever happens around them. There is never more than one of him, he
// never jumps from one place to another, he goes behind the ring and nowhere
// else, and what is painted again is what has changed.
//   pio test -d firmware -e native -f test_line
#include <unity.h>
#include <initializer_list>
#include "glass.h"
#include "../../src/mascot_line.h"
#include "../../src/clawd_director.cpp"

static const uint32_t TICK_MS = 10;
static char broke[160];
static int  was_dx = 0, was_out[ROOM_ROWS];
static bool look_closely = false;      // compare the whole glass after every picture
static bool any_scene = false;         // also one that wouldn't be picked

static void fail(const char* what) {
    if (!broke[0]) snprintf(broke, sizeof(broke), "%s at %lu ms, beat %s:%u", what, (unsigned long)fake_now_ms, director_beat_name(), step);
}
static void run_for(uint32_t ms) {
    for (uint32_t t = 0; t < ms && !broke[0]; t += TICK_MS) {
        fake_now_ms += TICK_MS;
        fake_actors_tick();
        director_tick();
        const int dx = line_dx();
        if (dx != 999 && was_dx != 999 && abs(dx - was_dx) > 2) fail("he jumped");
        // He comes and goes at the ring, or under the face.
        if ((dx == 999) != (was_dx == 999) && !face_visible() && !glass_empty() && was_dx != 999 && abs(was_dx) < 40) fail("he vanished");
        was_dx = dx;
        glass_refresh();
        if (look_closely && !glass_is_right()) fail("something was left standing");
        for (int r = 0; r < ROOM_ROWS; r++) {
            if (abs(glass_out(r) - was_out[r]) > 2) fail("a text jumped");
            was_out[r] = glass_out(r);
        }
        if (!any_scene && !face_visible() && glass_covers_text()) fail("he covers a text");
        const OnScreen s = fake_on_screen();
        if (fake_clawds(s) > 1) fail("two Clawds");
    }
}

static uint32_t fz;
static uint32_t fz_next(void) { fz ^= fz << 13; fz ^= fz >> 17; fz ^= fz << 5; return fz; }
static uint32_t fz_range(uint32_t lo, uint32_t hi) { return lo + fz_next() % (hi - lo + 1); }

static UsageData live_payload(void) {
    UsageData d;
    memset(&d, 0, sizeof(d));
    d.valid = d.ok = true;
    d.session_pct = 10;
    d.session_reset_mins = 120;
    d.activity = d.sessions = -1;
    return d;
}
static void fresh(void) {
    world = { true, 0, false, false, true };
    attention_on = resume_screensaver = joy_pending = false;
    react_anim = NULL;
    ClawdTuning fast;
    clawd_tuning_fast(&fast);
    clawd_tuning_set_base(&fast);
    clawd_set_liveliness(CLAWD_LIVELINESS_DEFAULT);
    clawd_set_screensaver(CLAWD_SCREENSAVER_DEFAULT_MIN);
    clawd_set_tap_face(true);
    clawd_set_attn_anim(CLAWD_ATTN_ANIM_DEFAULT_S);
    face_hide_now();
    mascot_destroy();
    glass_says(55, 50, 52);
    mascot_create(NULL, 0, 0, 0);
    director_init();
    was_dx = 0;
    memset(was_out, 0, sizeof(was_out));
    signals_clear();
    UsageData d = live_payload();
    d.activity = 0;
    signals_ingest_at(&d, fake_now_ms);
    glass_refresh();
}
void setUp(void) { broke[0] = 0; fresh(); }
void tearDown(void) { look_closely = any_scene = false; }
static void all_well(void) { TEST_ASSERT_TRUE_MESSAGE(!broke[0], broke); }

static bool seen[sizeof(BEAT_NAMES) / sizeof(BEAT_NAMES[0])];

static void fuzz(uint32_t seed, uint32_t total_ms) {
    fz = seed;
    fresh();
    float pct = 10;
    uint32_t es = 0;
    for (uint32_t t = 0; t < total_ms && !broke[0];) {
        const uint32_t gap = fz_range(50, 5000);
        run_for(gap);
        t += gap;
        seen[beat] = true;
        UsageData d = live_payload();
        SignalsUpdate sig;
        memset(&sig, 0, sizeof(sig));
        switch (fz_next() % 14) {
        case 0: case 1: world.activity = (int)fz_range(0, 3); break;
        case 2: case 3: sig.event_fired = true; sig.event = "psb"[fz_next() % 3]; sig.event_seq = ++es; break;
        case 4:         pct += 1; break;
        case 5:         sig.session_reset = true; pct = 0; break;
        case 6:         director_alert("needs you"); continue;
        case 7:         director_alert_clear(); continue;
        case 8: case 9: director_tap((int)fz_range(0, GLASS - 1)); continue;
        case 10:        world.meters_live = fz_next() % 4 != 0; continue;
        case 11: case 12: {
            static const char* const BEATS[] = { "show", "screensaver", "lurk", "peek", "joy", "home" };
            director_debug(BEATS[fz_next() % 6]);
            continue;
        }
        default: break;
        }
        d.session_pct = pct;
        director_on_payload(&d, &sig);
    }
    // Left alone he ends up home, or in the screensaver.
    director_alert_clear();
    world.meters_live = true;
    world.activity = 0;
    run_for(2 * 60 * 1000);
    if (strcmp(director_beat_name(), "home") && strcmp(director_beat_name(), "screensaver")) fail("stuck");
}

static void test_fuzz(void) {
    memset(seen, 0, sizeof(seen));
    for (uint32_t seed = 1; seed <= 8 && !broke[0]; seed++) fuzz(seed * 2654435761u, 10 * 60 * 1000);
    all_well();
    for (unsigned b = 0; b < sizeof(seen); b++) if (b != B_RUN_HOME) TEST_ASSERT_TRUE_MESSAGE(seen[b], BEAT_NAMES[b]);
}
static void test_only_what_changed_is_painted_and_all_of_it(void) {
    look_closely = true;
    fuzz(4711, 60 * 1000);
    all_well();
}

// Every scene of a show plays where he stands and ends where it began.
static void test_shows_stay_in_the_middle(void) {
    clawd_set_screensaver(0);
    for (int i = 0; i < 8; i++) {
        TEST_ASSERT_TRUE(director_debug("show"));
        for (int t = 0; t < 40 * 1000 && strcmp(director_beat_name(), "home"); t += TICK_MS) {
            run_for(TICK_MS);
            TEST_ASSERT_EQUAL(0, line_dx());
            TEST_ASSERT_FALSE(face_visible());
        }
        TEST_ASSERT_EQUAL_STRING("home", director_beat_name());
        run_for(100);
    }
    all_well();
}
// An alert in the middle of a scene: he ends it, quickly, and calls.
static void test_an_alert_waits_for_no_scene(void) {
    TEST_ASSERT_TRUE(director_debug("show"));
    run_for(6000);
    director_alert("needs you");
    run_for(2500);
    TEST_ASSERT_EQUAL(0, line_dx());
    TEST_ASSERT_TRUE(mascot_in_attention());
    director_tap(200);
    TEST_ASSERT_TRUE(director_take_dismissed());
    run_for(6000);
    TEST_ASSERT_EQUAL_STRING("home", director_beat_name());
    all_well();
}
// Attention animation Off: he doesn't call, but he ends the scene all the same,
// and a tap is heard at once.
static void test_an_alert_ends_a_scene_without_the_animation(void) {
    clawd_set_attn_anim(0);
    TEST_ASSERT_TRUE(director_debug("show"));
    run_for(4000);
    director_alert("needs you");
    run_for(2500);
    TEST_ASSERT_TRUE(mascot_seated());
    director_tap(200);
    run_for(500);
    TEST_ASSERT_EQUAL_STRING("home", director_beat_name());
    all_well();
}
// Every scene lasts as long as it is asked to, wherever its loop begins, and
// then plays on to its end.
static void test_a_scene_lasts(void) {
    any_scene = true;
    director_set_liveliness(1);
    for (const char* name : {"laptop", "dancing", "skateboard", "soccer", "racing car", "cloud", "sailing scene", "jumping happy", "magnifier"}) {
        run_for(3000);
        TEST_ASSERT_TRUE_MESSAGE(line_perform(name, 8000), name);
        int ms = 0;
        for (; ms < 60 * 1000 && !mascot_seated(); ms += TICK_MS) run_for(TICK_MS);
        TEST_ASSERT_GREATER_OR_EQUAL_MESSAGE(8000, ms, name);
        TEST_ASSERT_LESS_THAN_MESSAGE(25 * 1000, ms, name);
    }
    all_well();
}
// "4h 59m left" and "3d 15h left" under "42%" and "57%", and other lengths: every
// scene that is picked has its room in time, and at its end the columns are back.
static void test_the_columns_step_aside(void) {
    director_set_liveliness(1);
    struct { int number, left, right; const char* fit; } const SAYS[] = {
        {55, 57, 52, "laptop1 dancing1 skateboard1 soccer1 racing car1 cloud1 jumping happy1 magnifier1 sailing scene0 trumpet1 basketball1 crab walking1 waving1 walking1 pointing1"},
        {55, 41, 52, "skateboard1 cloud1 racing car1 jumping happy1"},
        {42, 33, 0,  "skateboard1 cloud1 laptop1"},
        {71, 57, 52, "skateboard1 cloud0 racing car0 jumping happy1 dancing1"},           // 100%
        {55, 68, 66, "skateboard0 cloud0 dancing1"},                                      // "Wed 11:59pm"
    };
    for (const auto& s : SAYS) {
        glass_says(s.number, s.left, s.right);
        for (const char* p = s.fit; *p;) {
            char name[24];
            int n = 0;
            for (; *p != '0' && *p != '1'; p++) name[n++] = *p;
            name[n] = 0;
            const bool fits = *p++ == '1';
            if (*p == ' ') p++;
            TEST_ASSERT_EQUAL_MESSAGE(fits, line_fits(name), name);
            if (!fits) continue;
            run_for(1000);
            TEST_ASSERT_TRUE_MESSAGE(line_perform(name, 4000), name);
            int most = 0, turns = 0;           // out once and back once, however often he begins again
            bool back = false;
            for (; (!mascot_seated() || glass_out(ROOM_UNDER)) && !broke[0]; run_for(TICK_MS)) {
                const int is = glass_out(ROOM_UNDER);
                if (is < most && !back) { back = true; turns++; }
                if (back && is > most) { back = false; turns++; }
                most = is;
            }
            TEST_ASSERT_LESS_THAN_MESSAGE(2, turns, name);
            all_well();
            for (int r = 0; r < ROOM_ROWS; r++) TEST_ASSERT_EQUAL_MESSAGE(0, glass_out(r), name);
        }
    }
}
// A fresh window with one column, or numbers too wide to step aside: he is glad
// all the same, and lower. So is every other act he is told to do.
static void test_he_is_glad_under_the_numbers(void) {
    director_set_liveliness(1);
    for (int i = 0; i < 2; i++) {
        if (i) glass_says(71, 57, 52); else glass_says_one(55, 57);
        TEST_ASSERT_FALSE(line_fits(i ? "cloud" : "jumping happy"));
        for (const char* name : {"jumping happy", "cloud", "pointing", "waving"}) {
            run_for(1000);
            TEST_ASSERT_TRUE_MESSAGE(mascot_act(name, 2), name);
            TEST_ASSERT_TRUE_MESSAGE(line_acting(), name);
            for (int t = 0; t < 30 * 1000 && !mascot_seated() && !broke[0]; t += TICK_MS) run_for(TICK_MS);
            all_well();
        }
    }
}
// He is told to end it, to leave or to call at any moment, and what is written
// changes under him: he waits for the columns and never hides a text.
static void test_room_whatever_happens(void) {
    fz = 99;
    director_set_liveliness(1);
    for (int i = 0; i < 200 && !broke[0]; i++) {
        glass_says(55, 40 + fz_range(0, 17), 40 + fz_range(0, 12));
        const char* const names[] = {"skateboard", "racing car", "cloud", "jumping happy"};
        const char* const name = names[i % 4];
        if (!line_fits(name)) fail("no room");
        if (i % 3 == 0) mascot_act(name, 2, true); else line_perform(name, 3000);
        run_for(fz_range(1, 4000) / 10 * 10);
        switch (fz_next() % 5) {
        case 0: mascot_hurry_home(); break;
        case 1: mascot_leave(150); run_for(3000); mascot_return(1, 100); break;
        case 2: mascot_attention(true); run_for(fz_range(1, 300) * 10); mascot_attention(false, true); break;
        case 3: mascot_act("waving", 1); break;
        default: break;
        }
        for (int t = 0; t < 30 * 1000 && !mascot_seated() && !broke[0]; t += TICK_MS) run_for(TICK_MS);
        run_for(fz_range(0, 40) * 10);
    }
    all_well();
}
// Out in time, and moving no longer than it takes.
static void test_the_way_aside(void) {
    glass_says(55, 57, 52);
    const RoomPlan p = room_plan(glass_texts, clawd_anim("cloud"));
    TEST_ASSERT_TRUE(p.fits);
    TEST_ASSERT_EQUAL(4, p.first);
    TEST_ASSERT_EQUAL(39, p.last);
    TEST_ASSERT_EQUAL(p.step[ROOM_LABEL], p.step[ROOM_NUMBER]);
    TEST_ASSERT_INT_WITHIN(3, 10, p.step[ROOM_NUMBER]);
    TEST_ASSERT_INT_WITHIN(3, 28, p.step[ROOM_UNDER]);
    // Not even the car comes up to the battery. Where it stood lower, it would draw in for that.
    TEST_ASSERT_EQUAL(0, p.step[ROOM_MIDDLE]);
    RoomGlass lower = glass_texts;
    TEST_ASSERT_EQUAL(0, room_plan(lower, clawd_anim("racing car")).step[ROOM_MIDDLE]);
    lower.middle.y0 += 63;
    lower.middle.y1 += 63;
    TEST_ASSERT_EQUAL(100, room_plan(lower, clawd_anim("racing car")).step[ROOM_MIDDLE]);
    TEST_ASSERT_TRUE(line_perform("cloud", 8000));
    int ms = 0, began = 0;
    for (; ms < 5000 && glass_out(ROOM_NUMBER) < p.step[ROOM_NUMBER]; ms += TICK_MS) {
        run_for(TICK_MS);
        if (!began && glass_out(ROOM_NUMBER)) began = ms;
    }
    TEST_ASSERT_INT_WITHIN(20, 710, ms);               // his arms reach that far at 710 ms
    TEST_ASSERT_INT_WITHIN(70, 460, began);      // 300 ms before, and its first pixel a moment later
    // One column stands above him: only what stays under it.
    glass_texts.columns = 1;
    for (int r = 0; r < ROOM_ROWS; r++) {
        glass_texts.text[0][r].x0 += 92;
        glass_texts.text[0][r].x1 += 92;
    }
    for (const char* name : {"cloud", "racing car", "skateboard", "jumping happy", "magnifier"}) TEST_ASSERT_FALSE_MESSAGE(line_fits(name), name);
    for (const char* name : {"dancing", "soccer", "trumpet", "basketball", "waving", "walking"}) TEST_ASSERT_TRUE_MESSAGE(line_fits(name), name);
}
// At rest he costs nothing.
static void test_at_rest_nothing_is_painted(void) {
    director_set_liveliness(1);
    run_for(5000);
    int sum = 0;
    for (int t = 0; t < 10 * 1000; t += TICK_MS) { run_for(TICK_MS); sum += painted; }
    TEST_ASSERT_EQUAL(0, sum);
    all_well();
}
static void test_minimal_mode_holds_still(void) {
    mascot_set_minimal(true);
    mascot_attention(true);
    glass_refresh();
    TEST_ASSERT_FALSE(glass_empty());
    for (int t = 0; t < 5000; t += TICK_MS) { fake_now_ms += TICK_MS; mascot_tick(); }
    glass_refresh();
    TEST_ASSERT_EQUAL(0, painted);
    mascot_attention(false);
    TEST_ASSERT_TRUE(mascot_seated());
    mascot_set_minimal(false);
}
static void test_he_stays_inside_the_ring(void) {
    TEST_ASSERT_TRUE(mascot_lurk());
    for (int t = 0; t < 12 * 1000 && !broke[0]; t += TICK_MS) {
        run_for(TICK_MS);
        for (int y = 0; y < GLASS; y += 7)
            for (int x = 0; x < GLASS; x++)
                if (glass[y][x] && hypot(x + .5 - GLASS / 2, y + .5 - GLASS / 2) > GLASS_RIM + 2.5) fail("he shows beyond the ring");
    }
    TEST_ASSERT_TRUE(mascot_seated());
    all_well();
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_fuzz);
    RUN_TEST(test_only_what_changed_is_painted_and_all_of_it);
    RUN_TEST(test_shows_stay_in_the_middle);
    RUN_TEST(test_an_alert_waits_for_no_scene);
    RUN_TEST(test_an_alert_ends_a_scene_without_the_animation);
    RUN_TEST(test_a_scene_lasts);
    RUN_TEST(test_the_columns_step_aside);
    RUN_TEST(test_he_is_glad_under_the_numbers);
    RUN_TEST(test_room_whatever_happens);
    RUN_TEST(test_the_way_aside);
    RUN_TEST(test_at_rest_nothing_is_painted);
    RUN_TEST(test_minimal_mode_holds_still);
    RUN_TEST(test_he_stays_inside_the_ring);
    return UNITY_END();
}
