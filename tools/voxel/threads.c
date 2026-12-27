// The renderer on two threads, cut the way voxel_panel.cpp gives it to the two
// cores, under the thread sanitizer (threads.py): does anything of it reach for
// what the other core is at?
#include "world_internal.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void tool_meters(int w, int h, int round, const VgNow* n, const char* reset0, const char* reset1, const char* word, VgMeters* m);

// Where both put down shapes they count them together, on purpose (shape_put).
const char* __tsan_default_suppressions(void) { return "race_top:shape_put\nrace_top:vg_shapes\n"; }

enum { LINES = 12, REST = 9 };         // of a strip; and so many of them the other core paints alone (voxel_panel.cpp)
static uint16_t strip[2][VG_MAX_W * LINES];
static int wx, wy, ww, wh, pictures, wrong;

typedef enum { BLOCKS, SHAPES, PAINT, REST_OF_IT } Job;
static void paint(int core, int i) {
    vg_rows(wy + i * LINES, wy + (i + 1) * LINES, strip[core], wx, ww);
    vg_strip_due(i, strip[core], ww * LINES);
}
static void* other_core(void* job) {
    this_core = 0;
    switch ((Job)(intptr_t)job) {
    case BLOCKS: vg_blocks_share(); break;
    case SHAPES: vg_shapes(0); break;
    case PAINT: for (int i = 0; i < wh / LINES - REST; i += 2) paint(0, i); break;
    case REST_OF_IT: for (int i = wh / LINES - REST; i < wh / LINES; i++) paint(0, i); break;
    }
    return 0;
}
static pthread_t begins(Job job) { pthread_t t; pthread_create(&t, 0, other_core, (void*)(intptr_t)job); return t; }
static void join(pthread_t t) { pthread_join(t, 0); }

// What voxel.cpp may call between two pictures, before voxel_panel_join().
static void between(void) {
    char where[96];
    float cover, fall;
    vg_changing(); vg_change_to_world(); vg_change_at();
    vg_snow_now(&cover, &fall);
    vg_where(where, sizeof(where));
    vg_name(vg_act());
    vg_snow(pictures / 90 & 1, pictures / 50 & 1);
    if (pictures % 40 == 0) vg_calm();
    if (pictures % 70 == 0) vg_leave();
    if (pictures % 90 == 0) vg_cheer();
    if (pictures % 130 == 0) vg_call(3000);
    if (wrong && vg_changing() == 2) vg_change_end();       // needs a join first
}
static void picture(float dt) {
    pthread_t t;
    pictures++;
    this_core = 1;
    vg_step(dt);
    vg_window(&wx, &wy, &ww, &wh);
    vg_strips(wy, LINES);
    t = begins(BLOCKS); vg_blocks_share(); join(t);
    vg_prep();
    t = begins(SHAPES); vg_shapes(1); join(t);
    vg_sending(0);
    t = begins(PAINT); for (int i = 1; i < wh / LINES - REST; i += 2) paint(1, i); join(t);
    t = begins(REST_OF_IT); between(); join(t);
}
static void changes(const VgMeters* m, int from_world) {
    if (!vg_change(m, from_world)) return;
    for (int i = 0; i < 400 && vg_changing() == 1; i++) picture(33);
    if (vg_changing()) vg_change_end();
}

int main(int argc, char** argv) {
    const int w = atoi(argv[1]), h = atoi(argv[2]), corner = atoi(argv[3]);
    static VgMeters meters;
    VgNow now = {.hour = 14, .epoch = 1798236000u, .used = {42, 33}, .fable = 20, .pace = {55, 45}, .level = {1, 1}, .clock = "14:30"};
    wrong = argc > 4;
    vg_glass(w, h, corner);
    vg_weather = 2;
    vg_level = 2;
    if (!vg_init(calloc(w * h, 2))) return 1;
    for (int act = 0; act < vg_acts(); act += wrong ? 16 : 1) {
        now.hour = act * 5 % 24;
        vg_town = act * 311 % 6000;
        vg_now(&now);
        vg_play(act);
        for (int i = 0; i < 60; i++) picture(100);
        if (act % 4) continue;
        tool_meters(w, h, corner < 0, &now, "Resets in 2h 10m", "Resets in 3d 4h", "* Elucidating", &meters);
        changes(&meters, 1);
        changes(&meters, 0);
    }
    printf("%d pictures\n", pictures);
    return 0;
}
