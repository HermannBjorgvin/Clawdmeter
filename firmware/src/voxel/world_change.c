// The change between the meters and the world, in one go of about two seconds,
// and back again. A tap turns it round at any moment. When a picture took long,
// time has gone on all the same.
//
// This file is what is the same for every home screen: its clock, the hand-over
// at either end, and what the rest of the firmware asks of it. What becomes of
// the things on the screen, and of Clawd, is up to the home screen there is
// (world_change.h). world_parts.c paints the things, struct Change tells the
// renderer the rest.
#include "world_change.h"
#include <stdio.h>
#include <string.h>

Show* show;
struct Change change;
float vg_change_stop = -1;

static inline const struct HomeScreen* home(void) { return layout.round ? &RINGS_HOME : &CORNER_HOME; }

uint32_t mix_rgb(uint32_t a, uint32_t b, float t) {
    uint32_t c = 0;
    for (int s = 0; s < 24; s += 8) c |= (uint32_t)(int)(mixf(a >> s & 255, b >> s & 255, clampf(t, 0, 1)) + .5f) << s;
    return c;
}

// ---- The battery: it is on the meters alone, and draws in where it stands

void battery_read(void) {
    const uint8_t* a = show->m.battery.alpha;
    const int n = show->m.battery.w * show->m.battery.h;
    if (!a || show->m.battery.w > 48 || show->m.battery.h > 48) return;
    for (int i = 0; i < n; i += 2) show->battery[i >> 1] = (a[i] & 0xf0) | (i + 1 < n ? a[i + 1] >> 4 : 0);
}
void battery_left(float k, uint32_t c) {
    const int w = show->m.battery.w, h = show->m.battery.h, x = show->m.battery.x, y = show->m.battery.y;
    if (!show->m.battery.alpha) return;
    k = seen(k);
    if (k >= 1) part_icon(show->m.battery.alpha, x, y, w, h, c);
    else if (k > .08f && w <= 48 && h <= 48) part_small(show->battery, w, h, x + w * (1 - k) * .5f, y + h * (1 - k) * .5f, k, c);
}

// ---- One picture of it

int change_step(float dt) {
    // Small steps, so that it is the same however many pictures there are.
    const float small = 1 / 180.0f;
    static float rest;
    rest += clampf(dt, 0, 400) * .001f;
    for (; rest >= small; rest -= small) {
        show->stopped = vg_change_stop >= 0 && (show->dir > 0 ? show->u >= vg_change_stop : show->u <= vg_change_stop);
        if (show->stopped) continue;
        show->ms += small * 1000;
        home()->step(small);
    }
    if (show->dir > 0 && home()->in_world()) {
        vg_change_end();
        return 0;
    }
    if (show->again) {
        show->again = 0;
        home()->read();
    }
    piece_count = 0;
    if (wander_back(dt)) show->seen[2] = 0;           // all of the panel is new
    home()->draw(show->u, dt);
    return 1;
}

// ---- What the rest of the firmware asks of it

int vg_change(const VgMeters* m, int from_world) {
    if (change.on) return 1;
    show = vg_alloc(sizeof(Show), 0);
    if (!show) return 0;
    parts = &show->parts;
    memset(&change, 0, sizeof(change));
    change.thud_s = -1;
    change.glow = change.high = change.stars = change.dim = change.ground = change.solid = 1;
    vg_change_meters(m);
    for (int i = 0; i < N_CLAWD_COLORS; i++) {
        const uint16_t c = (uint16_t)(CLAWD_565[i] << 8 | CLAWD_565[i] >> 8), painted = m->paint ? m->paint(c) : c;
        parts->him_colors[i] = (uint16_t)(painted << 8 | painted >> 8);
    }
    change.on = 1;
    show->dir = from_world ? 1 : -1;
    if (from_world) show->u = home()->end; else bars_catch_up();       // what the bars go to on their way there is what the meters say, also after a start
    if (from_world) night_over(); else wander_home();
    home()->begin(from_world);
    if (from_world) {
        vg_calm();                     // he isn't kept at the glass any longer
        show->star_ms = vg_spinner(show->word, sizeof(show->word));
        world_run(0);
    } else spinner_read(m->word.s);
    vg_change_turn(!from_world);
    return 1;
}
void vg_change_turn(int to_world) {
    const int dir = to_world ? 1 : -1;
    if (!change.on || show->dir == dir) return;
    show->dir = dir;
    show->again = 1;
    home()->turn();
}
void vg_change_meters(const VgMeters* m) {
    if (!show) return;
    const VgMeters was = show->m;
    show->m = *m;
    if (show->corner.state == LOOKS_IN) show->m.big = was.big;             // he does until he is gone
    if (was.act.frames) show->m.act = was.act;                             // and this he plays to its end
    show->again = 1;
}
int vg_changing(void) {
    if (!change.on) return 0;
    return show->dir < 0 && home()->at_meters() ? 2 : 1;
}
int vg_change_to_world(void) { return change.on ? show->dir > 0 : 0; }
float vg_change_at(void) { return change.on ? show->u : 0; }
static uint8_t unseen;                 // what changed in the background on the way never went to the panel
void change_catch_up(void) {
    if (unseen) piece_add(0, 0, glass.w, glass.h);
    unseen = 0;
}
void vg_change_jump(void) {
    const float stop = vg_change_stop;
    vg_change_stop = -1;
    for (int i = 0; i < 200 && vg_changing() == 1; i++) change_step(50);
    vg_change_stop = stop;
    unseen = 1;
}
void vg_change_end(void) {
    if (!change.on) return;
    if (home()->leave) home()->leave();
    glass_at_rest();
    player_held = 0;
    if (show->word[0]) words_keep(show->word, fmodf(show->star_ms + show->ms, 1560));
    memset(&change, 0, sizeof(change));
    vg_release(show);
    show = 0;
    parts = own_parts;
}
