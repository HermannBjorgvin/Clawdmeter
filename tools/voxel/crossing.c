// The change between the meters and the world on one glass, there and back, with
// every kind of numbers: the checks of matrix.py for it. Knows the inside of
// the renderer.
//
//   crossing <w> <h> <corner>
//
// Says it as matrix.c does: problem or note, kind, where, text, by tabs.
#include "world_change.h"
#include "world_dial.h"
#include "world_shapes.h"
#include "world_weather.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void tool_meters(int w, int h, int round, const VgNow* n, const char* reset0, const char* reset1, const char* word, VgMeters* m);
int tool_fits(const VgMeters* m);

#define STEP (1000 / 120.0f)
enum { MOST = 700 };
static uint16_t *background_, *now, *before, *first;      // that of vg_init, and three pictures
static VgMeters meters;
static const char *where, *way;

static struct { char kind[24], where[40], text[160]; int count; float worst; } said[80];
static int said_count;
static void say_so(const char* kind, float how_bad, const char* text) {
    char at[40];
    snprintf(at, sizeof(at), "%s %s", way, where);
    int i = 0;
    while (i < said_count && (strcmp(said[i].kind, kind) || strcmp(said[i].where, at))) i++;
    if (i == 80) return;
    if (i == said_count) {
        said_count++;
        snprintf(said[i].kind, sizeof(said[i].kind), "%s", kind);
        snprintf(said[i].where, sizeof(said[i].where), "%s", at);
    }
    said[i].count++;
    if (how_bad <= said[i].worst) return;
    said[i].worst = how_bad;
    snprintf(said[i].text, sizeof(said[i].text), "%s", text);
}
#define SAY(kind, how_bad, ...) do { char t_[160]; snprintf(t_, sizeof(t_), __VA_ARGS__); say_so(kind, how_bad, t_); } while (0)

// ---- One picture

static int store_most, store_shapes;   // the most room the shapes have taken
static void draw(void) {
    static int room;                   // how wide the world is at rest: the board's strips have so many pixels, however wide the change is
    int a, b, c, d;
    if (!vg_window(&a, &b, &c, &d)) room = c;
    const int lines = (room ? room : c) * 8 / c & ~1;
    vg_strips(b, lines > 2 ? lines : 2);
    vg_blocks_share();
    vg_prep();
    vg_shapes(0);
    vg_shapes(1);
    if (bundle_count[0] + bundle_count[1] > store_most) {
        store_most = bundle_count[0] + bundle_count[1];
        store_shapes = vg_prims;
    }
    for (int y = 0; y < glass.h; y += 16) vg_rows(y, y + 16 < glass.h ? y + 16 : glass.h, now + y * glass.w, 0, glass.w);
    while (vg_dirty(&a, &b, &c, &d)) {}
}
// How different two colours are: 0 nobody sees it, 8 anybody does. In between
// it counts for much less, or a dark sky that rises evenly, a step of colour now and
// then in whole rows at once, would pop.
static int apart(uint16_t a, uint16_t b) {
    a = (uint16_t)(a << 8 | a >> 8);
    b = (uint16_t)(b << 8 | b >> 8);
    int d = abs((a >> 11) - (b >> 11));
    d = fmaxf(d, abs((a >> 5 & 63) - (b >> 5 & 63)) >> 1);
    d = fmaxf(d, abs((a & 31) - (b & 31)));
    return d > 8 ? 8 : d * d / 8;
}
// Him, who has his own pace.
static int restless(int x, int y, const int box[4]) { return x >= box[0] && x < box[2] && y >= box[1] && y < box[3]; }
static void where_he_is(int box[4]) {
    box[0] = box[1] = 9999;
    box[2] = box[3] = -1;
    if (!change.on || (change.world && change.him >= 0)) {     // in the world
        box[0] = (int)(him->left + glass.dx - 3 * pic.zoom);
        box[1] = (int)(him->top + glass.dy - 3 * pic.zoom);
        box[2] = (int)(him->left + glass.dx + 58 * pic.zoom);
        box[3] = (int)(him->top + glass.dy + 41 * pic.zoom);
        return;
    }
    for (int i = 0; parts && i < parts->count; i++) {
        const Part* p = &parts->list[i];
        if (p->kind == PART_HIM) { box[0] = p->x0 - 12; box[1] = p->y0 - 12; box[2] = p->x1 + 12; box[3] = p->y1 + 12; }
    }
}

// ---- Words

// Where the ink of a drawing begins and ends: a battery has much air around it.
static void ink_of(const Letter2* l, float box[4]) {
    int x0 = l->w, y0 = l->h, x1 = 0, y1 = 0;
    for (int y = 0, n = 0; y < l->h; y++) for (int x = 0; x < l->w; x++, n++) {
        if (l->bits && (n & 1 ? l->bits[n >> 1] & 15 : l->bits[n >> 1] >> 4) < 2) continue;
        x0 = x < x0 ? x : x0;
        y0 = y < y0 ? y : y0;
        x1 = x >= x1 ? x + 1 : x1;
        y1 = y + 1;
    }
    box[0] = l->x + x0 * l->sx;
    box[1] = l->y + y0 * l->sy;
    box[2] = l->x + x1 * l->sx;
    box[3] = l->y + y1 * l->sy;
}
// The clock on its way from one lettering into another: the same line twice, and
// together no more than one of it.
static int one_fades(const Part* p, const Part* q) {
    return p->text.end - p->text.first == q->text.end - q->text.first && p->text.alpha + q->text.alpha <= 33 && abs(p->x0 + p->x1 - q->x0 - q->x1) < 8 && abs(p->y1 - q->y1) < 6;
}
static void check_words(float u) {
    struct { float x0, y0, x1, y1; const Part* p; } box[MAX_PARTS];
    int n = 0;
    for (int i = 0; i < parts->count; i++) {
        const Part* p = &parts->list[i];
        if (p->kind != PART_TEXT || p->text.alpha < 3) continue;
        box[n].x0 = box[n].y0 = 9999;
        box[n].x1 = box[n].y1 = -9999;
        for (int k = p->text.first; k < p->text.end; k++) {
            const Letter2* l = &parts->letters[k];
            float at[4];
            ink_of(l, at);
            const float x0 = at[0], y0 = at[1], x1 = at[2], y1 = at[3];
            if (x1 <= x0) continue;
            box[n].x0 = fminf(box[n].x0, x0);
            box[n].y0 = fminf(box[n].y0, y0);
            box[n].x1 = fmaxf(box[n].x1, x1);
            box[n].y1 = fmaxf(box[n].y1, y1);
            for (int c = 0; c < 2; c++) {
                const int y = (int)(c ? y1 - 1 : y0 + 1);
                int left, right;
                if (y < 0 || y >= glass.h) { SAY("words cut", 99, "a letter is above or below the glass at u %.2f", u); continue; }
                glass_visible(y - glass.dy, y - glass.dy + 1, 0, &left, &right);
                const float out = fmaxf(left + glass.dx - x0, x1 - (right + glass.dx));
                const int battery = l->w == show->m.battery.w && x0 >= show->m.battery.x && x1 <= show->m.battery.x + l->w;       // where the home screen has it
                if (out > 2 && !battery) SAY("words cut", out, "a letter is %.0f pixels over the edge at u %.2f, x %.0f y %d", out, u, x0, y);
            }
        }
        box[n].p = p;
        if (box[n].x1 > box[n].x0) n++;
    }
    // Nor does any of it lie on a bar: it draws in on its way past them.
    for (int i = 0; i < parts->count; i++) for (int a = 0; a < n && parts->list[i].kind == PART_BAR; a++) {
        const Bar* q = &parts->bars[parts->list[i].bar].b;
        const float down = fminf(box[a].y1, q->y + q->th * .5f) - fmaxf(box[a].y0, q->y - q->th * .5f);
        const float across = fminf(box[a].x1, q->x + (1 - q->at) * q->len) - fmaxf(box[a].x0, q->x - q->at * q->len);
        if (across > 0 && down > 1.5f) SAY("words on a bar", down, "a word lies %.0f pixels deep on a bar at u %.2f, x %.0f y %.0f, %.0f x %.0f", down, u, box[a].x0, box[a].y0, box[a].x1 - box[a].x0, box[a].y1 - box[a].y0);
    }
    for (int a = 0; a < n; a++) for (int b = a + 1; b < n; b++) {
        const float across = fminf(box[a].x1, box[b].x1) - fmaxf(box[a].x0, box[b].x0), down = fminf(box[a].y1, box[b].y1) - fmaxf(box[a].y0, box[b].y0);
        if (across > 3 && down > 2 && !one_fades(box[a].p, box[b].p)) SAY("words overlap", across * down, "two words share %.0f x %.0f pixels at u %.2f, x %.0f y %.0f", across, down, u, fmaxf(box[a].x0, box[b].x0), fmaxf(box[a].y0, box[b].y0));
    }
}

// On a round glass the lanes are narrow, so it is the ink that counts: words
// stay two pixels apart, those next to each other in a line just don't touch,
// and the ring keeps three pixels to itself.
static void ink(int i, uint16_t* to, int row, int rows) {
    Part keep = parts->list[0];
    const int count = parts->count;
    parts->list[0] = parts->list[i];
    parts->count = 1;
    memset(to, 0, (size_t)glass.w * rows * 2);
    for (int y = row; y < row + rows; y += 16) parts_paint(y, y + 16 < row + rows ? y + 16 : row + rows, to + (y - row) * glass.w, 0, glass.w, parts->list[0].behind);
    parts->list[0] = keep;
    parts->count = count;
}
static void check_ink(float u) {
    enum { ROWS = 100 };
    static uint16_t *a, *b;
    if (!a) a = malloc(glass.w * ROWS * 2), b = malloc(glass.w * ROWS * 2);
    const float c = glass.w * .5f, most = (glass.hole - 3) * (glass.hole - 3);
    for (int i = 0; i < parts->count; i++) {
        const Part* p = &parts->list[i];
        if (p->kind != PART_TEXT || p->text.alpha < 3) continue;
        const int y0 = p->y0 - 3 > 0 ? p->y0 - 3 : 0, rows = p->y1 + 3 - y0 < ROWS ? p->y1 + 3 - y0 : ROWS;
        ink(i, a, y0, rows);
        int out = 0;
        for (int y = 0; y < rows; y++) for (int x = 0; x < glass.w; x++) {
            const float dx = x + .5f - c, dy = y0 + y + .5f - c;
            if (a[y * glass.w + x] && dx * dx + dy * dy > most) out++;
        }
        if (out) SAY("words cut", out, "%d pixels of a word touch the ring at u %.2f, x %d y %d", out, u, p->x0, p->y0);
        int c[4], close = 0;           // nor near the clock, which isn't a part
        if (clock_box(c) && c[3] + 2 > y0) {
            memset(b, 0, (size_t)glass.w * rows * 2);
            for (int y = c[1] > y0 ? c[1] : y0; y < c[3] && y < y0 + rows; y++) clock_row(y, 0, glass.w, b + (y - y0) * glass.w);
            for (int y = 2; y < rows - 2; y++) for (int x = 2; x < glass.w - 2; x++) close += a[y * glass.w + x] && (b[y * glass.w + x] || b[(y - 2) * glass.w + x] || b[(y + 2) * glass.w + x] || b[y * glass.w + x - 2] || b[y * glass.w + x + 2]);
        }
        if (close) SAY("words touch", close, "%d pixels of a word touch the clock at u %.2f, x %d y %d", close, u, p->x0, p->y0);
        for (int k = i + 1; k < parts->count; k++) {
            const Part* q = &parts->list[k];
            if (q->kind != PART_TEXT || q->text.alpha < 3 || one_fades(p, q) || q->x0 > p->x1 + 3 || p->x0 > q->x1 + 3 || q->y0 > p->y1 + 3 || p->y0 > q->y1 + 3) continue;
            const int side = (p->y1 < q->y1 ? p->y1 : q->y1) - (p->y0 > q->y0 ? p->y0 : q->y0), low = p->y1 - p->y0 < q->y1 - q->y0 ? p->y1 - p->y0 : q->y1 - q->y0;
            const int near = side * 2 > low ? 0 : 2;
            ink(k, b, y0, rows);
            int touch = 0;
            for (int y = near; y < rows - near; y++) for (int x = near; x < glass.w - near; x++) {
                if (!a[y * glass.w + x]) continue;
                int hit = 0;
                for (int j = -near; j <= near && !hit; j++) for (int l = -near; l <= near; l++) hit |= b[(y + j) * glass.w + x + l] != 0;
                touch += hit;
            }
            if (touch) SAY("words touch", touch, "two words touch in %d pixels at u %.2f: x %d y %d, and x %d y %d", touch, u, p->x0, p->y0, q->x0, q->y0);
        }
    }
}

// ---- Pops: a step in which much more becomes different than in those around it

static struct { float u; int changed, x, y; } steps[MOST];
static int step_count;
static void measure(float u) {
    static int was[4];
    int box[4], n = 0;
    long sx = 0, sy = 0;
    where_he_is(box);
    for (int y = 0; y < glass.h; y++) for (int x = 0; x < glass.w; x++) {
        const int i = y * glass.w + x;
        const int d = now[i] == before[i] ? 0 : apart(now[i], before[i]);
        if (!d || restless(x, y, box) || restless(x, y, was)) continue;
        n += d;
        sx += d * x;
        sy += d * y;
    }
    memcpy(was, box, sizeof(was));
    if (step_count == MOST) return;
    steps[step_count].u = u;
    steps[step_count].changed = n / 8;
    steps[step_count].x = n ? sx / n : 0;
    steps[step_count++].y = n ? sy / n : 0;
}
static int by_size(const void* a, const void* b) { return *(const int*)a - *(const int*)b; }
// How much becomes different in as much of the way. 0 where it stands still.
static float pace_at(int i) {
    const float on = i > 0 && i < step_count ? fabsf(steps[i].u - steps[i - 1].u) : 0;
    return on > 1e-4f ? steps[i].changed / on : 0;
}
static void check_pops(void) {
    const int all = glass.w * glass.h;
    for (int i = 1; i < step_count; i++) {
        int near[12], n = 0;
        for (int k = i - 12; k <= i + 12; k += 2) if (k > 0 && k < step_count && k != i) near[n++] = steps[k].changed;      // every other step is twice as long: STEP is one and a half of change_step's
        qsort(near, n, sizeof(int), by_size);
        const int usual = near[n * 3 / 4];
        // What pops is there in one picture. Where both beside it are as busy the land is only on its way up, by whole rows: 4 in one step and 3 in the next.
        const float calm = fminf(pace_at(i - 1), pace_at(i + 1));
        if (steps[i].changed > 2.2f * usual + all * .008f && !(calm > 0 && pace_at(i) < 1.4f * calm))
            SAY("pops", (float)steps[i].changed / (usual + 1), "%d pixels change at once at u %.3f where %d are usual, around %d, %d", steps[i].changed, steps[i].u, usual, steps[i].x, steps[i].y);
    }
}

// ---- There and back

// The northern lights are down before the numbers stand where they were, and
// don't come up before there is land: else they are a green line across them.
static float sky_area(void) {
    double area = 0;
    shapes_reset();
    this_core = 0;
    sky_draw();
    for (int i = 0; i < shape_count[0]; i++) if (shapes[i].kind == SHAPE_FILL) area += (double)(shapes[i].xr - shapes[i].xl) / 32 * (shapes[i].y1 - shapes[i].y0);
    return (float)area;
}
static int lights_seen;                // in so many pictures
static void check_lights(int in, float ms) {
    const float much = weather.aurora, limit = in ? (layout.round ? 900 : 700) : layout.round ? 230 : 1100;
    if (much <= 0 || !vg_changing() || !change.world) return;
    const float with = sky_area();
    weather.aurora = 0;
    const float seen = with - sky_area();
    weather.aurora = much;
    if (seen < 1) return;
    lights_seen++;
    if (in ? ms < limit : ms > limit) SAY("lights in the way", seen, "%.0f pixels of the northern lights %.0f ms after the tap", seen, ms);
}
static void one_step(void) {
    vg_step(STEP);
    draw();
    check_lights(!strcmp(way, "in,"), step_count * STEP);
    if (vg_changing()) (layout.round ? check_ink : check_words)(vg_change_at());
    measure(vg_change_at());
    uint16_t* t = now;
    now = before;
    before = t;
}
// With cards and bars the world's clock is that of the meters, but where they
// have none or a small one: then there is no less of it.
static void check_clock(void) {
    Written w[N_WRITTEN];
    words_written(w);
    if (layout.round || !meters.clock.s[0]) return;
    const int face = vg_face(meters.clock.font), much = vg_capital(w[0].face) - vg_capital(face);
    if (much < 0 || (vg_capital(face) >= vg_capital(VG_T34) && (much || w[0].x != meters.clock.x || w[0].y != meters.clock.y)))
        SAY("clock moves", 1, "in the world it is in font %d at %.1f, %d, on the meters in %d at %d, %d", w[0].face, w[0].x, w[0].y, face, meters.clock.x, meters.clock.y);
}
static void there_and_back(const VgNow* n, const char* reset0, const char* reset1) {
    const size_t bytes = (size_t)glass.w * glass.h * 2;
    vg_now(n);
    vg_reset();
    tool_meters(glass.w, glass.h, layout.round, n, reset0, reset1, glass.w < 200 ? "\xe2\x9c\xbd Baking\xe2\x80\xa6" : "\xe2\x9c\xbd Elucidating\xe2\x80\xa6", &meters);
    check_clock();
    if (!layout.round && !tool_fits(&meters)) return;   // the board takes a shorter form
    way = "in,";
    if (!vg_change(&meters, 0)) exit(1);
    vg_step(.01f);
    draw();
    memcpy(first, now, bytes);
    memcpy(before, now, bytes);
    (layout.round ? check_ink : check_words)(0);
    step_count = 0;
    while (vg_changing() == 1 && step_count < MOST - 40) one_step();
    if (vg_changing()) SAY("never ends", 1, "it still isn't in the world after %.1f s", step_count * STEP / 1000);
    for (int i = 0; i < 10; i++) one_step();           // and on, in the world
    check_pops();
    way = "out,";
    vg_step(3000);
    draw();
    memcpy(before, now, bytes);
    if (!vg_change(&meters, 1)) exit(1);
    step_count = 0;
    while (vg_changing() == 1 && step_count < MOST) one_step();
    if (vg_changing() != 2) SAY("never ends", 1, "it still isn't back after %.1f s", step_count * STEP / 1000);
    check_pops();
    // The last picture is the one it began with; only the star goes on.
    int differ = 0, at = 0, box[4];
    where_he_is(box);
    const int word = meters.word.y - 40 * glass.h / 480;
    for (int i = 0; i < glass.w * glass.h; i++) if (before[i] != first[i] && i / glass.w < word && !restless(i % glass.w, i / glass.w, box)) { differ++; at = i; }
    if (differ) SAY("ends differ", differ, "back on the meters %d pixels aren't as they were, one at %d, %d", differ, at % glass.w, at / glass.w);
    vg_change_end();
}

// He is at the glass with something to say, or was a moment ago, and it goes to
// the meters: he gets there, and neither he nor the land changes its size at once.
static void from_the_glass(void) {
    static const float SINCE[] = {-1, 0, 40, 90, 200, 500, 900, 1400};         // ms since the answer, -1: there is none
    static const float CALLED[] = {500, 1500, 2600, 3600, 5200, 9000};          // ms since he was called
    static char at[40];
    way = "out,";
    where = at;
    for (int c = 0; c < 6; c++) for (int s = 0; s < 8; s++) {
        snprintf(at, sizeof(at), "called %.1f s ago", CALLED[c] / 1000);
        vg_reset();
        for (int i = 0; i < 120; i++) vg_step(25);
        vg_call(120000);
        for (float t = 0; t < CALLED[c]; t += STEP) vg_step(STEP);
        if (SINCE[s] >= 0) vg_calm();
        for (float t = 0; t < SINCE[s]; t += STEP) vg_step(STEP);
        float zoom = pic.zoom;
        int horizon = pic.horizon, seen = 1;
        if (!vg_change(&meters, 1)) exit(1);
        float t = 0;
        for (; t < 9000 && vg_changing() == 1; t += STEP) {
            vg_step(STEP);
            if (!vg_changing() || !change.world) continue;
            const int is = change.him >= 0;
            if (seen && is && fabsf(pic.zoom / zoom - 1) > .08f) SAY("pops", fabsf(pic.zoom / zoom - 1) * 100, "he is %.1f a cell and then %.1f, %.0f ms after the answer, %.0f ms on", zoom, pic.zoom, SINCE[s], t);
            if (abs(pic.horizon - horizon) > 25 * px()) SAY("pops", abs(pic.horizon - horizon), "the horizon goes %d rows at once, %.0f ms after the answer, %.0f ms on", abs(pic.horizon - horizon), SINCE[s], t);
            seen = is;
            zoom = pic.zoom;
            horizon = pic.horizon;
        }
        if (vg_changing() != 2) SAY("never ends", t, "%.0f ms after the answer it still isn't back after %.1f s", SINCE[s], t / 1000);
        vg_change_end();
    }
}
// Nothing of a change stays in the world's background, wherever it ends.
static void nothing_stays(void) {
    const size_t bytes = (size_t)glass.w * glass.h * 2;
    way = "in,";
    where = "again";
    vg_reset();
    for (int i = 0; i < 100; i++) vg_step(25);
    memcpy(first, background_, bytes);
    for (int ends = 0; ends < 6; ends++) {             // after so many ms it is cut, 0: it isn't
        vg_change(&meters, 1);
        for (float t = 0; vg_changing() == 1 && (!ends || t < ends * 180); t += STEP) vg_step(STEP);
        vg_change_end();
        vg_change(&meters, 0);
        for (float t = 0; vg_changing() == 1 && (!ends || t < ends * 180); t += STEP) vg_step(STEP);
        if (ends) vg_change_end();
        for (int i = 0; i < 200; i++) vg_step(25);
        int differ = 0, one = 0;
        for (int i = 0; i < glass.w * glass.h; i++) if (background_[i] != first[i]) { differ++; one = i; }
        if (differ) SAY("left behind", differ, "%d pixels stay in the background, cut after %d ms, one at %d, %d", differ, ends * 180, one % glass.w, one / glass.w);
    }
}

// The first pictures on the way to the world say what the meters said, however
// the world last had its bars: after a start, when the numbers have gone on
// while the meters were up, with or without vg_keep_up, or when it has them.
static void first_pictures(const VgNow* told_) {
    enum { PICTURES = 14 };
    static uint16_t* as_told;
    const size_t all = (size_t)glass.w * glass.h;
    if (!as_told) as_told = malloc(all * 2 * PICTURES);
    VgNow with_word = *told_;          // or the world makes one up
    const VgNow* const n = &with_word;
    snprintf(with_word.word, sizeof(with_word.word), "%s", strchr(meters.word.s, ' ') + 1);
    way = "in,";
    vg_change(&meters, 0);
    vg_step(1.2f);                     // change_step keeps what is left of its small steps: with these it doesn't fall now into one picture and now into the next
    vg_change_end();
    enum { AFTER_A_START, OTHERS, KEPT_UP, AS_TOLD };
    for (int since = AS_TOLD; since >= 0; since--) {
        static const char* const names[] = {"after a start", "other numbers before", "kept up", "as told"};
        where = names[since];
        VgNow other = *n;
        for (int r = 0; r < 2; r++) if (other.used[r] >= 0) other.used[r] = other.used[r] > 50 ? 12 : 91;
        other.fable = 5;
        vg_now(since == OTHERS || since == KEPT_UP ? &other : n);
        vg_reset();
        for (int i = 0; i < 40; i++) vg_step(25);
        if (!since) {
            vg_quit();
            if (!vg_init(background_)) exit(1);
        }
        vg_now(n);
        if (since == KEPT_UP) {        // and the first picture has nothing to paint any more
            int calls = 0;
            while (vg_keep_up(2) && calls < 200) calls++;
            if (calls == 200) SAY("bars not so", 1, "they are never done while the meters are up");
        }
        if (!vg_change(&meters, 0)) exit(1);
        if (since == KEPT_UP && bars_due()) SAY("bars not so", bars_due(), "%d pieces are left for the first picture", bars_due());
        for (int i = 0; i < PICTURES; i++) {
            uint16_t* const was = as_told + i * all;
            vg_step(i ? 2 * STEP : 4 * STEP);    // the board's first one comes after as long as a picture takes
            draw();
            int box[4], differ = 0, at = 0;
            where_he_is(box);
            if (since == AS_TOLD) memcpy(was, now, all * 2);
            else for (int k = 0; k < (int)all; k++) if (now[k] != was[k] && !restless(k % glass.w, k / glass.w, box)) { differ++; at = k; }
            if (differ) SAY("bars not so", differ, "%d pixels aren't as told, %.0f ms after the tap, one at %d, %d", differ, (4 + 2 * i) * STEP, at % glass.w, at / glass.w);
        }
        vg_change_end();
    }
}

int main(int count, char** args) {
    if (count < 4) return 2;
    if (!vg_glass(atoi(args[1]), atoi(args[2]), atoi(args[3]))) return 0;
    const size_t pixels = (size_t)glass.w * glass.h;
    background_ = calloc(pixels, 2);
    now = calloc(pixels, 2);
    before = calloc(pixels, 2);
    first = calloc(pixels, 2);
    if (!vg_init(background_)) return 1;
    static const struct { const char *name, *clock; int mins[2], mode; const char *reset0, *reset1; float hour; int used[2], fable; float pace[2]; int level[2], none, stale; } ALL[] = {
        {"day", "10:24 AM", {96, 5442}, 0, "Resets in 1h 36m", "Resets in 3d 18h", 10.4f, {62, 48}, 21, {68, 46}, {1, 2}, 0, 0},
        {"night, 24 h", "3:17", {203, 8700}, 0, "Resets in 3h 23m", "Resets in 6d 1h", 3.28f, {9, 9}, -1, {32, 14}, {1, 1}, 0, 0},
        {"all used", "10:24 PM", {298, 40}, 0, "Resets in 4h 58m", "Resets in 40m", 22.4f, {100, 100}, 100, {99, 99}, {3, 3}, 0, 0},
        {"not started", "6:51 AM", {-1, 10020}, 0, "Not started", "Resets in 6d 23h", 6.85f, {0, 0}, 0, {-1, 1}, {1, 1}, 0, 0},
        {"week only", "10:24 AM", {-1, 5442}, 0, "", "Resets in 3d 18h", 10.4f, {-1, 48}, 21, {-1, 46}, {1, 1}, 1, 0},
        {"stale", "12:59 PM", {96, 5442}, 0, "Resets in 1h 36m", "Resets in 3d 18h", 12.98f, {62, 48}, 21, {68, 46}, {1, 1}, 0, 1},
        {"no week", "12:59 PM", {96, -1}, 0, "Resets in 1h 36m", "---", 12.98f, {62, -1}, -1, {68, -1}, {1, 1}, 0, 0},
        {"time", "12:59 PM", {288, 3168}, 1, "Resets at 10:48pm", "Resets Wed 10:48pm", 12.98f, {88, 88}, 80, {68, 66}, {2, 2}, 0, 0},
        {"both", "12:59 PM", {288, 3168}, 2, "Resets 4h 48m (10:48pm)", "Resets 2d 4h (Wed 10:48pm)", 12.98f, {88, 88}, 80, {68, 66}, {2, 2}, 0, 0},
        {"both, half", "12:59 PM", {288, 3168}, 2, "Resets at 10:48pm", "Resets Wed 10:48pm", 12.98f, {88, 88}, 80, {68, 66}, {2, 2}, 0, 0},
        {"widest", "12:58 PM", {288, 10020}, 0, "Resets in 4h 48m", "Resets in 6d 23h", 12.97f, {100, 100}, 22, {60, 40}, {3, 3}, 0, 0},
        {"narrow, wide", "12:58 PM", {125, 5220}, 0, "Resets in 2h 5m", "Resets in 3d 15h", 6.85f, {7, 100}, 22, {60, 40}, {1, 3}, 0, 0},
        {"wide, narrow", "12:58 PM", {125, 5220}, 0, "Resets in 2h 5m", "Resets in 3d 15h", 6.85f, {100, 3}, 2, {60, 40}, {3, 1}, 0, 0},
        {"snow", "10:24 PM", {96, 5442}, 0, "Resets in 1h 36m", "Resets in 3d 18h", 22.4f, {62, 48}, 21, {68, 46}, {1, 2}, 0, 0},
        {"lights", "3:17", {203, 5442}, 0, "Resets in 3h 23m", "Resets in 3d 18h", 3.28f, {9, 48}, 21, {32, 46}, {1, 1}, 0, 0},
        {"alert", "10:24 AM", {96, 5442}, 0, "Resets in 1h 36m", "Resets in 3d 18h", 10.4f, {62, 48}, 21, {68, 46}, {1, 2}, 0, 0}};
    for (int i = 0; i < (int)(sizeof(ALL) / sizeof(ALL[0])); i++) {
        VgNow n;
        memset(&n, 0, sizeof(n));
        where = ALL[i].name;
        n.hour = ALL[i].hour;
        const int lights = !strcmp(where, "lights");
        n.epoch = lights ? 1798236000u : 1798108800u;           // 25 December, 22:00: there are northern lights
        n.fable = ALL[i].fable;
        n.none = ALL[i].none;
        n.stale = ALL[i].stale;
        for (int r = 0; r < 2; r++) { n.used[r] = ALL[i].used[r]; n.pace[r] = ALL[i].pace[r]; n.level[r] = ALL[i].level[r]; }
        snprintf(n.clock, sizeof(n.clock), "%s", ALL[i].clock);
        vg_weather = strcmp(where, "snow") && !lights ? 0 : 2;
        n.plain = !strcmp(where, "alert");
        if (n.plain) snprintf(n.word, sizeof(n.word), "Permission needed!");
        there_and_back(&n, ALL[i].reset0, ALL[i].reset1);
        if (lights && !lights_seen && glass.sky_scale * 100 >= 48 && header_clear()) SAY("no lights", 1, "there should be northern lights, and there are none");
        if (i) continue;
        from_the_glass();
        nothing_stays();
        first_pictures(&n);
    }
    printf("%s\tstore of shapes\ton the way\t%d of %d bundles for the lists, %d of %d shapes\n", store_most > MAX_BUNDLES * 3 / 4 ? "problem" : "note", store_most, MAX_BUNDLES, store_shapes, MAX_SHAPES);
    for (int i = 0; i < said_count; i++) printf("problem\t%s\t%s\t%s (%d times)\n", said[i].kind, said[i].where, said[i].text, said[i].count);
    return 0;
}
