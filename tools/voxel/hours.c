// What does an hour of his look like? Lives through some, at every level of how
// hard Claude works, and counts: where he was and how often, and how long he was
// home, in every age of the town. Wrong: one of the age's places never comes, or
// the same one twice within four minutes. Draws nothing. Knows the inside of the
// renderer.
//
//   hours <width> <height> <corner, -1 round> [hours, 1] [seed, 1] [and say every trip]
#include "world_internal.h"
#include <stdio.h>
#include <stdlib.h>

#define STEP 30.0f
static const struct { const char* name; int level; float gap; } LEVELS[] = {
    {"quiet", 0, 240000}, {"a little", 1, 240000}, {"busy", 1, 45000}, {"flat out", 2, 45000}};      // as voxel.cpp has them

static void* zeroed(unsigned n, int fast) { (void)fast; return calloc(1, n); }

int main(int count, char** v) {
    if (count < 4) return 2;
    const int w = atoi(v[1]), h = atoi(v[2]), corner = atoi(v[3]);
    const float hours = count > 4 ? atof(v[4]) : 1;
    vg_seed = count > 5 ? atoi(v[5]) : 1;
    int bad = 0;
    vg_alloc = zeroed;
    vg_release = free;
    if (!vg_glass(w, h, corner < 0 ? VG_ROUND : corner) || !vg_init(malloc(w * h * 2))) { puts("no world on this glass"); return 0; }
    const int goes_out = glass.right - glass.left >= 55 * layout.pixels[0];        // has_trips() in world_player.c
    for (int l = 0; l < 4 * TOWN_AGES; l++) {
        const int level = l % 4, age = l / 4;
        double left[N_ACTS];
        vg_town = age * 1000;
        if (!level) printf("%d\n", 1650 + 100 * age);
        for (int i = 0; i < N_ACTS; i++) left[i] = -1e9;
        int trips[N_ACTS] = {0}, after[N_ACTS][N_ACTS] = {{0}}, before = -1, last[N_ACTS], all = 0, closest = 1000, was = -1, in_room = 0;
        double home = 0, out = 0;
        VgNow now = {.hour = 9, .used = {42, 67}, .fable = 31, .pace = {55, 48}, .level = {1, 2}, .clock = "9:00"};
        for (int i = 0; i < N_ACTS; i++) last[i] = -1000;
        vg_level = LEVELS[level].level;
        vg_gap = LEVELS[level].gap;
        vg_now(&now);
        world_forget();                // from the beginning
        printf("%-9s", LEVELS[level].name);
        if (count > 6) puts("");
        const double end = hours * 3600e3;
        for (double t = 0; t < end; t += STEP) {
            if ((int)(t / STEP) % 33 == 0) { now.hour = 9 + (float)(t / 3600e3); now.hour -= 24 * (int)(now.hour / 24); vg_now(&now); }
            world_run(STEP);
            if (!PLACES[stage_top()->place].inside) in_room = 0;
            if (player.act != was) {
                was = player.act;
                if (ACTS[was].kind == KIND_TRIP && !in_room) {
                    in_room = PLACES[stage_top()->place].inside != 0;           // whatever he does in there now belongs to it
                    trips[was]++;
                    if (t - left[was] < 240e3) { bad = 1; printf(" %s again after %.0f s ", vg_name(was), (t - left[was]) / 1000); }
                    left[was] = t;
                    if (before >= 0) after[before][was]++;
                    before = was;
                    if (all - last[was] < closest) closest = all - last[was];
                    last[was] = all++;
                    if (count > 6) printf("  %7.1f %s\n", t / 1000, vg_name(was));
                } else if (count > 7) printf("  %7.1f   %s\n", t / 1000, vg_name(was));
            }
            if (stage_top()->place == PLACE_HOME) home += STEP;
            if (ACTS[player.act].kind == KIND_TRIP) out += STEP;
        }
        printf(" %3.0f trips an hour (%2.0f %% of it), %2.0f %% at home", all / hours, 100 * out / end, 100 * home / end);
        printf("\n         ");
        for (int i = 0; i < N_ACTS; i++) if (ACTS[i].kind == KIND_TRIP) { printf(" %s %.0f", vg_name(i), trips[i] / hours); bad |= goes_out && LEVELS[level].level == 2 && (trips[i] > 0) != trip_in(i, age); }
        int guess = 0;                 // so often one is right who always names what mostly follows
        for (int i = 0; i < N_ACTS; i++) {
            int most = 0;
            for (int k = 0; k < N_ACTS; k++) if (after[i][k] > most) most = after[i][k];
            guess += most;
        }
        if (all) printf(". Never there again before %d others; the next one guessed: %.0f %%", closest - 1, 100.0 * guess / all);
        puts("");
    }
    return bad;
}
