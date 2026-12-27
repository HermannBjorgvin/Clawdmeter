// Taps on the change between the meters and the world at any moment, as
// voxel.cpp and voxel_panel.cpp do it: the panel only gets the world's window
// and the pieces around it that changed, and of the window only the strips it
// doesn't have yet, and must show the whole picture all the same. Numbers, alerts, the theme and cuts come in between.
//   taps <width> <height> <corner, -1 round> <pictures> <seed>
#include "reset_time.h"
#include "world.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern "C" void tool_meters(int w, int h, int round, const VgNow* n, const char* reset0, const char* reset1, const char* word, VgMeters* m);

extern "C" void tool_him(const char* how, int w, int h, VgMeters* m);
extern "C" int wander_on_its_way(void);

static int W, H, corner;
static uint16_t *glass, *panel, *whole;
static int wx, wy, ww, wh, ended, turned, crossed, bad;
static VgMeters meters;
static float on_the_way;               // for how long, since the last tap
static int tap(int back) { on_the_way = 0; return vg_change(&meters, back); }
static VgNow told;

static void* zeroed(unsigned n, int) { return calloc(1, n); }
static int chance(int n) { return rand() % n == 0; }

static void numbers(void) {
    memset(&told, 0, sizeof(told));
    const int minutes = rand() % 1440, half = rand() % 2;
    told.hour = minutes / 60.0f;
    told.epoch = 1770000000u / 86400 * 86400 + minutes * 60;
    if (!chance(6)) snprintf(told.clock, sizeof(told.clock), half ? "%d:%02d AM" : "%02d:%02d", half ? minutes / 60 % 12 + 1 : minutes / 60, minutes % 60);
    told.none = chance(5);
    told.used[0] = told.none ? -1 : rand() % 101;
    told.used[1] = rand() % 101;
    told.fable = chance(3) ? -1 : rand() % 101;
    for (int r = 0; r < 2; r++) { told.pace[r] = chance(4) ? -1 : rand() % 101; told.level[r] = 1 + rand() % 3; }
    told.stale = chance(5);
    char reset[2][48];
    const int left = rand() % 10080;
    const int mins[2] = {chance(6) ? -1 : rand() % 300, chance(6) ? -1 : left};
    const ResetTimeMode mode = (ResetTimeMode)(rand() % 3);
    for (int r = 0; r < 2; r++) reset_time_format(reset[r], 48, mode, mins[r], (long)told.epoch, 0, half ? 12 : 24, r ? "---" : "Not started");
    told.plain = chance(6);
    if (told.plain) snprintf(told.word, sizeof(told.word), chance(2) ? "Permission needed!" : "Claude needs your permission to use Bash");
    vg_now(&told);
    tool_meters(W, H, corner < 0, &told, reset[0], reset[1], chance(8) ? "Connected…" : "✽ Elucidating…", &meters);
    if (chance(4)) { meters.him.here = rand() % 3; meters.him.x += rand() % 200 - 100; }
    static const char* const busy[6] = {"looks", "jumps", "walks", "back", "large", ""};
    static const char* const acts[6] = {"walks", "laptop", "sailing scene", "jumping happy", "skateboard", "cloud"};
    if (corner < 0) tool_him(chance(2) ? acts[rand() % 6] : "", W, H, &meters);
    else tool_him(busy[chance(3) ? rand() % 5 : 5], W, H, &meters);
    if (chance(6)) meters.battery.alpha = 0, meters.battery.w = 0;
    vg_change_meters(&meters);
}
static void to_panel(int x, int y, int w, int h) {
    if (x < 0 || y < 0 || x + w > W || y + h > H) { printf("a piece outside the panel: %d %d %d %d\n", x, y, w, h); exit(1); }
    for (int j = y; j < y + h; j++) memcpy(panel + j * W + x, glass + j * W + x, w * 2);
}
static int taken;                      // somebody else had the panel: 99 everywhere
static long strips, sent;
static void lose_panel(void) {
    memset(panel, 99, W * H * 2);
    taken = 1;
}
static void picture(float dt, int n) {
    vg_step(dt);
    static int was_change;
    int x, y, w, h;
    const int change = vg_window(&x, &y, &w, &h), all = !change && (was_change || taken);           // around its window the panel has what it was sent last
    was_change = change;
    if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > W || y + h > H) { printf("a window outside the panel: %d %d %d %d\n", x, y, w, h); exit(1); }
    if ((x | y | w | h) & 1 && !(W & 1) && !(H & 1)) { printf("an odd window: %d %d %d %d\n", x, y, w, h); exit(1); }
    wx = x; wy = y; ww = w; wh = h;
    // Strips of so many pixels, as voxel_panel.cpp has them; another number now and then, as when the panel is opened again.
    static int capacity;
    if (capacity < W * 2 || chance(200)) capacity = W * (2 + rand() % 8 * 2);
    int lines = (capacity / ww) & ~1;
    if (lines > 16) lines = 16;
    vg_strips(wy, lines);
    vg_blocks_share();
    vg_prep();
    vg_shapes(0);
    vg_shapes(1);
    vg_sending(all || taken);
    taken = 0;
    if (all) to_panel(0, 0, W, H);
    while (vg_dirty(&x, &y, &w, &h)) to_panel(x, y, w, h);
    static uint16_t* row;
    if (!row) row = (uint16_t*)malloc(VG_MAX_W * 16 * 2);
    for (y = wy; y < wy + wh; y += lines) {
        const int m = y + lines < wy + wh ? lines : wy + wh - y;
        vg_rows(y, y + m, row, wx, ww);
        strips++;
        if (!vg_strip_due((y - wy) / lines, row, ww * m)) continue;
        sent++;
        for (int j = 0; j < m; j++) memcpy(panel + (y + j) * W + wx, row + j * ww, ww * 2);
    }
    for (y = 0; y < H; y += 16) vg_rows(y, y + 16 < H ? y + 16 : H, whole + y * W, 0, W);
    int differ = 0, at = 0;
    for (int i = 0; i < W * H; i++) if (panel[i] != whole[i]) { if (!differ) at = i; differ++; }
    if (differ && bad++ < 5) printf("picture %d, u %.2f: %d pixels the panel never got, the first at %d %d\n", n, vg_change_at(), differ, at % W, at / W);
}
// Turned on its side, just like that, while the background is on its way by a pixel
// (world_wander.c): what was left of that was of a glass of another height.
static bool open_glass(void) {
    lose_panel();
    return vg_glass(W, H, corner < 0 ? VG_ROUND : corner) && vg_init(glass);
}
static int turned_over(int by_tap) {
    for (int n = 0; n < 60 && !wander_on_its_way(); n++) {
        told.epoch += 60;
        vg_now(&told);
        picture(33, -1);
    }
    const int on_its_way = wander_on_its_way();
    for (int i = 0; i < 2; i++) {
        const int w = W;
        vg_quit();
        W = H;
        H = w;
        if (!open_glass()) continue;           // no layout for that one
        numbers();
        if (by_tap && !i) tap(0);
        picture(33, -2);
        vg_change_end();
    }
    return on_its_way;
}
int main(int, char** v) {
    W = atoi(v[1]); H = atoi(v[2]); corner = atoi(v[3]);
    srand(atoi(v[5]));
    glass = (uint16_t*)malloc(W * H * 2);
    panel = (uint16_t*)calloc(W * H, 2);
    whole = (uint16_t*)calloc(W * H, 2);
    vg_alloc = zeroed;
    vg_release = free;
    if (!vg_glass(W, H, corner < 0 ? VG_ROUND : corner)) { puts("no world on this glass"); return 0; }
    if (!vg_init(glass)) return 1;
    vg_level = atoi(v[5]) % 3;         // how often a trip is due
    int world = 0, calm = 0;           // calm: nobody taps before it is there
    numbers();
    for (int n = 0, all = atoi(v[4]); n < all; n++) {
        const int changing = vg_changing();
        if (changing == 2) {
            char word[40];
            vg_change_end();
            vg_spinner(word, sizeof(word));
            world = 0;
            ended++;
            lose_panel();
        } else if (!changing && !world) {
            if (chance(3)) numbers();
            if (!tap(0)) return 1;
            calm = chance(2);
            world = 1;
        } else if (!changing && chance(25)) {
            if (chance(3)) vg_call(chance(2) ? 2000 : 120000);         // and leaves in the middle of it, answered or not
            else if (chance(3)) vg_play(rand() % vg_acts());
            else if (!tap(1)) return 1;
            else calm = chance(2);
        } else if (changing && !calm && chance(chance(2) ? 6 : 30)) {
            vg_change_turn(!vg_change_to_world());
            turned++;
        } else if (changing && chance(400)) { vg_change_end(); world = 0; lose_panel(); }
        if (!world) continue;
        if (chance(40)) numbers();
        if (chance(30)) { told.epoch += 60; vg_now(&told); }       // the picture goes on by its pixel (world_wander.c), and what comes next comes in the middle of that
        if (chance(60)) { uint32_t c[6]; for (auto& x : c) x = rand() & 0xffffff; vg_colours(c); }
        if (chance(50)) vg_cheer();
        if (chance(80)) vg_weather = rand() % 3;
        if (chance(80)) vg_snow(rand() % 5 / 3.0f - .4f, rand() % 4 / 3.0f);
        if (chance(120)) vg_call(120000);
        if (chance(60)) vg_calm();
        if (chance(300)) {
            vg_change_jump();
            if (vg_changing() == 1) { puts("it never gets to the end"); return 1; }
            if (vg_changing()) continue;
        }
        const int was = vg_changing();
        const float dt = chance(10) ? rand() % 400 : 20 + rand() % 30;
        static int to;
        if (was && to != vg_change_to_world()) on_the_way = 0;           // turned round
        to = vg_change_to_world();
        if (was == 1 && (on_the_way += dt) > 4000) { printf("picture %d, u %.2f: it has been on its way for %.0f s, with %s\n", n, vg_change_at(), on_the_way / 1000, vg_name(vg_act())); return 1; }
        picture(dt, n);
        if (was == 1 && !vg_changing()) crossed++;
    }
    vg_change_end();
    lose_panel();
    const int over = turned_over(0) + turned_over(1);
    vg_quit();
    printf("%d x %d: %d times in the world, %d times back, turned %d times, %.0f%% of the strips sent, %d pictures wrong, turned over on its way %d times\n", W, H, crossed, ended, turned, 100.0 * sent / (strips ? strips : 1), bad, over);
    free(glass); free(panel); free(whole);
    return bad != 0;
}
