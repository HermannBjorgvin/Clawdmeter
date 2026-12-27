// Is every place whole, however often he goes to the meters and back? Trips at
// random, with changes, taps halfway, alerts and slow pictures in between.
// Knows the inside of the renderer.
//
//   places <w> <h> <corner, -1 round> <seeds> [the first one] [natural]
//
// natural: he goes only where he goes by himself, one place after the other.
//
// In every picture: no place is on the stage twice while both can be seen. He
// is where he belongs in each of them (as far from its middle as on a trip that
// nobody interrupts, which is measured first). And now and then the picture is
// drawn again by a renderer that remembers nothing: it has to be the same.
#include "world_change.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void tool_meters(int w, int h, int round, const VgNow* n, const char* reset0, const char* reset1, const char* word, VgMeters* m);
void tool_him(const char* how, int w, int h, VgMeters* m);

static uint16_t *background_, *now, *again;
static VgMeters meters;
static int bad, seed, drawn, compared, natural;
static uint8_t trips[N_ACTS];                             // every act that is one
static int trip_count;
static float least[N_ACTS], most[N_ACTS];                  // how far from the place's middle he gets

static int chance(int n) { return rand() % n == 0; }
static void* zeroed(unsigned n, int fast) { (void)fast; return calloc(1, n); }
static void picture(uint16_t* p) {
    vg_blocks_share();
    vg_prep();
    vg_shapes(0);
    vg_shapes(1);
    for (int y = 0; y < glass.h; y += 16) vg_rows(y, y + 16 < glass.h ? y + 16 : glass.h, p + y * glass.w, 0, glass.w);
}
// Each kind of thing once for each place and seed.
static uint32_t said[3];
#define WRONG(kind, place, ...) do { if (!(said[kind] >> (place) & 1)) { said[kind] |= 1u << (place); bad++; printf("seed %d, %s: ", seed, ACT_NAMES[player.act]); printf(__VA_ARGS__); puts(""); } } while (0)

// Where he is in it. What he does on his own lap has its place there, wherever that lap began.
static float in_place(const Stage* s) { return s->place == PLACE_HOME ? lap_x(pic.x) : pic.x + s->base - s->arrival; }
static void check(void) {
    if (change.on && !change.world) return;             // only the meters are on the glass
    drawn++;
    // The land of a stage that is all under a later one can't be seen.
    for (int a = 0; a < stage_count; a++) for (int b = a + 1; b < stage_count; b++) {
        if (stages[a].place != stages[b].place || stages[a].base == stages[b].base) continue;
        const Stage* over = &stages[a + 1];
        const float reach = ((pic.ms - over->t0) * .001f - over->dur - .1f) * over->speed;
        const float wide = 60 + FAR_Z * (glass.right - glass.left) / 2 / glass.focal, corner = sqrtf(wide * wide + FAR_Z * FAR_Z) + fabsf(over->x - pic.cam_x);
        if (reach < corner) WRONG(0, stages[a].place, "the place %d is there twice, %d cells apart, %.0f ms after the second (stage %d and %d of %d)", stages[a].place,
                                  stages[b].base - stages[a].base, pic.ms - stages[b].t0, a, b, stage_count);
    }
    // Only where he stays in one spot: on the others he gets about.
    if (!change.on && ACTS[player.act].kind == KIND_TRIP && most[player.act] - least[player.act] < 40 && stage_count == 1 && stages[0].place == act_place(player.act) && least[player.act] <= most[player.act]) {
        const float x = in_place(&stages[0]);
        if (x < least[player.act] - 6 || x > most[player.act] + 6) WRONG(1, stages[0].place, "he is at %.0f of the place, and always between %.0f and %.0f otherwise", x, least[player.act], most[player.act]);
    }
}
static void compare(void) {
    blocks_share_reset(0, row_count);
    shapes_reset();
    picture(now);
    memset(remembered, 0, MAX_REMEMBERED * sizeof(Remembered));
    blocks_share_reset(0, row_count);
    shapes_reset();
    picture(again);
    compared++;
    int differ = 0, one = 0;
    for (int i = 0; i < glass.w * glass.h; i++) if (now[i] != again[i]) { differ++; one = i; }
    if (differ) WRONG(2, stage_top()->place, "%d pixels are others than without memory, one at %d, %d", differ, one % glass.w, one / glass.w);
}
// Snow comes and goes in between: what is remembered of a block has to follow it.
static void step(float dt) {
    if (chance(250)) vg_weather = rand() % 3;
    if (chance(250)) vg_snow(rand() % 5 / 3.0f - .4f, rand() % 4 / 3.0f);
    vg_step(dt);
    check();
    if (!change.on && chance(150)) compare();
}
static void been_at(int act, float a, float b) {
    if (a > b) return;
    least[act] = least[act] > most[act] ? a : fminf(least[act], a);
    most[act] = most[act] < least[act] ? b : fmaxf(most[act], b);
}
// In his room he goes from one thing to the next, and does some of them elsewhere than when he is sent for them. That begins
// when he is sent there while he is there.
static void at_home(void) {
    const int told_seed = vg_seed;
    for (int visit = 0; visit < 24; visit++) {
        vg_town = 2000 + visit % 4 * 1000;
        vg_seed = told_seed + visit;
        vg_reset();
        for (int n = 0; n < 60; n++) vg_step(20);
        vg_play(ACT_IDEA);
        for (int n = 0, was = 0; n < 6000; n++) {
            vg_step(20);
            const int there = stage_top()->place == PLACE_ROOM;
            if (there && !was) vg_play(ACT_IDEA);
            if (was && !there) break;
            was = there;
            const float x = pic.x + stage_top()->base - stage_top()->arrival;
            if (there && ACTS[player.act].kind == KIND_TRIP) been_at(player.act, x, x);
        }
    }
    vg_seed = told_seed;
}
// Each trip once, and nobody interrupts it.
static void undisturbed(void) {
    for (int i = 0; i < N_ACTS; i++) { least[i] = 1; most[i] = -1; }
    for (int i = 0; i < trip_count; i++) for (int lap = 0; lap < 3; lap++) {
        const int act = trips[i];
        float a = 1e6f, b = -1e6f;
        vg_reset();
        for (int n = 0; n < 60 + lap * 170; n++) vg_step(20);
        vg_play(act);
        for (int n = 0, was = 0; n < 6000; n++) {
            vg_step(20);
            const int there = player.act == act;
            if (was && !there) break;
            was = there;
            if (!there || stage_count > 1 || stages[0].place != act_place(act)) continue;
            const float x = in_place(&stages[0]);
            a = fminf(a, x);
            b = fmaxf(b, x);
        }
        been_at(act, a, b);
    }
    at_home();
}
static void go(int back) {
    static const char* const acts[] = {"walks", "dancing", "laptop", "skateboard", "", "", ""};
    tool_meters(glass.w, glass.h, layout.round, &told, "Resets in 1h 36m", "Resets in 3d 18h", "* Elucidating...", &meters);
    if (!back) tool_him(acts[rand() % 7], glass.w, glass.h, &meters);
    vg_change(&meters, back);
}
static void one(void) {
    srand(seed);
    memset(said, 0, sizeof(said));
    vg_town = 2000 + seed % 4 * 1000;  // before that he plays and dances at home
    vg_reset();
    vg_level = rand() % 3;
    vg_gap = chance(2) ? 500 : 45000;
    int busy = rand() % 3;
    for (int n = rand() % 200; n; n--) step(20);
    for (int changes = 3 + rand() % 4, world = 1; changes; changes--) {
        if (world) {
            const int act = chance(2) ? ACT_DANCE : trips[rand() % trip_count];
            if (!natural && !chance(3)) vg_play(act);
            for (int n = rand() % (chance(3) ? 700 : 150); n; n--) step(busy == 2 && chance(9) ? rand() % 100 : 14 + rand() % 25);
            if (chance(5)) { vg_call(chance(2) ? 2000 : 120000); for (int n = rand() % 200; n; n--) step(25); }
            if (!natural && chance(4)) vg_play(act);
        }
        go(world);
        const int turns = chance(2) ? 0 : 1 + rand() % 5;
        int left = turns;
        for (int n = 0; vg_changing() == 1 && n < 3000; n++) {
            step(busy == 1 && chance(6) ? rand() % 400 : 16 + rand() % 30);
            if (left && chance(12)) { vg_change_turn(!vg_change_to_world()); left--; }
            if (chance(200)) vg_change_jump();
        }
        world = change.on ? 0 : 1;
        vg_change_end();
    }
    for (int n = 200 + rand() % 600; n; n--) step(16 + rand() % 25);
    if (!change.on) compare();
}
int main(int count, char** v) {
    if (count < 5) return 2;
    const int w = atoi(v[1]), h = atoi(v[2]), corner = atoi(v[3]);
    background_ = malloc(w * h * 2);
    now = malloc(w * h * 2);
    again = malloc(w * h * 2);
    vg_alloc = zeroed;
    vg_release = free;
    if (!vg_glass(w, h, corner < 0 ? VG_ROUND : corner) || !vg_init(background_)) { puts("no world on this glass"); return 0; }
    told.hour = 13;
    told.epoch = 1770000000u;
    told.used[0] = 62;
    told.used[1] = 48;
    told.fable = 20;
    told.pace[0] = told.pace[1] = 50;
    told.level[0] = told.level[1] = 1;
    snprintf(told.clock, sizeof(told.clock), "10:24 AM");
    snprintf(told.word, sizeof(told.word), "Elucidating");
    vg_now(&told);
    for (int i = 0; i < N_ACTS; i++) if (ACTS[i].kind == KIND_TRIP) trips[trip_count++] = i;
    vg_town = 4000;
    undisturbed();
    natural = count > 6;
    const int first = count > 5 ? atoi(v[5]) : 1, last = first + atoi(v[4]);
    for (seed = first; seed < last; seed++) one();
    printf("%d x %d: %d seeds, %d pictures, %d of them compared, %d wrong\n", w, h, last - first, drawn, compared, bad);
    return bad != 0;
}
