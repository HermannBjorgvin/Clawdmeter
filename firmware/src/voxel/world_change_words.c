// The change between the meters and the world: lettering on its way from one to
// the other.
#include "world_change.h"
#include <stdio.h>
#include <string.h>

Text text_of(const VgLine* l) {
    const Text t = {.s = l->s, .face = vg_face(l->font), .x = l->x, .y = l->y, .sx = 1, .sy = 1, .ink = l->c, .alpha = show->m.opa / 255.0f, .snap = 1};
    return t;
}
Text text_at_home(int which) {
    const Written* w = &show->w[which];
    const Text t = {.s = w->s, .face = w->face, .x = w->x, .y = w->y, .sx = 1, .sy = 1, .lay = !w->lvgl, .ink = w->c, .alpha = w->alpha, .snap = 1};
    return t;
}
float size_of(const Text* t) { return t->size > 0 ? t->size : text_cap(t->face); }
// The same place, held elsewhere.
Text held(Text t, float at) {
    t.x += (at - t.at) * text_width(&t);
    t.at = at;
    return t;
}
// t beyond 1: it has gone a little too far, and comes back.
Text text_mix(Text a, Text b, float t) {
    if (t <= 0) return a;
    if (t == 1) return b;
    Text o = t < .5f ? a : b;
    o.x = mixf(a.x, b.x, t);
    o.y = mixf(a.y, b.y, t);
    o.size = mixf(size_of(&a), size_of(&b), t);
    const float k = fminf(t, 1);
    o.sx = mixf(a.sx, b.sx, k);
    o.sy = mixf(a.sy, b.sy, k);
    o.lay = mixf(a.lay, b.lay, k);
    o.ink = mix_rgb(a.ink, b.ink, k);
    o.alpha = mixf(a.alpha, b.alpha, k);
    o.snap = 0;
    return o;
}
// How full a bar or a ring is it says itself, so the big numbers of the meters
// go to the end of the fill they stand for, and come out of it.
void sinks(Text t, float x, float y, float p) {
    if (p >= 1) return;
    t = held(t, .5f);
    if (p > 0) {
        t.x = mixf(t.x, x, p);
        t.y = mixf(t.y, y, p);         // at the end there is nothing of it to be over that
    }
    grown(t, 1 - p, .5f, .5f);
}

// ---- On the glass

// A drawing that is made smaller looks better than one that is made larger.
static int face_of_size(int face, float size) {
    static const uint8_t family[][8] = {{VG_S12, VG_S14, VG_S16, VG_S18, VG_S20, VG_S24, VG_S28, 0}, {VG_T34, VG_T44, VG_T56, 0}, {VG_M18, VG_M20, VG_M24, VG_M32, 0}};
    if (fabsf(size - text_cap(face)) < .01f) return face;
    for (int i = 0; i < 3; i++) {
        int mine = 0, k = 0;
        for (; family[i][k]; k++) mine |= family[i][k] == face;
        if (!mine) continue;
        if (text_cap(family[i][k - 1]) < text_cap(face)) return face;
        for (k = 0; family[i][k + 1] && text_cap(family[i][k]) < size - .01f; k++) {}
        return family[i][k];
    }
    return face;
}
void say(Text t) {
    if (!t.s[0]) return;
    if (t.size > 0) {
        const int face = face_of_size(t.face, t.size);
        if (face != t.face) {          // as wide as it was meant to be
            const float w = text_width(&t);
            t.face = face;
            t.lay = 1;
            const float now = text_width(&t);
            if (now > 0) t.sx *= w / now;
        }
    }
    part_text(&t);
}
// A piece at k of its size: held at part "at" of its width and "up" of its
// height it comes out of nothing, or goes back into it.
void grown(Text t, float k, float at, float up) {
    k = seen(k);
    if (k <= .03f) return;
    if (k < 1) {
        const float cap = size_of(&t);
        t = held(t, at);
        t.size = cap * k;
        t.y -= (1 - k) * cap * up;
        t.snap = 0;
    }
    say(t);
}

// ---- The spinner

static const char* const STARS[6] = {"·", "✻", "✽", "✶", "✳", "✢"};
// "* Pondering...": the word behind the star, and how far the star has turned.
// Without a star it is some other line.
void spinner_read(const char* line) {
    static const uint16_t at[6] = {0, 260, 390, 520, 650, 780};
    const char* blank = strchr(line, ' ');
    show->star_ms = 0;
    show->word[0] = 0;
    for (int i = 0; blank && i < 6; i++) {
        if (strncmp(line, STARS[i], blank - line)) continue;
        show->star_ms = at[i] + 1;
        snprintf(show->word, sizeof(show->word), "%s", blank + 1);
        return;
    }
}
const char* star_now(void) {
    static const uint8_t order[10] = {0, 1, 2, 3, 4, 5, 4, 3, 2, 1};
    static const uint16_t starts[11] = {0, 260, 390, 520, 650, 780, 1040, 1170, 1300, 1430, 1560};
    const int ms = (int)fmodf(show->star_ms + show->ms, starts[10]);
    int step = 0;
    while (ms >= starts[step + 1]) step++;
    return STARS[order[step]];
}
