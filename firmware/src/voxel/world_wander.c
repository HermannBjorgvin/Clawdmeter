// Every pixel of an OLED fades with the light it has given, and what never moves is
// seen one day. So nothing here stands still for good: about once a minute, as the
// clock's figures change, all of the picture goes on by one pixel, clock, bars and
// spinner word with it, and nobody sees that. On a round glass rings and world go
// together, in every direction. On any other the bars keep touching both edges: they
// and the picture go up and down, and only the lettering goes sideways too.
// A change to the meters begins with all of it going back to where it belongs, as they
// stand there. What else helps is in scenes_lead (he drifts), orb_place (the sun and the
// moon cross the sky), world_night.c and voxel.cpp (it gets darker when nothing happens).
#include "world_internal.h"

#include <stdlib.h>
#include <string.h>

int vg_wanders = 1;
static struct {
    int minute;                        // the last one it went on in
    float back_ms;                     // so long since its last pixel on the way back
    int x, y, rows;                    // the background still has to go this way, so many rows of it
} wander;

// There and back again evenly, -1 to 1: at the ends it is no longer than anywhere else.
static float swings(float turns) {
    const float u = turns - floor_int(turns);
    return u < .5f ? 4 * u - 1 : 3 - 4 * u;
}
#define UP_FAR 6                       // the bars only go up: further down the corners would cut them
#define ASIDE_FAR 6
// Two ways that never fall into step, so in time it is everywhere.
static void belongs(int minute, int to[2]) {
    const float x = swings(minute * (1 / 43.0f) + .25f), y = swings(minute * (1 / 69.6f) + .25f);
    if (layout.round) {
        const float far = sqrtf(x * x + y * y), k = ROUND_FAR * (far > 1 ? 1 / far : 1);
        to[0] = floor_int(x * k + .5f);
        to[1] = floor_int(y * k + .5f);
        if (to[0] * to[0] + to[1] * to[1] > ROUND_FAR * ROUND_FAR + 1) to[1] -= to[1] > 0 ? 1 : -1;
    } else {
        to[0] = glass.w < 240 ? 0 : floor_int(x * ASIDE_FAR + .5f);
        to[1] = glass.h < 400 ? 0 : floor_int((y - 1) * .5f * UP_FAR + .5f);
    }
}
static void one_nearer(const int to[2]) {
    const int x = to[0] - glass.ox, y = to[1] - glass.oy;
    if (!x && !y) return;
    wander.x = abs(x) > abs(y) ? (x > 0 ? 1 : -1) : 0;
    wander.y = wander.x ? 0 : y > 0 ? 1 : -1;
    int a[4], b[4];                    // the window before and after. What it leaves is background from this picture on
    vg_window(&a[0], &a[1], &a[2], &a[3]);
    glass_moves(glass.ox + wander.x, glass.oy + wander.y);
    vg_window(&b[0], &b[1], &b[2], &b[3]);
    piece_add(a[0], a[1], b[0], a[1] + a[3]);
    piece_add(b[0] + b[2], a[1], a[0] + a[2], a[1] + a[3]);
    piece_add(a[0], a[1], a[0] + a[2], b[1]);
    piece_add(a[0], b[1] + b[3], a[0] + a[2], a[1] + a[3]);
    words_move(wander.x, wander.y);
    if (layout.round || wander.y) wander.rows = glass.h;         // bars don't go sideways
}
// What is around the window in these rows is new.
static void surroundings(int from, int to) {
    int x, y, w, h;
    vg_window(&x, &y, &w, &h);
    const int a = from > y ? from : y, b = to < y + h ? to : y + h;
    piece_add(0, from, glass.w, to < y ? to : y);
    piece_add(0, a, x, b);
    piece_add(x + w, a, glass.w, b);
    piece_add(0, from > y + h ? from : y + h, glass.w, to);
}
// The next rows of the background go on by their pixel, from the side it goes to.
// Painting them anew takes six times as long.
static void rows_go(int most) {
    const int n = glass.w, h = glass.h, count = most < wander.rows ? most : wander.rows;
    const int from = wander.y > 0 ? wander.rows - count : h - wander.rows;
    for (int i = 0; i < count; i++) {
        const int y = wander.y > 0 ? from + count - 1 - i : from + i, was = y - wander.y;
        uint16_t* const row = background + y * n;
        if (was < 0 || was >= h) memset(row, 0, n * 2);
        else if (wander.x) memmove(row + (wander.x > 0), row + (wander.x < 0), (n - 1) * 2);
        else memcpy(row, background + was * n, n * 2);
    }
    wander.rows -= count;
    surroundings(from, from + count);
}
void wander_through(void) { if (wander.rows) rows_go(wander.rows); }
int wander_on_its_way(void) { return wander.rows > 0; }
static void show_again(void) {
    memset(background, 0, glass.w * glass.h * 2);
    words_init();
    bars_again();
    piece_count = 0;
    surroundings(0, glass.h);
    sent_over(0, 0, glass.w, glass.h);
}
// Before a picture of the world at rest. What is in the window goes on at once, the
// background within half a second: all of it in one picture would be seen to stutter.
// 1: it is at that, and nothing else may be painted there.
#define AT_A_TIME 24
int wander_on(float ms) {
    const int minute = is_told && told.epoch ? (int)(told.epoch / 60 % 1000000) : (int)(ms / 60000);
    if (minute != wander.minute && vg_wanders) {
        const int first = wander.minute < 0;
        wander.minute = minute;
        if (!first) {
            int to[2];
            wander_through();
            belongs(minute, to);
            one_nearer(to);
        }
    }
    if (!wander.rows) return 0;
    rows_go(AT_A_TIME);
    return 1;
}
// Before one of a change: a pixel every 30 ms, while everything sets off anyway.
int wander_back(float dt) {
    static const int home[2] = {0, 0};
    const int late = wander.rows;
    wander_through();
    wander.back_ms += dt;
    if ((!glass.ox && !glass.oy) || wander.back_ms < 30) return late;
    wander.back_ms = 0;
    one_nearer(home);
    wander_through();
    return 1;
}
int probe_wandered(int down) { return down ? glass.oy : glass.ox; }                  // for tools/voxel/wander.py
// Nobody sees it.
void wander_home(void) {
    wander_through();
    if (!glass.ox && !glass.oy) return;
    glass_moves(0, 0);
    show_again();
}
// How bright the panel is to be, 0 to 1, of what it is set to. quiet_ms: since the last work, touch or call.
#define DIMS_MS 600000.0f
#define AT_REST .5f
#define ASLEEP .3f                     // his house is dark, and clock and bars are all that shines the whole night
float vg_light(float quiet_ms, float dt) {
    static float light = 1;
    const float to = quiet_ms < 5000 || change.on ? 1 : night.stage == NIGHT_INSIDE && night.dark >= 1 ? ASLEEP : quiet_ms >= DIMS_MS ? AT_REST : 1;
    light = toward(light, to, fminf(dt, 100) * .001f / (to > light ? .6f : 90));     // down so slowly that nobody sees it, and up at once
    return light;
}
// Another glass: what was still to go was of the one before, and that may have been higher.
void wander_forget(void) {
    memset(&wander, 0, sizeof(wander));
    wander.minute = -1;
}
void wander_reset(void) {
    wander_home();
    wander_forget();
}
