// What can go wrong only where it snows, and what the other checks don't look at.
//
//   snow <w> <h> <corner>
//
// - No flake, small or large, is on a letter or closer than two pixels to one:
//   once round his home with the widest texts, and with somebody needed, while
//   he calls, after he has gone back to his walk, and when nobody calls at all.
// - Every few minutes the world's x starts again further on (player_shift). The
//   picture is the same before and after.
// - In the evening snow is lit by the evening, and is neither sand nor his orange.
// - He finds his own prints after a whole lap in the thickest snowfall.
// - The setting has its say whenever it is changed: also after somebody has tried
//   something, and what should be lying by then lies.
// - It doesn't snow in front of the northern lights, and does again when they have
//   gone; they swell and sink slowly, in spells of 12 to 22 minutes, and some
//   nights have none.
// - The first flake doesn't have the whole land worked out again in one picture.
// - Whatever he does in the puddle on his path, or on its ice, it is under him, in
//   every age: a corner of a place that is laid there (gate_at_home) had covered it.
// - After the world was closed and opened again the ice is there, or gone, as the
//   weather has it by then.
//
// On stdout a line for each thing it has to say, as matrix.c.
#include "world_parts.h"
#include "world_weather.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int probe_letters(void);               // how many there are
extern Letter* letters;
#define FRAME (1000 / 30.0f)

static uint16_t *with, *without, *again;
static int problems;
static void say(const char* kind, const char* where, const char* text) {
    printf("problem\t%s\t%s\t%s\n", kind, where, text);
    problems++;
}

static VgNow at_hour(float hour) {
    VgNow n;
    memset(&n, 0, sizeof(n));
    n.hour = hour;
    n.epoch = 1798156800u + (uint32_t)(hour * 3600);           // 25 December
    n.used[0] = n.used[1] = 100;
    n.fable = 31;
    n.pace[0] = 55; n.pace[1] = 48;
    n.level[0] = n.level[1] = 1;
    strcpy(n.clock, "12:59 PM");
    return n;
}
static void begin(const VgNow* n, float x) {
    vg_level = 0;
    vg_start = x;
    vg_now(n);
    vg_reset();
    vg_begin(0);
}
static void prepared(void) {
    vg_blocks_share();
    vg_prep();
}
static void draw(uint16_t* to) {
    shapes_reset();
    vg_shapes(0);
    vg_shapes(1);
    vg_rows(0, glass.h, to, 0, glass.w);
}

// ---- Flakes and letters

static int is_large(int id) { return id == PROP_FLAKE0 || id == PROP_FLAKE1; }
// The same picture with its flakes and without, both without a word. large: only his.
static void flakes_alone(int large) {
    uint8_t alphas[MAX_LETTERS];
    const int n = probe_letters(), parts_now = parts->count, props_now = prop_count;
    const float air = weather.air;     // the flakes alone: how much it snows changes the blue of the sky, too
    static Prop kept[MAX_PROPS];
    for (int i = 0; i < n; i++) { alphas[i] = letters[i].alpha; letters[i].alpha = 0; }
    parts->count = 0;
    if (large) weather.air = 0;
    draw(with);
    memcpy(kept, props, props_now * sizeof(Prop));
    prop_count = 0;
    for (int i = 0; i < props_now; i++) if (!large || !is_large(kept[i].id)) props[prop_count++] = kept[i];
    weather.air = 0;
    // Where the work is divided stays: it counts props (vg_prep).
    draw(without);
    // The far town renews its picture in between, and that is no snow: a flake is there again when it is drawn once more.
    memcpy(props, kept, props_now * sizeof(Prop));
    prop_count = props_now;
    weather.air = large ? 0 : air;
    draw(again);
    weather.air = air;
    for (int k = 0; k < glass.w * glass.h; k++) if (again[k] != with[k]) with[k] = without[k];
    parts->count = parts_now;
    for (int i = 0; i < n; i++) letters[i].alpha = alphas[i];
}
static int flakes_in(float x0, float y0, float x1, float y1) {
    int n = 0;
    for (int y = y0 < 0 ? 0 : (int)y0; y < y1 && y < glass.h; y++)
        for (int x = x0 < 0 ? 0 : (int)x0; x < x1 && x < glass.w; x++) n += with[y * glass.w + x] != without[y * glass.w + x];
    return n;
}
#define AWAY 2
static struct { int pictures, on; float ms; int at_x, at_y; } near[2];
static int flakes_seen;                // small ones, since somebody set it to 0
static void check_letters(void) {
    for (int large = 0; large < 2; large++) {
        int there = !large;
        for (int i = 0; i < prop_count; i++) there |= is_large(props[i].id);
        if (!there) continue;
        flakes_alone(large);
        if (!large) flakes_seen += flakes_in(0, 0, glass.w, glass.bottom + glass.dy) > 0;
        int on = 0, x = 0, y = 0;
        for (int i = 0; i < probe_letters(); i++) {
            const Letter* const l = &letters[i];
            const int k = flakes_in(l->x + glass.dx - AWAY, l->y + glass.dy - AWAY, l->x + l->w + glass.dx + AWAY, l->y + l->h + glass.dy + AWAY);
            if (k && l->alpha >= 8) { on += k; x = l->x + glass.dx; y = l->y + glass.dy; }
        }
        for (int i = 0; i < parts->count; i++) {
            const Part* const p = &parts->list[i];
            for (int k = p->text.first; p->kind == PART_TEXT && k < p->text.end; k++) {
                const Letter2* const l = &parts->letters[k];
                const int m = l->w && l->sx > 0 ? flakes_in(l->x - AWAY, l->y - AWAY, l->x + l->w * l->sx + AWAY, l->y + l->h * l->sy + AWAY) : 0;
                if (m) { on += m; x = (int)l->x; y = (int)l->y; }
            }
        }
        if (!on) continue;
        near[large].pictures++;
        if (on > near[large].on) { near[large].on = on; near[large].ms = pic.ms; near[large].at_x = x; near[large].at_y = y; }
    }
}
static void say_letters(const char* where, int of) {
    static const char* const kinds[2] = {"flakes on words", "his flake on words"};
    char text[160];
    for (int i = 0; i < 2; i++) {
        if (!near[i].pictures) continue;
        snprintf(text, sizeof(text), "in %d of %d pictures less than %d pixels from a letter, the worst with %d pixels at x %d, y %d, at %.1f s", near[i].pictures, of, AWAY + 1, near[i].on, near[i].at_x, near[i].at_y, near[i].ms / 1000);
        say(kinds[i], where, text);
    }
    memset(near, 0, sizeof(near));
}
static void the_lap(void) {
    const VgNow n = at_hour(12.98f);
    int count = 0;
    begin(&n, 64);
    for (float t = 1000; t < 150000; t += 5 * FRAME, count++) {
        vg_begin(t);
        prepared();
        check_letters();
    }
    if (!flakes_seen) say("no flakes", "a lap", "it should snow, and there is no flake in any picture");
    say_letters("a lap", count);
}
static void an_alert(float calls_ms, const char* where) {
    const VgNow n = at_hour(12.98f);
    int count = 0;
    begin(&n, 64);
    for (float t = 0; t < 20000; t += FRAME) vg_begin(t);
    if (calls_ms > 0) vg_call(calls_ms);
    for (float t = 20000; t < 62000; t += FRAME, count++) {
        if (t >= 55000 && calling()) vg_calm();
        vg_begin(t);
        if (count % 4) continue;
        prepared();
        check_letters();
    }
    say_letters(where, count / 4);
}

// ---- One lap and the next

// The land, what sparkles on the water and how far the wind has bent the plants:
// none of it may go by an x that starts again.
// The edge of a thing may round the other way: then the same colour is one place beside.
static int next_to(const uint16_t* a, uint16_t colour, int k) {
    const int x = k % glass.w;
    return a[k] == colour || (x && a[k - 1] == colour) || (x < glass.w - 1 && a[k + 1] == colour);
}
static void the_seam(void) {
    static Block before[MAX_BLOCKS];
    char text[160];
    for (int i = 0; i < 16 * 2 * TOWN_AGES; i++) {     // all round his home, in every age, by day and by night
        VgNow n = at_hour(i / 16 & 1 ? 22 : 13);
        const float lap = 64 + i % 16 * 107;
        vg_town = i / 32 * 1000 + (i % 3 == 1 ? 500 : 0);
        vg_wear = i % 5 == 4 ? 70 : 0;
        begin(&n, lap);
        for (float t = 0; t <= 4000; t += FRAME) vg_begin(t);
        vg_begin(4000);
        if (!player_settled()) continue;
        prepared();
        memcpy(before, block_pool, vg_blocks * sizeof(Block));
        const float fall = weather.fall;
        weather.fall = 0;                  // small flakes go by the place on his lap, and that has moved
        draw(with);
        weather.fall = fall;
        player_shift(4096);
        vg_begin(4000);
        prepared();
        int others = 0, changed = 0;
        for (int k = 0; k < vg_blocks; k++) {
            const Block *a = &before[k], *b = &block_pool[k];
            others += abs(a->r - b->r) + abs(a->g - b->g) + abs(a->b - b->b) > 3 || a->side != b->side || fabsf(a->h - b->h) > .01f;
        }
        weather.fall = 0;
        draw(without);
        weather.fall = fall;
        for (int k = 0; k < glass.w * glass.h; k++) changed += !next_to(with, without[k], k);
        if (others) {
            snprintf(text, sizeof(text), "%d of %d blocks are others after his x has started again, at %.0f on his lap, town %d, wear %d, %.0f h", others, vg_blocks, lap, vg_town, vg_wear, n.hour);
            say("all of it changes", "the next lap", text);
        } else if (changed > glass.w * glass.h / 8000) {          
            snprintf(text, sizeof(text), "%d pixels are others after his x has started again, at %.0f on his lap, town %d, wear %d, %.0f h", changed, lap, vg_town, vg_wear, n.hour);
            say("all of it changes", "the next lap", text);
        }
    }
    vg_town = vg_wear = 0;
}

// ---- The colour of the evening

static void the_evening(void) {
    char text[160];
    float worst = -99, at = 0;
    for (float hour = 5; hour < 23; hour += .2f) {
        const VgNow n = at_hour(hour);
        begin(&n, 420);
        vg_begin(200);
        prepared();
        float sum[3] = {0, 0, 0}, all = 0;
        for (int k = 0; k < row_count; k++) {
            if (rows[k].near_z < LANE_Z + 8 || rows[k].near_z > LANE_Z + 60) continue;
            for (int i = 0; i < rows[k].count; i++) {
                const Block* const b = &row_blocks[k][i];
                float lamp[3] = {0, 0, 0};
                if (lamp_count) lamp_light((rows[k].first + i + .5f) * rows[k].size + stage_top()->base, rows[k].near_z - LANE_Z, lamp);
                if (lamp[0] > .02f || block_kind(b) != K_PLAIN) continue;
                sum[0] += b->r; sum[1] += b->g; sum[2] += b->b;
                all += 255;
            }
        }
        if (all <= 0) continue;
        const float warm = 100 * (sum[0] - sum[2]) / all;
        if (warm > worst) { worst = warm; at = hour; }
    }
    if (worst > 8) {
        snprintf(text, sizeof(text), "at %.1f h it has %.0f%% more red than blue: that is sand", at, worst);
        say("snow like sand", "the evening", text);
    }
}

// ---- His prints, the setting, the first flake

static void his_prints(void) {
    char text[160];
    const VgNow n = at_hour(13);
    begin(&n, 64);
    float t = 0;
    while (t < 20000) vg_begin(t += FRAME);
    const float from = pic.x;
    const int at = floor_int(lap_x(from) / 4) - 2;         // right behind him: further back its edges have fallen in (SETTLED), and that is wanted
    if (!weather.trodden) return;
    const int fresh = weather.trodden[lap_column(at)];
    while (pic.x < from + HOME_LAP - 60 && t < 400000) vg_begin(t += FRAME);
    const int old = weather.trodden[lap_column(at)];
    if (fresh > 200 && old > 80) return;
    snprintf(text, sizeof(text), "a print has %d of 255 when he has just made it, and %d when he comes round again after %.0f s", fresh, old, t / 1000 - 20);
    say("no trail", "a lap", text);
}
static void the_setting(void) {
    char text[160];
    float fall = 1, cover = 0;
    uint32_t epoch = 1799000000u;      // January
    while (epoch < 1799000000u + 30 * 86400 && !(fall <= 0 && cover >= 1)) vg_weather_at(epoch += 600, &fall, &cover);
    VgNow n = at_hour(12);
    n.epoch = epoch;
    vg_snow(-1, -1);
    vg_weather = 0;
    begin(&n, 64);
    vg_begin(3000);
    vg_weather = 1;
    vg_begin(15000);
    vg_snow_now(&cover, &fall);
    if (cover < 1) {
        snprintf(text, sizeof(text), "it has snowed today, and 12 s after the setting says so %.0f%% of it lie", 100 * cover);
        say("too late", "the setting", text);
    }
    vg_snow(.6f, 1);
    vg_begin(16000);
    vg_weather = 0;
    vg_begin(60000);
    vg_snow_now(&cover, &fall);
    if (fall > 0) say("tried for ever", "the setting", "it snows on after the setting was turned off, because somebody had tried how that looks");
    vg_snow(-1, -1);
}
static void the_lights(void) {
    char text[160];
    VgNow n = at_hour(21.5f);
    float was = 0, most = 0, fastest = 0, both = 0, before = 0, after = 0;
    vg_snow(-1, -1);
    vg_weather = 2;
    begin(&n, 64);
    for (int s = 0; s < 3000; s++) {   // from 21:30 on, and there are some at 22:00
        n.epoch++;
        n.hour += 1 / 3600.0f;
        vg_now(&n);
        world_run(1000);
        if (weather.aurora > 0) both = fmaxf(both, weather.fall);
        else if (most <= 0) before = fmaxf(before, weather.fall);
        else after = fmaxf(after, weather.fall);
        if (s) fastest = fmaxf(fastest, fabsf(weather.aurora - was));
        most = fmaxf(most, was = weather.aurora);
    }
    vg_weather = 0;
    if (both > 0 || before < 1 || after < 1 || most < .6f || fastest > .02f) {
        snprintf(text, sizeof(text), "%.2f of them at most, %.3f more in a second; it snows %.2f before, %.2f meanwhile and %.2f after", most, fastest, before, both, after);
        say("northern lights", "an evening", text);
    }
    int dark = 0, nights = 0;
    for (uint32_t night = 1796126400u; night < 1796126400u + 90 * 86400; night += 86400, nights++) {      // from noon on 1 December, all winter
        int spells = 0, lasts = 0;
        for (uint32_t s = night; s < night + 86400; s += 20) {
            if (vg_aurora_at(s) > 0) { lasts += 20; continue; }
            if (lasts && s - lasts > night + 1500 && (lasts < 680 || lasts > 1340)) { snprintf(text, sizeof(text), "a spell of %d s", lasts); say("northern lights", "a winter", text); }
            spells += lasts > 0;
            lasts = 0;
        }
        dark += !spells;
    }
    if (dark < nights / 10 || dark > nights / 2) { snprintf(text, sizeof(text), "%d of %d nights have none", dark, nights); say("northern lights", "a winter", text); }
}
static void the_first_flake(void) {
    char text[160];
    static Remembered before[MAX_REMEMBERED];
    const VgNow n = at_hour(13);
    int most = 0;
    vg_snow(-1, -1);
    vg_weather = 0;
    begin(&n, 64);
    for (float t = 0; t < 12000; t += FRAME) {
        if (t >= 3000) vg_weather = 2;
        vg_begin(t);
        memcpy(before, remembered, sizeof(before));
        prepared();
        int others = 0;
        for (int i = 0; i < MAX_REMEMBERED; i++) others += before[i].check != remembered[i].check;
        if (t > 2000 && others > most) most = others;
    }
    vg_weather = 0;
    if (most < vg_blocks / 3) return;
    snprintf(text, sizeof(text), "%d of %d blocks are worked out again in one picture", most, vg_blocks);
    say("all of it at once", "it begins", text);
}

// ---- He on the ice, and in the puddle

// So much of the ground right behind his feet is that, with no snow on it, 0 to 1: before them it is as orange as he is.
static float puddle_beneath(void) {
    int all = 0, puddle = 0;
    for (int k = 0; k < row_count; k++) {
        const Row* r = &rows[k];
        if (r->z > LANE_Z || r->z + r->size <= LANE_Z) continue;
        for (int i = 0; i < r->count; i++) {
            if (fabsf((r->first + i + .5f) * r->size - player.x) > 8) continue;
            const Block* b = &row_blocks[k][i];
            all++;
            puddle += block_kind(b) == K_PUDDLE && b->b > b->r + 40;
        }
    }
    return all ? (float)puddle / all : 0;
}
static void the_puddle(void) {
    static const int ACTS_THERE[] = {ACT_SLIP, ACT_SPLITS, ACT_CREEP, ACT_PUDDLE};         // on ice: the first time he comes to it, the second and the third. And without
    char where[60], text[160];
    const VgNow n = at_hour(13);
    const int town_was = vg_town;
    for (int town = 0; town < TOWN_AGES * 1000; town += 300) {
        for (int round = 0; round < 4; round++) {
            const int act = ACTS_THERE[round];
            int there = 0, dry = 0, picture = 0;
            vg_town = town;
            vg_snow(act != ACT_PUDDLE, 0);
            begin(&n, ICE_X - 120);
            for (int i = 0; i < round; i++) ice_crossed();
            for (float t = 0; t < 25000 && lap_x(player.x) < ICE_X + ICE_HALF + 8; t += FRAME) {
                vg_begin(t);
                if (picture++ % 3 || player.act != act) continue;
                const int up = act != ACT_PUDDLE ? UP_FROM[player.key - ACTS[ACT_SLIP].in] : 0;
                if (!(act == ACT_PUDDLE ? fabsf(lap_x(player.x) - PUDDLE_X) < 8 : ice_under() || (up && up <= UP_SEATED))) continue;
                prepared();
                there++;
                dry += puddle_beneath() < .5f;
            }
            snprintf(where, sizeof(where), "town %d", town);
            snprintf(text, sizeof(text), "%s: of %d pictures of him in it %d have none of it under him", vg_name(act), there, dry);
            if (there < 15 || dry) say("dry puddle", where, text);
        }
    }
    vg_town = town_was;
    vg_snow(1, 1);
}

// The board shuts the world and opens it again, and in between it has snowed or thawed: what is on the ground then is what the weather says.
static void closed_and_opened(void) {
    const VgNow n = at_hour(13);
    for (int age = 0; age < TOWN_AGES; age++) for (int snows = 0; snows < 2; snows++) {
        vg_town = age * 1000 + 600;
        vg_snow(!snows, !snows);
        begin(&n, PUDDLE_X - 40);
        for (float t = FRAME; t < 1500; t += FRAME) {
            vg_begin(t);
            prepared();
        }
        vg_fast(0);
        vg_snow(snows, snows);
        vg_fast(1);
        vg_begin(1600);
        prepared();
        draw(with);
        memset(remembered, 0, MAX_REMEMBERED * sizeof(Remembered));
        vg_begin(1600);                // the rows are given out anew
        prepared();
        draw(without);
        int differs = 0;
        for (int i = 0; i < glass.w * glass.h; i++) differs += with[i] != without[i];
        if (!differs) continue;
        char where[40], text[80];
        snprintf(where, sizeof(where), "%s while closed, %d", snows ? "snows" : "thaws", age);
        snprintf(text, sizeof(text), "%d pixels of the ground are what they were before", differs);
        say("the old ground", where, text);
    }
    vg_town = 0;
}

int main(int count, char** args) {
    if (count < 4 || !vg_glass(atoi(args[1]), atoi(args[2]), atoi(args[3]))) return 2;
    vg_wanders = 0;                    // two pictures are compared here, and so far it has wandered by the time of each
    uint16_t* const bg = malloc((size_t)glass.w * glass.h * 2);
    with = malloc((size_t)glass.w * glass.h * 2);
    without = malloc((size_t)glass.w * glass.h * 2);
    again = malloc((size_t)glass.w * glass.h * 2);
    if (!bg || !with || !without || !again || !vg_init(bg)) return 1;
    vg_snow(1, 1);
    the_lap();
    an_alert(10000, "he calls 10 s");
    an_alert(0, "nobody calls");
    the_seam();
    the_evening();
    his_prints();
    the_setting();
    the_lights();
    the_first_flake();
    the_puddle();
    closed_and_opened();
    if (!problems) printf("note\tsnow\t\tfine: clear of every letter, the same after a lap, white in the evening\n");
    return 0;
}
