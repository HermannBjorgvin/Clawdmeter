// Runs the renderer through everything it can show and prints a hash of every
// picture, so that two versions of it can be compared pixel by pixel
// (same_pixels.py). Uses nothing but world.h.
//
//   frames <w> <h> <corner>          one line per picture (corner -1: round)
//   frames <w> <h> <corner> time     how long each step of a picture takes
//   frames <w> <h> <corner> fuzz <seed> <n>   n pictures of anything in any order
#include "world.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

extern int vg_weather __attribute__((weak));   // not there in a version from before it
void vg_snow(float cover, float fall) __attribute__((weak));
extern int vg_town __attribute__((weak));
static void weather(int which) { if (&vg_weather) vg_weather = which; }

static int size_w, size_h, win_x, win_y, win_w, win_h;
static uint16_t *background, *picture, *strips;
static uint16_t* panel;                // what a panel would show that only gets what has changed
static uint64_t hash;
static int pieces, outside, odd, missed;       // of the background; missed: pictures the panel didn't quite get

static void mix(const void* data, size_t bytes) {
    const uint8_t* p = data;
    for (size_t i = 0; i < bytes; i++) hash = (hash ^ p[i]) * 1099511628211ull;
}

// The local midnight all of it is on: a spring day, whose light is that of any version (world_sun.h), or same_pixels.py --day.
static uint32_t date = 1805500800u;    // 20 March 2027

// Our own dice: the same on every machine.
static uint32_t dice = 1;
static int roll(int n) {
    dice = dice * 1664525u + 1013904223u;
    return (int)((dice >> 8) % (uint32_t)n);
}

// What has changed of the background goes to the panel, after every step.
static int drawn_before;               // 0: the panel gets all of it with the next picture
static void send(void) {
    int x, y, w, h;
    while (vg_dirty(&x, &y, &w, &h)) {
        pieces++;
        odd += (x | y | (w & (x + w < size_w)) | (h & (y + h < size_h))) & 1;       // the panels take only even windows
        if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > size_w || y + h > size_h) { outside++; continue; }
        for (int row = y; row < y + h; row++) memcpy(panel + row * size_w + x, background + row * size_w + x, (size_t)w * 2);
    }
}
// Everything after vg_begin or vg_step, on one core. The word sends its rows from here.
static void draw(void) {
    vg_blocks_share();
    vg_prep();
    send();
    vg_shapes(0);
    vg_shapes(1);
}
// It wanders (world_wander.c).
static void look_at_window(void) { vg_window(&win_x, &win_y, &win_w, &win_h); }
static void begin(float t) { vg_begin(t); look_at_window(); send(); }
static void step(float ms) { vg_step(ms); look_at_window(); send(); }
static void reset(void) { vg_reset(); drawn_before = 0; }

// The whole panel at once, and the window strip by strip as the board does it.
extern void vg_strips(int top, int lines) __attribute__((weak));       // same_pixels.py: the renderer from before it wanted to know
extern void vg_sending(int everything) __attribute__((weak));          // and from before it knew what the panel has
extern int vg_strip_due(int strip, const uint16_t* pixels, int n) __attribute__((weak));
// STILL=1 in the environment: no picture in which the ground turns into another place (same_pixels.py --still)
static int turning(void) {
    char places[200];
    vg_where(places, sizeof(places));
    int n = 0;
    for (const char* p = places; *p; p++) n += *p == '@';
    return n > 1;
}
static const char* wanted;             // SHOW="scene t" in the environment: only that picture, raw, on stderr
static void show(const char* scene, float t) {
    static int count;
    static const int heights[7] = {4, 6, 8, 10, 12, 14, 16};
    const int rows = heights[count++ / 40 % 7];        // the same for a while: the strips the panel has already aren't sent
    if (vg_strips) vg_strips(win_y, rows);
    draw();
    hash = 1469598103934665603ull;
    vg_rows(0, size_h, picture, 0, size_w);
    mix(picture, (size_t)size_w * size_h * 2);
    if (vg_sending) vg_sending(!drawn_before);
    for (int row = 0; row < win_h; row += rows) {
        const int n = row + rows > win_h ? win_h - row : rows;
        vg_rows(win_y + row, win_y + row + n, strips, win_x, win_w);
        if (!vg_strip_due || vg_strip_due(row / rows, strips, n * win_w))
            for (int i = 0; i < n; i++) memcpy(panel + (win_y + row + i) * size_w + win_x, strips + i * win_w, (size_t)win_w * 2);
        for (int i = 0; i < n; i++)
            if (memcmp(strips + i * win_w, picture + (win_y + row + i) * size_w + win_x, (size_t)win_w * 2)) {
                printf("%s %.0f: strip and picture differ in row %d\n", scene, t, win_y + row + i);
                break;
            }
    }
    if (drawn_before) missed += memcmp(panel, picture, (size_t)size_w * size_h * 2) != 0;
    else memcpy(panel, picture, (size_t)size_w * size_h * 2);
    drawn_before = 1;
    if (wanted && !strncmp(wanted, scene, strlen(scene)) && atoi(wanted + strlen(scene) + 1) == (int)(t + .5f)) {
        fwrite(picture, 2, (size_t)size_w * size_h, stderr);
        exit(0);
    }
    static int still = -1;
    if (still < 0) still = getenv("STILL") != NULL;
    if (still && turning()) { puts("the ground turns"); return; }
    printf("%s %.0f %s%d %d %d %016llx\n", scene, t, vg_name(vg_act()), vg_seg(), vg_blocks, vg_prims, (unsigned long long)hash);
}
static void at(const char* scene, float t) {
    begin(t);
    show(scene, t);
}
static void run(const char* scene, float from, float to, float step) {
    for (float t = from; t < to; t += step) at(scene, t);
}

// ---- Without a computer: the renderer's own made-up day

static void own_day(void) {
    vg_level = -1;
    reset();
    run("day", 0, 250000, 1511);
    for (int level = 0; level < 3; level++) {
        vg_level = level;
        vg_start = 64 + 500 * level;
        reset();
        run(level == 0 ? "quiet" : level == 1 ? "busy" : "flat-out", 0, 60000, 1201);
    }
    vg_start = 64;
}
// Every act from the start, through its loop and out again.
static void every_act(void) {
    char scene[32];
    vg_level = 0;
    for (int act = 0; act < vg_acts(); act++) {
        snprintf(scene, sizeof(scene), "act-%s", vg_name(act));
        reset();
        begin(900);
        vg_play(act);
        run(scene, 1000, 8000, 187);
        vg_leave();
        run(scene, 8000, 14000, 331);
    }
}
static void calls(void) {
    vg_level = 0;
    for (int i = 0; i < 6; i++) {
        vg_start = 64 + 290.0f * i;            // from all over his walk, the bridge too
        reset();
        begin(2000 + 700 * i);
        vg_call(i & 1 ? 3000 : 60000);
        run("call", 2100 + 700 * i, 11000 + 700 * i, 233);
        vg_calm();
        run("calmed", 11000 + 700 * i, 15000 + 700 * i, 401);
    }
    vg_start = 64;
}
static void other_colours(void) {
    const uint32_t colours[6] = {0x203040, 0x00ff80, 0xffc000, 0xff2040, 0x8040ff, 0xffffff};
    vg_colours(colours);
}
static void switches(void) {
    vg_level = 1;
    vg_pace = 3;
    vg_fps = 33;
    reset();
    run("in-a-hurry", 0, 40000, 1303);
    vg_pace = 1;
    vg_fps = 0;
    other_colours();
    run("colours", 40000, 43000, 251);
}

// ---- With the numbers of a computer

#ifdef SAY_IN_TWO                              // same_pixels.py: when the message still came in two lines
#define SAY(n, a, b, on) (strcpy((n).say[0], a), strcpy((n).say[1], b), (n).alert = on)
#elif defined(SAYS)                            // and when he still had one
#define SAY(n, a, b, on) (sprintf((n).say, "%s%s%s", a, (b)[0] ? " " : "", b), (n).alert = on)
#else
#define SAY(n, a, b, on) ((void)(a), (void)(b), (void)(on))
#endif
static VgNow plain(void) {
    VgNow n;
    memset(&n, 0, sizeof(n));
    n.hour = 14.5f;
    n.epoch = date + 52200;
    n.used[0] = 42; n.used[1] = 67;
    n.fable = 31;
    n.pace[0] = 55; n.pace[1] = 48;
    n.level[0] = 1; n.level[1] = 2;
    strcpy(n.clock, "14:30");
    return n;
}
static void told(const char* scene, const VgNow* n) {
    vg_now(n);
    for (int i = 0; i < 14; i++) { step(97); show(scene, i * 97); }
    for (int i = 0; i < 12; i++) step(100);
}
static void numbers(void) {
    vg_level = 0;
    reset();
    VgNow n = plain();
    told("live", &n);
    n.stale = 1;
    told("stale", &n);
    n = plain();
    n.used[0] = n.used[1] = -1; n.fable = -1; n.pace[0] = n.pace[1] = -1; n.hour = -1; n.epoch = 0;
    n.clock[0] = 0;    told("no-data", &n);
    n.stale = 1;
    told("no-data-stale", &n);
    n = plain();
    n.none = 1; n.used[0] = -1;
    told("week-only", &n);
    n.none = 2;
    told("session-only", &n);
    n = plain();
    n.used[0] = 100; n.used[1] = 100; n.level[0] = n.level[1] = 3; n.fable = 100;
    told("limit", &n);
    n = plain();
    n.used[0] = 0; n.used[1] = 1; n.fable = 0; n.hour = 2; strcpy(n.word, "Auto: ~/.claude-work");
    told("night-word", &n);
    n = plain();
    SAY(n, "Permission", "needed!", 1); n.hour = 20;
    told("alert", &n);
    SAY(n, "Which of these two would", "you like me to try?", 1);
    vg_call(9000);
    told("alert-long", &n);
    SAY(n, "Question", "", 1);
    told("alert-one-line", &n);
    vg_calm();
    vg_cheer();
    n = plain();
    n.hour = 7; strcpy(n.clock, "7:00 AM");
    told("morning", &n);
}

// ---- Anything, in any order

static void words(char* to, int bytes) {
    static const char* const some[] = {"Resets in 3d 23h", "Resets Wed 11:40pm", "100%", "--", "Permission needed!", "Question for you",
                                       "\xc2\xb7 7d 23h", "Auto: ~/.claude-work", "\xe2\x9c\xbb", "Limit reached", ""};
    const char* a = some[roll(11)];
    const char* b = roll(4) ? some[roll(11)] : "";
    snprintf(to, bytes, "%s%s", a, b);
}
static int weathers;                   // anything of that, too, on any day from Christmas to July
static void anything(uint32_t seed, int frames) {
    VgNow n = plain();
    char say[2][28] = {"", ""};
    int needed = 0;
    dice = seed;
    reset();
    for (int i = 0; i < frames; i++) {
        if (i % 8 == 0) {
            n.hour = roll(30) ? roll(2400) / 100.0f : -1;
            n.epoch = roll(5) ? weathers ? 1798080000u + roll(16000000) : date + roll(172800) : 0;
            for (int r = 0; r < 2; r++) {
                if (!roll(20)) n.used[r] = roll(130) - 10;
                n.pace[r] = roll(4) ? roll(101) : -1;
                n.level[r] = 1 + roll(3);
                if (!roll(9)) {
                    words(say[r], sizeof(say[r]));
                    SAY(n, say[0], say[1], needed);
                }
            }
            if (!roll(40)) n.fable = roll(140) - 20;
            if (!roll(60)) n.none = roll(3);
            if (!roll(50)) n.stale = roll(2);
            if (!roll(40)) needed = roll(2);
            if (!roll(20)) words(n.word, sizeof(n.word));
#ifndef SAY_IN_TWO
            n.name = !strncmp(n.word, "Auto", 4);
#endif
            const int hour = 1 + roll(12), minute = roll(60);
            snprintf(n.clock, sizeof(n.clock), "%d:%02d %s", hour, minute, roll(2) ? "AM" : "PM");
            vg_now(&n);
        }
        if (!roll(150)) vg_play(roll(vg_acts()));
        if (!roll(200)) vg_call(2000 + roll(9000));
        if (!roll(150)) vg_calm();
        if (!roll(400)) vg_cheer();
        if (!roll(300)) vg_level = roll(4) - 1;
        if (!roll(500)) vg_leave();
        if (weathers && !roll(200)) weather(roll(3));
        if (weathers && !roll(300)) vg_snow(roll(5) / 3.0f - .4f, roll(4) / 3.0f);
        if (!roll(900)) { vg_fast(0); vg_fast(1); }
        if (!roll(3000)) { vg_quit(); vg_init(background); other_colours(); drawn_before = 0; }
        step(roll(50) ? 20 + roll(25) : roll(100));
        if (i % 9 == 0) show("anything", i);
        else draw();
    }
}
// Weeks on end: the clocks go back now and then.
static void weeks(void) {
    vg_level = 2;
    for (int i = 0; i < 40000; i++) {
        step(1000);
        if (i % 1000 == 0) show("weeks", i);
    }
}

// ---- What only happens by itself now and then

static void in_snow(void) {
    static const struct { const char* scene; float at, hour; int lap; float cover, fall; float seconds; } some[] = {
        {"snow-day", 64, 14, 0, 1, 1, 20}, {"snow-night", 900, 22, 0, 1, 1, 20}, {"settles", 350, 14, 0, .6f, 1, 20}, {"thaws", 1300, 14, 0, .4f, 0, 20},
        {"ice", 235, 12, 0, 1, 1, 16}, {"concert", 610, 10, 0, 0, 0, 40}, {"snow-concert", 610, 10, 0, 1, 1, 40}, {"bug", 1690, 10, 1, 0, 0, 34}};
    vg_level = 0;
    for (int i = 0; i < (int)(sizeof(some) / sizeof(some[0])); i++) {
        VgNow n = plain();
        n.hour = some[i].hour;
        vg_snow(some[i].cover, some[i].fall);
        vg_start = some[i].at;
        vg_laps = some[i].lap;
        vg_now(&n);
        reset();
        run(some[i].scene, 0, some[i].seconds * 1000, 211);
    }
    vg_snow(-1, -1);
    vg_start = 64;
    vg_laps = 0;
}
void tool_meters(int w, int h, int round, const VgNow* n, const char* reset0, const char* reset1, const char* word, VgMeters* m);
void tool_him(const char* how, int w, int h, VgMeters* m);
static void there_and_back(int round) {
    static const char* const his[] = {"", "walks", "dancing", "laptop"};
    static VgMeters m;
    for (int i = 0; i < 8; i++) {
        char scene[24];
        VgNow n = plain();
        n.hour = i & 1 ? 22 : 14;
        vg_level = i % 3;
        vg_start = 64 + 290.0f * i;
        if (i & 2) vg_snow(1, 1);
        vg_now(&n);
        reset();
        begin(1000);
        if (i > 3) { vg_play(i * 2 % vg_acts()); for (int k = 0; k < 100; k++) step(30); }
        for (int back = 1; back >= 0; back--) {
            tool_meters(size_w, size_h, round, &n, "Resets in 2h 14m", "Resets in 3d 5h", "* Elucidating...", &m);
            if (!back) tool_him(his[i & 3], size_w, size_h, &m);
            snprintf(scene, sizeof(scene), "%s-%d", back ? "to-meters" : "to-world", i);
            vg_change(&m, back);
            for (int k = 0; k < 700 && vg_changing() == 1; k++) {
                step(17);
                if (i == 5 && k == 40) vg_change_turn(back);
                if (k % 5) { vg_blocks_share(); vg_prep(); continue; }
                draw();
                vg_rows(0, size_h, picture, 0, size_w);
                hash = 1469598103934665603ull;
                mix(picture, (size_t)size_w * size_h * 2);
                if (getenv("STILL") && turning()) { puts("the ground turns"); continue; }
                printf("%s %d %s%d %d %d %016llx\n", scene, k * 17, vg_name(vg_act()), vg_seg(), vg_blocks, vg_prims, (unsigned long long)hash);
            }
            vg_change_end();
        }
        vg_snow(-1, -1);
    }
    vg_start = 64;
}

// ---- How long it takes

static double now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
}
static void timing(void) {
    enum { MOMENTS = 160, ROUNDS = 9 };
    static double best[MOMENTS][4];
    vg_level = 2;
    for (int round = 0; round < ROUNDS; round++) {
        reset();
        for (int i = 0; i < MOMENTS; i++) {
            double t[5];
            begin(i * 500);
            t[0] = now_ms(); vg_blocks_share();
            t[1] = now_ms(); vg_prep();
            t[2] = now_ms(); vg_shapes(0); vg_shapes(1);
            t[3] = now_ms();
            for (int y = 0; y < win_h; y += 16) vg_rows(win_y + y, win_y + (y + 16 > win_h ? win_h : y + 16), strips, win_x, win_w);
            t[4] = now_ms();
            for (int k = 0; k < 4; k++) if (!round || t[k + 1] - t[k] < best[i][k]) best[i][k] = t[k + 1] - t[k];
        }
    }
    double sum[4] = {0};
    for (int i = 0; i < MOMENTS; i++) for (int k = 0; k < 4; k++) sum[k] += best[i][k] / MOMENTS;
    printf("blocks %.4f prep %.4f shapes %.4f rows %.4f\n", sum[0], sum[1], sum[2], sum[3]);
}

int main(int count, char** args) {
    if (count < 4) return 2;
    wanted = getenv("SHOW");
    size_w = atoi(args[1]);
    size_h = atoi(args[2]);
#ifdef SQUARES_ONLY                            // same_pixels.py: the renderer before it knew other shapes
    vg_glass(size_w, atoi(args[3]) >= 0);
#else
    if (!vg_glass(size_w, size_h, atoi(args[3]))) return 3;
#endif
    background = malloc((size_t)size_w * size_h * 2);
    picture = malloc((size_t)size_w * size_h * 2);
    panel = malloc((size_t)size_w * size_h * 2);
    strips = malloc((size_t)size_w * 16 * 2);
    if (!background || !picture || !panel || !strips || !vg_init(background)) return 1;
    if (getenv("DATE")) date = (uint32_t)strtoul(getenv("DATE"), 0, 10);
    if (&vg_town && getenv("TOWN")) vg_town = atoi(getenv("TOWN"));
    vg_epoch = date;
    vg_window(&win_x, &win_y, &win_w, &win_h);
    if (vg_strips) vg_strips(win_y, 16);
    printf("window %d %d %d %d\n", win_x, win_y, win_w, win_h);
    if (count > 4 && !strcmp(args[4], "time")) { weather(getenv("SNOW") ? 2 : 0); timing(); return 0; }
    if (count > 6) {
        weathers = 1;
        anything((uint32_t)atoi(args[5]), atoi(args[6]));
        printf("%d pieces of the background, %d of them outside the panel, %d at odd pixels, %d pictures incomplete\n", pieces, outside, odd, missed);
        return outside || odd || missed;
    }
    own_day();
    in_snow();
    there_and_back(atoi(args[3]) < 0);
    every_act();
    calls();
    switches();
    numbers();
    anything(12345, 4000);
    weeks();
    printf("%d pieces of the background, %d of them outside the panel, %d at odd pixels, %d pictures incomplete\n", pieces, outside, odd, missed);
    vg_quit();
    free(background);
    free(picture);
    free(panel);
    free(strips);
    return 0;
}
