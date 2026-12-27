// The renderer as valgrind's lackey is to see it (psram.py): a few pictures of some acts,
// the changed strips copied into a frame buffer as voxel_wire.cpp's Rgb does.
//   psram <w> <h> <corner> <rows of a strip>
// Says first where everything is: P in PSRAM, F the frame buffer there, R in
// flash, and M, whose words are written at the beginning and the end of a picture.
#include "world.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static volatile int mark[2];
static void told(char what, const void* p, size_t n) { printf("%c %lx %lx\n", what, (unsigned long)p, (unsigned long)p + n); }
static void* memory(unsigned n, int fast) {
    void* p = calloc(1, n);
    if (fast < 2) told('P', p, n);     // as world_memory() in voxel_panel.cpp
    return p;
}
static uint16_t *fb, *strip;
static int w, h, lines;

static void picture(void) {
    int x, y, ww, wh, a, b, c, d;
    vg_step(40);
    vg_window(&x, &y, &ww, &wh);
    vg_strips(y, lines);
    vg_blocks_share(); vg_prep(); vg_shapes(0); vg_shapes(1);
    vg_sending(0);
    while (vg_dirty(&a, &b, &c, &d)) {}
    for (int i = 0; i * lines < wh; i++) {
        const int top = y + i * lines, n = top + lines > y + wh ? y + wh - top : lines;
        vg_rows(top, top + n, strip, x, ww);
        if (!vg_strip_due(i, strip, n * ww)) continue;
        for (int j = 0; j < n; j++) {
            volatile uint32_t* to = (volatile uint32_t*)(fb + (top + j) * w + x);
            const uint32_t* from = (const uint32_t*)(strip + j * ww);
            for (int k = 0; k < ww / 2; k++) to[k] = (from[k] & 0x00ff00ff) << 8 | (from[k] >> 8 & 0x00ff00ff);
        }
    }
}
int main(int argc, char** argv) {
    if (argc < 5) return 2;
    w = atoi(argv[1]); h = atoi(argv[2]); lines = atoi(argv[4]);
    char line[400];
    for (FILE* f = fopen("/proc/self/maps", "r"); f && fgets(line, sizeof(line), f);) {
        unsigned long from, to;
        char may[8] = "";
        if (strstr(line, argv[0]) && sscanf(line, "%lx-%lx %7s", &from, &to, may) == 3 && !strncmp(may, "r--", 3)) printf("R %lx %lx\n", from, to);
    }
    told('M', (void*)mark, sizeof(mark));
    uint16_t* const glass = calloc((size_t)w * h, 2);
    fb = aligned_alloc(64, (size_t)w * h * 2);
    memset(fb, 0, (size_t)w * h * 2);
    strip = malloc((size_t)w * lines * 2);
    told('P', glass, (size_t)w * h * 2);
    told('F', fb, (size_t)w * h * 2);
    vg_alloc = memory;
    if (!vg_glass(w, h, atoi(argv[3])) || !vg_init(glass)) return 4;
    VgNow now = {.hour = 14, .epoch = 1798200000u, .used = {42, 33}, .fable = 20, .pace = {55, 45}, .level = {1, 1}, .clock = "14:00"};
    vg_now(&now);
    for (int act = -1; act < vg_acts(); act += 4) {        // some of everything; -1 what he does by himself
        vg_reset();
        vg_level = 2;
        if (act >= 0) vg_play(act);
        for (int i = 0; i < 45; i++) vg_step(40);
        picture();
        printf("A %s\n", act < 0 ? "home" : vg_name(act));
        fflush(stdout);
        for (int i = 0; i < 3; i++) { mark[0] = 1; picture(); mark[1] = 1; }
    }
    return 0;
}
