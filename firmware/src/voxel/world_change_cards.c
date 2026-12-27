// The change between the meters and the world, for the home screen with cards
// and bars: the cards fold onto their bars with all that stands on them, the
// bars go to the foot of the glass, and the clock stays where it is.
//
// Nothing here runs on a timetable. Everything has one spring (world_change.h),
// and all of it, where it is, how large, what shape, goes by that spring alone:
// so it takes the straight way to its place, sets out the moment somebody taps,
// fast at first and ever slower as it comes near, and turns round from wherever
// it is. home_pose() puts everything where its spring is.
//   What is on both screens goes from its place on one to its place on the
//   other. What is on only one of them grows or shrinks where it stands.
//   Nothing goes over an edge, and nothing lies on anything else.
#include "world_change.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>

// ---- The tables. Seconds of the clock u; pixels are those of a panel 480
// high, everywhere else they are scaled; cells are his.

static const struct Times TIMES = {
    .end = CORNER_END, .sky = {.30f, .68f}, .land = .44f, .orb = {.52f, 1.22f}, .own_words = .66f, .bars_home = 1.02f, .enter = .90f, .corner = 9, .hop = 6, .side = 6, .half = 40, .up = 3};
// The springs. Everything sets out with the tap: after, the seconds it waits,
// is a picture or two at most, for what lands on something else. Which of them
// is there first is up to the springs: response is the seconds of one swing
// (spring_step), so a short one arrives sooner.
// On the way back it sets out when the clock u is below home: when the land
// has gone and the sky is on its way down, all of them within a twentieth of
// a second, and then on a spring of that response, without going too far: the
// cards close over them there.
static const struct Go { float after, response, home, response_home; } GO[GO_COUNT] = {
    [GO_CLOCK] = {0, .42f, .64f, .40f},
    [GO_NUMBER] = {0, .26f, .46f, .32f},            // into their bars, which are on their way themselves
    [GO_NUMBER_WEEK] = {0, .26f, .46f, .32f},
    [GO_GOES] = {0, .30f, .52f, .34f},
    [GO_BAR_WEEK] = {0, .50f, .62f, .42f},
    [GO_BAR] = {.03f, .50f, .64f, .42f},
    [GO_CARD] = {0, .32f, .52f, .30f},
    [GO_CARD_WEEK] = {.02f, .32f, .50f, .30f},
    [GO_WORD] = {0, .46f, .64f, .40f},
    [GO_SKY] = {.30f, .46f, .76f, .34f},            // the glow comes up as one sheet while the last of the lettering settles; on the way back it is down before the bars come up through it
};
static const float BEHIND = .56f;       // from here on the clock stands behind him and the trees
static const Span LETTERS_CHANGE = {.1f, .9f};
static const Span GROWS = {.45f, 1};   // a clock the meters don't have, on that part of the way of its spring
static const float RISES = 315;        // pixels the sky comes up
const struct Times* moments(void) { return &TIMES; }
// His door is in the middle, or as much further left as it takes for his sign to
// be whole: that is the first thing to stand on the new land.
float home_camera(void) { return night_due(world_now()) ? DOOR_AT - 30 : GREETS_X - 8; }        // if it is time for bed he comes in before his door

// ---- The springs

static inline float part(int i) { return clampf(show->go[i].p, 0, 1); }
static inline float left(void) { return 1 - part(GO_GOES); }               // so much there is of what is only on the meters
void home_begin(int from_world) {
    for (int i = 0; i < GO_COUNT; i++) show->go[i] = (Spring){from_world ? 1 : 0, 0};
}
// On a narrow glass the world's clock reaches into his corner. There it grows
// when he has left, and is as it was before he is back.
#define HIS 14                         // cells from his middle, and some air
static int clock_waits(int* left) {
    const Written* const there = &show->w[WRITTEN_CLOCK];
    const Corner* const c = &show->corner;
    const int cell = HIS * show->m.him.cell;
    if (!there->s[0] || (show->m.clock.s[0] && there->x == show->m.clock.x) || there->x >= show->m.him.home + cell) return 0;
    *left = c->state == GONE_OFF || c->x + cell < there->x;
    return 1;
}
static const struct { float home, response_home; } EARLIER = {1, .28f};      // while the world still has the bars, its header is its own
void home_step(float d) {
    for (int i = 0; i < GO_COUNT; i++) {
        const struct Go* g = &GO[i];
        int left = 1;
        const int waits = i == GO_CLOCK && clock_waits(&left);
        if (show->dir > 0) spring_step(&show->go[i], waits ? left : show->u >= g->after || show->go[i].p > 0, g->response, 1, d);       // turned round on the way nothing waits again
        else spring_step(&show->go[i], show->u >= (waits ? EARLIER.home : g->home), waits ? EARLIER.response_home : g->response_home, 1, d);
    }
}
int home_rests(int world) {
    for (int i = 0; i < GO_COUNT; i++) if (show->go[i].p != world) return 0;
    return 1;
}
int home_words_rest(void) {
    for (int i = GO_CLOCK; i <= GO_NUMBER_WEEK; i++) if (show->go[i].p != 1) return 0;
    return 1;
}
int home_bars_rest(void) { return home_words_rest() && show->go[GO_BAR].p == 1 && show->go[GO_BAR_WEEK].p == 1 && show->go[GO_WORD].p == 1; }

// ---- The bars

static Bar bar_of(const VgMeter* m) {
    const VgBox* b = &m->bar;
    Bar o = {.x = b->x, .y = b->y + b->h * .5f, .len = b->w, .th = b->h, .r = b->r, .pace = -1, .pace_w = 3, .stand = 1, .whole = 1, .alpha = show->m.opa / 255.0f};
    o.c[0] = b->c;
    o.c[1] = m->fill.w ? m->fill.c : 0x788c5d;
    o.c[2] = m->strip.w ? m->strip.c : 0x9775c7;
    o.c[3] = m->pace.c;
    o.fill = 100.0f * m->fill.w / b->w;
    o.strip = m->strip.w ? 100.0f * m->strip_to / b->w : 0;
    if (m->pace.w) {
        o.pace = 100.0f * (m->pace.x + m->pace.w / 2 - b->x) / b->w;
        o.pace_w = m->pace.w;
    }
    return o;
}
// From edge to edge of the glass, and round at both ends as on its card.
static Bar bar_at_home(int r) {
    Bar o = {.stand = 1, .lin = 1, .alpha = 1, .pace_w = 3};
    bars_look(r, &o.fill, &o.strip, &o.pace, o.c);
    r = bar_place(r);
    o.y = layout.bar_y[r] + layout.bar_h * .5f;
    o.len = glass.w;
    o.th = layout.bar_h;
    o.r = fminf(6, layout.bar_h / 3.0f);
    return o;
}
static Bar bar_mix(const Bar* a, const Bar* b, float t) {
    if (t <= 0) return *a;
    if (t >= 1) return *b;
    Bar o = *b;
    float* f = &o.x;
    const float *fa = &a->x, *fb = &b->x;
    for (int i = 0; i < (int)(offsetof(Bar, c) / sizeof(float)); i++) f[i] = mixf(fa[i], fb[i], t);
    if (a->pace < 0 || b->pace < 0) o.pace = t < .5f ? a->pace : b->pace;
    for (int i = 0; i < 4; i++) o.c[i] = mix_rgb(a->c[i], b->c[i], t);
    return o;
}

// ---- The lettering

static float middle_of(const Text* t) { return t->y - size_of(t) * .5f; }
// What stands on a card keeps its place on it while the card folds onto its bar.
static float card_now[2][4];           // left, top, right, bottom
static void card_folds(int i, const Bar* bar) {
    const VgBox* c = &show->m.meter[i].card;
    const float f = 1 - part(GO_CARD + i), x = bar->x - bar->at * bar->len;
    const float to[4] = {mixf(x + 1, c->x, f), mixf(bar->y - bar->th * .5f + 1, c->y, f), mixf(x + bar->len - 1, c->x + c->w, f), mixf(bar->y + bar->th * .5f - 1, c->y + c->h, f)};
    memcpy(card_now[i], to, sizeof(to));
}
static void on_card_at(int i, float* x, float* y) {
    const VgBox* c = &show->m.meter[i].card;
    const float* now = card_now[i];
    if (c->w <= 0 || c->h <= 0) return;
    *x = now[0] + (*x - c->x) / c->w * (now[2] - now[0]);
    *y = now[1] + (*y - c->y) / c->h * (now[3] - now[1]);
}
// What stands on the meters alone draws in there.
static void goes(Text t, float at) { grown(t, left(), at, .5f); }
static void box(const VgBox* b, float alpha) { part_box(b->x, b->y, b->w, b->h, b->r, b->c, alpha, 2000); }

// To the end of its bar's fill. That is on its way itself, and takes it along.
static void into_its_bar(const VgMeter* m, const Bar* b, float p) {
    Text number = text_of(&m->percent);
    number.y += b->y - (m->bar.y + m->bar.h * .5f);
    const float half = fminf(text_width(&number) * .5f, b->len * .5f), from = b->x - b->at * b->len;
    sinks(number, clampf(from + b->len * b->fill * .01f, from + half * .5f, from + b->len - half * .5f), b->y, p);
}
// The meters' and the world's are the same one in the same place (world_layouts.c),
// but on a small glass, where the world has more room for it.
static void clock_now(void) {
    Text here = text_of(&show->m.clock);
    here.alpha = 1;                    // it goes on, whatever the numbers do
    const Text there = text_at_home(WRITTEN_CLOCK);
    if (!there.s[0] || !here.s[0]) {   // a title that isn't a clock, or too small a panel for one on the meters
        goes(here, .5f);
        grown(there, ramp(part(GO_CLOCK), GROWS), .5f, .5f);
    } else if (here.face == there.face && here.x == there.x && here.y == there.y) say(there);
    else if ((here.face >= VG_T34 && here.face <= VG_T56) == (there.face >= VG_T34 && there.face <= VG_T56)) say(text_mix(held(here, .5f), held(there, .5f), part(GO_CLOCK)));
    else {                             // another lettering: the one fades into the other on the way
        const float p = part(GO_CLOCK), other = ramp(p, LETTERS_CHANGE);
        Text a = text_mix(held(here, .5f), held(there, .5f), p), b = a;
        a.s = here.s, a.face = here.face, a.alpha = 1 - other;
        b.s = there.s, b.face = there.face, b.alpha = other;
        say(a);
        say(b);
    }
}
static void words(const Bar bars[2]) {
    const VgMeters* m = &show->m;
    clock_now();
    for (int i = 0; i < m->count; i++) into_its_bar(&m->meter[i], &bars[i], part(i ? GO_NUMBER_WEEK : GO_NUMBER));
}
static void spinner_word(int rest) {
    char line[64];
    Text a = text_of(&show->m.word), b = text_at_home(WRITTEN_WORD);
    if (!a.s[0] && !show->word[0]) return;
    Text star = a;                     // apart from the word only where the world has no room for it
    star.s = "";
    if (told.plain) {                  // a message: in the middle of the same line, and no larger than it fits
        if (!a.s[0]) a = b;
        const float middle = held(a, .5f).x;
        a.s = told.word;
        int left, right;
        glass_visible((int)a.y - glass.dy, (int)a.y - glass.dy + 4, 0, &left, &right);
        while (text_width(&a) > right - left - 4 && a.face > VG_M18) a.face--;
        if (text_width(&a) > right - left - 4) {
            a.s = b.s;
            a.face = b.face;
        }
        a.x = (int)(middle - text_width(&a) * .5f);
    } else if (show->word[0]) {        // one word and one star all the way
        // It may be another word than the one the meters had: in the same middle, as LVGL sets it.
        const char* const had = strchr(a.s, ' ');
        const int other = a.s[0] && (!had || strcmp(had + 1, show->word)), half = (int)text_width(&a) / 2;
        snprintf(line, sizeof(line), "%s %s", star_now(), show->word);
        a.s = b.s = line;
        if (other) a.x += half - (int)text_width(&a) / 2;
        if (layout.no_star && !rest) {
            star.s = star_now();
            a.x += text_width_to(&a, strlen(star.s) + 1);
            a.s = b.s = show->word;
        }
    }
    a.alpha = 1;
    if (rest) {
        say(a);
        return;
    }
    if (!told.plain) b.x = (int)(CENTER + glass.dx + layout.word.dx - text_width(&b) * .5f);      // the world may have written another word there so far
    const float p = part(GO_WORD), left = 1 - p;
    const Text t = text_mix(a, b, p);
    if (star.s[0] && left > .02f) {    // it gets smaller and smaller beside it
        star.size = size_of(&star) * left;
        star.x = t.x - (a.x - star.x) * left;
        star.y = t.y;
        star.snap = 0;
        star.alpha = 1;
        say(star);
    }
    say(t);
}

// ---- All parts of the picture

static float foot;                     // so far down the land is to be seen
// The meters, to the pixel.
static void meters(void) {
    const VgMeters* m = &show->m;
    const float alpha = m->opa / 255.0f;
    Text time = text_of(&m->clock);
    time.alpha = 1;
    for (int i = 0; i < m->count; i++) {
        const VgMeter* q = &m->meter[i];
        box(&q->card, alpha);
        box(&q->pill, alpha);
        say(text_of(&q->title));
        say(text_of(&q->percent));
        say(text_of(&q->reset));
        const Bar b = bar_of(q);
        part_bar(&b);
    }
    say(time);
    spinner_word(1);
    battery_left(1, m->battery.c);
}
// A card folds down on its bar from above and below, wherever that is by now.
// Its pill and its line stay on it and draw in with it.
static void card(int i, const Bar* bar) {
    const VgMeter* q = &show->m.meter[i];
    const VgBox *c = &q->card, *p = &q->pill;
    const float alpha = show->m.opa / 255.0f, f = 1 - part(GO_CARD + i), *now = card_now[i];
    if (f <= 0) return;
    // At the foot it reaches at least as far below the bar as its line does.
    const float foot_now = f < 1 ? fmaxf(now[3], bar->y + (c->y + c->h - q->bar.y - q->bar.h * .5f) * f) : now[3];
    part_box(now[0], now[1], now[2] - now[0], foot_now - now[1], c->r, c->c, alpha, 2000);
    const float s = seen(f), title = s * s;            // squared: a full bar has its number go by under there
    if (title > .04f && c->w > 0 && c->h > 0) {
        float x = p->x + p->w * .5f, y = p->y + p->h * .5f;
        Text t = held(text_of(&q->title), .5f);
        const float below = t.y - y;
        on_card_at(i, &x, &y);
        part_box(x - p->w * title * .5f, y - p->h * title * .5f, p->w * title, p->h * title, p->r * title, p->c, alpha, 2000);
        t.x = x;
        t.y = y + below * title;
        t.size = size_of(&t) * title;
        t.snap = 0;
        say(t);
    }
    // Its line goes along with the bar and draws in on it, no larger than there is room for it between the two.
    Text line = held(text_of(&q->reset), .5f);
    float row = 0;
    const float off = middle_of(&line) - (q->bar.y + q->bar.h * .5f), room = (fabsf(off) * f - bar->th * .5f) / fmaxf(fabsf(off) - q->bar.h * .5f, 1), size = fminf(s, room);
    if (size <= .04f) return;
    on_card_at(i, &line.x, &row);
    line.size = size_of(&line) * size;
    line.y = bar->y + off * f + line.size * .5f;
    line.snap = 0;
    say(line);
}
void home_pose(float u) {
    const VgMeters* m = &show->m;
    parts_clear();
    foot = layout.window.bottom;
    if (u <= 0 && home_rests(0)) {
        meters();
        return;
    }
    // The bars grow to the width of the glass on their way down. What stands on
    // the cards comes first, then they do, and the words pass in front of both.
    Bar bars[2];
    for (int i = 0; i < m->count; i++) {
        const Bar a = bar_of(&m->meter[i]), b = bar_at_home(m->count == 1 ? 1 : i);
        bars[i] = bar_mix(&a, &b, part(i ? GO_BAR_WEEK : GO_BAR));
        bars[i].stand = 1;
        card_folds(i, &bars[i]);
        foot = fminf(foot, bars[i].y - bars[i].th * .5f - (layout.bar_y[0] - layout.window.bottom));
    }
    for (int i = 0; i < m->count; i++) card(i, &bars[i]);
    for (int i = m->count - 1; i >= 0; i--) part_bar(&bars[i]);
    parts->behind = change.world && u >= BEHIND;
    if (!change.own_words) words(bars);
    parts->behind = 0;
    spinner_word(0);
    battery_left(left(), m->battery.c);
}

// ---- And what the rest of the change has to know

void home_window(void) {
    // Down to the bar under it, wherever that is now.
    if (foot < layout.window.bottom) glass_reach(layout.window.bottom, (int)foot); else glass_at_rest();
    const float sky = part(GO_SKY);
    change.rise = RISES * px() * (1 - sky);
    change.high = sky;                 // it reaches up to the top, behind the clock, and must not be there at once
}
void home_read(void) {
    battery_read();
}
