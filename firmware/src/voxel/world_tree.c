// The great tree in his garden, on its hill behind all the land, and the town beside
// it. It is made of the work: the wood is as old as the town was when it was at its
// greatest, the leaves are as green as it is looked after. On his lap the hill swings
// once from one side of the glass to the other, and nothing on it passes anything.
//
// The tree is drawn small, a byte for each of its own pixels, a few clumps of leaves
// in every picture and into the one of two drawings that isn't shown; so it takes the
// same time whatever there is in it. The sites of the town are small drawings of their
// own (tools/voxel/town/skyline.py), and each is made anew five times a second.
#include "world_shapes.h"
#include "world_weather.h"
#include <string.h>

#define TREE_W 232
#define TREE_H 96
#define FOOT 14                        // so many rows below the foot of the trunk: the hill

// Kinds of colour, eight shades each, the darkest first.
enum { M_NONE, M_OAK, M_LIME, M_BARK, M_HILL, M_LAMP, M_PLANK, M_WARM, M_SNOW, M_STONE, M_SMOKE, N_MATERIALS };        // M_SMOKE: its shade is how much of the sky behind it it covers
#define PIXEL(m, shade) ((uint8_t)((m) * 8 + (shade)))
#define RED_LAMP PIXEL(M_NONE, 1)
#define TOWN_COLORS (N_MATERIALS * 8)  // and from there on the colours of the drawings of the town

typedef struct { float x, y, z, r; short id; } Clump;         // y up from the foot of the trunk, x to its right, z towards us: in its own pixels
#define MAX_CLUMPS 96
#define N_LIMBS 13

// What stands beside it, and what flies over all of it. Homes and work to its left, the others to its right.
enum { HUT, HOMES, WORK, LANDMARK, CHURCH, SITES, FLYER = SITES, N_THINGS };
#define THING_W 60
#define THING_H 66
typedef struct {
    uint8_t cells[THING_H][THING_W], from[THING_H], to[THING_H];
    float x, foot, keep;               // in this picture: its middle and its foot on the glass, and how much of its colours the air leaves. 0: it isn't there
    float ms;                          // drawn as it was then
} Thing;

static struct TreeMemory {
    uint8_t cells[2][TREE_H][TREE_W], depth[TREE_H][TREE_W];
    uint8_t from[2][TREE_H], to[2][TREE_H];
    Clump clumps[MAX_CLUMPS];
    Thing things[N_THINGS];
} *tree;

static float hours;                    // it is as large as after so many hours of work in all
struct TreeGrown tree_grown = {1, 1};
static float built_ms = -NEVER;        // when the drawing that is shown was begun
static int shown, step, n_clumps, high;        // step: how far the one that is being drawn is
static float height, crown, fork, thick;         // of the one being drawn
static int pixel;                      // of the glass, for one of its own
static uint16_t colors[256];
static float place_x;                  // its middle, on the glass
static int foot_y;                     // and the row the trunk stands on

// How old the wood is, 0 to 1 and on: every doubling of the hours is a step of
// the same size, so the first day shows and the third year does too.
static float age_of(float worked) { return log2f(1 + (worked > 0 ? worked : 0)) * .1f; }

static void grows(float k) { hours += (exp2f(3.3f + 1.25f * fmaxf(town.age, town_clamp(vg_town_most) * .001f)) - 1 - hours) * k; }
void tree_reset(void) { grows(1); built_ms = -NEVER; }
static int rounds;                     // so often the clocks have gone back by CLOCKS_BACK: what comes by over the town goes on being another one
void tree_younger(float by) {
    rounds += floor_int(by / CLOCKS_BACK + .5f);
    clock_back(&built_ms, by);
    if (tree) for (int i = 0; i < SITES; i++) clock_back(&tree->things[i].ms, by);
}
int tree_memory(int on) {
    if (on && !tree) tree = vg_alloc(sizeof(*tree), 0);
    else if (!on && tree) {
        vg_release(tree);
        tree = 0;
    }
    built_ms = -NEVER;
    return tree != 0;
}
void tree_tick(void) {
    town_tick();
    const float dt = TICK * .001f;
    grows(dt * .8f);
    tree_grown.age = clampf(age_of(hours) * 1.7f, 0, 1);       // the garden is all there after a month
    tree_grown.green = 1 - .35f * clampf((.30f - town.care) / .30f, 0, 1);        // the grass dries, and only when nobody has come for long
    // The ground is remembered: as its green changes it is worked out again, a few blocks here and there at a time.
    static float swept;
    static int left;
    if (!left && fabsf(swept - tree_grown.green - tree_grown.age - town.age - town.care) > .012f) {
        swept = tree_grown.green + tree_grown.age + town.age + town.care;
        left = MAX_REMEMBERED;
    }
    for (int i = 0; i < 8 && left && remembered; i++) remembered[--left * 773 % MAX_REMEMBERED].check ^= 1;
}

// ---- Drawing it small

static inline void dot(int x, int y, int z, uint8_t c) {       // y: up from the foot
    const int column = x + TREE_W / 2, row = high - 1 - FOOT - y;
    if ((unsigned)column >= TREE_W || (unsigned)row >= (unsigned)high) return;
    const int d = z + 128 < 1 ? 1 : z + 128 > 255 ? 255 : z + 128;
    if (tree->depth[row][column] > d) return;
    tree->depth[row][column] = d;
    tree->cells[!shown][row][column] = c;
}
static void leaves_draw(const Clump* k) {
    const float rx = k->r, ry = k->r * .74f;
    const int cx = floor_int(k->x + .5f), cy = floor_int(k->y - k->z * .10f + .5f), nx = (int)rx + 2, ny = (int)ry + 2;
    const int kind = k->id % 3 == 1 ? M_LIME : M_OAK;
    const float low = .16f * clampf((k->y - fork) / fmaxf(height - fork, 1), 0, 1) - .10f + .13f * clampf(k->z / fmaxf(crown, 1), -1, 1);
    const float wide = 1 / rx, tall = 1 / ry;
    for (int j = -ny; j <= ny; j++) {
        const float v = (j + .5f) * tall;
        for (int i = -nx; i <= nx; i++) {
            const float u = (i + .5f) * wide, d = u * u + v * v;
            if (d > 1.3f) continue;
            const uint32_t q = hash3(i >> 1, j >> 1, k->id);
            const float grain = (q & 255) * (1 / 255.0f) - .5f;
            if (d > 1 + .5f * grain) continue;
            const float light = .47f + low - .30f * u + .50f * v + .16f * ((q >> 16 & 255) * (1 / 255.0f) - .5f);
            int shade = (int)(light * 8);
            shade = shade < 0 ? 0 : shade > 7 ? 7 : shade;
            const int bulge = d < 1 ? (int)((1 - d) * rx * .7f) : 0;
            dot(cx + i, cy + j, (int)k->z + bulge, weather.cover > 0 && shade > 5 && (int)(q >> 24) < weather.cover * 256 ? PIXEL(M_SNOW, shade) : PIXEL(kind, shade));
        }
    }
}
// From one point to another, round: r0 thick there, r1 here.
static void wood(float x0, float y0, float z0, float x1, float y1, float z1, float r0, float r1) {
    y0 -= z0 * .10f;
    y1 -= z1 * .10f;
    const int n = 1 + (int)fmaxf(fabsf(x1 - x0), fabsf(y1 - y0));
    for (int i = 0; i <= n; i++) {
        const float u = i / (float)n, r = r0 + (r1 - r0) * u, bow = sine(u * .5f) * (y1 - y0) * .16f;
        const int x = floor_int(x0 + (x1 - x0) * u + .5f), y = floor_int(y0 + (y1 - y0) * u - bow + .5f), z = (int)(z0 + (z1 - z0) * u), w = (int)(r + .5f);
        for (int k = -w; k <= w; k++) dot(x, y + k, z, PIXEL(M_BARK, k > 0 ? 5 : k < 0 ? 1 : 3));
    }
}
static float trunk_half(float y) { return thick * (1 + 1.25f * expf(-y / fmaxf(height * .055f, 1))) * (1 - .45f * clampf(y / fmaxf(height, 1), 0, 1)); }
static void trunk_draw(void) {
    for (int y = -3; y < height * .82f; y++) {
        const float half = trunk_half(y < 0 ? 0 : y);
        const int w = (int)(half + .5f);
        for (int x = -w; x <= w; x++) {
            const float u = clampf(x / (half + .5f), -1, 1), round = 1 - u * u;
            const int groove = floor_int(u * 7);
            const float light = .52f - .42f * u + .30f * (rand01(groove, y >> 2, 91) - .5f);
            const int root = y < 3 && (hash3(groove, 0, 92) & 3) == 0;
            if (y < 0 && !root) continue;
            dot(x, y, (int)(half * round), PIXEL(M_BARK, clampf(light * 8, 0, 7)));
        }
    }
}
static float hill_half;
static void hill_draw(void) {
    const float half = hill_half = 108 + thick;
    for (int y = -FOOT; y < 1; y++) {
        const int w = (int)(half * sqrtf(clampf((1 - y) / (float)(FOOT + 1), 0, 1)));
        for (int x = -w; x <= w; x++) {
            const uint32_t q = hash3(x >> 1, y, 93);
            const int shade = 7 - (x > w / 2) - (y < 0 ? -y * 2 / 3 : 0) - (int)(q & 1);
            dot(x, y, -127, PIXEL(M_HILL, shade < 0 ? 0 : shade));
        }
    }
}

static void lamp_hangs(int x, int y, int z) {
    dot(x, y + 1, z, PIXEL(M_PLANK, 1));
    dot(x, y, z, PIXEL(M_LAMP, 7));
    dot(x, y - 1, z, PIXEL(M_LAMP, 6));
}
// By night a lamp lights the leaves around it.
#define REACH 5
static void lamp_shines(int x, int y) {
    const int column = x + TREE_W / 2, row = high - 1 - FOOT - y;
    for (int j = -REACH; j <= REACH; j++)
        for (int i = -REACH; i <= REACH; i++) {
            if ((unsigned)(column + i) >= TREE_W || (unsigned)(row + j) >= (unsigned)high) continue;
            const int far = i * i + j * j;
            uint8_t* c = &tree->cells[!shown][row + j][column + i];
            const int kind = *c >> 3, shade = *c & 7;
            if (far > REACH * REACH || !*c || kind == M_LAMP || kind == M_PLANK) continue;
            const int bright = (kind == M_WARM ? shade : shade / 2) + (REACH * REACH - far) * 4 / (REACH * REACH) - (kind != M_WARM);
            if (kind != M_WARM && far * 10 > REACH * REACH * (int)(5 + (hash3(x + i, y + j, 99) & 7))) continue;       // frayed
            *c = PIXEL(M_WARM, bright > 7 ? 7 : bright < 0 ? 0 : bright);
        }
}
static void lamps_draw(void) {
    // A lamp for every twenty-five hours, in the leaves and under them.
    const int lamps = (int)(hours / 25);
    for (int i = 0; i < lamps && i < 56 && n_clumps; i++) {
        const Clump* k = &tree->clumps[(i * 7 + 3) % n_clumps];
        const int x = floor_int(k->x + (rand01(i, 1, 94) - .5f) * k->r), y = floor_int(k->y - k->z * .10f - k->r * (i & 1 ? .8f : .2f)), z = (int)(k->z + k->r * .8f + 3);
        lamp_hangs(x, y, z);
        const int row = high - 1 - FOOT - y, column = x + TREE_W / 2;
        if (day.night > .3f && (unsigned)row < (unsigned)high && (unsigned)column < TREE_W && tree->cells[!shown][row][column] >> 3 == M_LAMP) lamp_shines(x, y);
    }
}

// ---- The town beside it
//
// His first hut at the trunk, and four sites with sky between them. In every century a
// building of that century goes up on each, one after the other: scaffold and crane,
// then rows of it, from below, and small ones who hop on top. If nobody works here for
// a while they are gone, the lights go out one by one and ivy comes up the walls; after
// that it goes the way it came, backwards.

static const TownArt* far_art(int thing, int age, int which) { return &TOWN_ART[town_art(thing, age) - TOWN_PROP + which % TOWN_THINGS[thing][age].many]; }
static int age_now(void) { return (int)clampf(town.age, 0, TOWN_AGES - 1); }
static int age_after(int age) { return age + 1 < TOWN_AGES ? age + 1 : age; }
// What stands on a site in that age. On a round glass there is less room beside the tree than two of them need, and it is
// the church that is always seen whole: from 1750 on the landmark is outside it.
static int kind_of(int site, int age) { return layout.round && age && site >= LANDMARK ? LANDMARK + CHURCH - site : site; }
static const TownArt* stands_there(int site, int age) { return far_art(TOWN_SKY, age, kind_of(site, age)); }
static inline void put(Thing* t, int x, int y, uint8_t c) {        // x from its middle, y up from its foot
    const int column = x + THING_W / 2, row = THING_H - 1 - y;
    if ((unsigned)column < THING_W && (unsigned)row < THING_H) t->cells[row][column] = c;
}
static void put_art(Thing* t, const TownArt* a, int x, int y, int left) {
    const Art its = art_of_town(a);
    for (Reading q = reading(&its); next_run(&q);)
        for (int i = q.run.from; i < q.run.to; i++) put(t, x + (left ? a->w / 2 - i : i - a->w / 2), y + a->h - 1 - q.run.row, TOWN_COLORS + q.run.color);
}
static void row_ends(const uint8_t* row, int wide, uint8_t* from, uint8_t* to) {
    int a = 0, b = wide;
    while (a < b && !row[a]) a++;
    while (b > a && !row[b - 1]) b--;
    *from = a;
    *to = b;
}
static void thing_done(Thing* t) {
    for (int y = 0; y < THING_H; y++) row_ends(t->cells[y], THING_W, &t->from[y], &t->to[y]);
}
// Each is drawn again this often, one after the other. What one sees follows from the time alone, not from how many pictures there were.
#define SITE_MS 200.0f                 // goes into CLOCKS_BACK
static float site_moment(int site) {
    const float turn = SITE_MS / SITES * site;
    return floorf((pic.ms - turn) / SITE_MS) * SITE_MS + turn;
}
static void site_draw(int site, float ms) {
    // Whose turn it is from one age to the next: the landmark first, then the homes, then the work. The church is the first
    // there is of 1750 and stays; it is the last to turn into light.
    static const int8_t TURN[TOWN_AGES - 1][SITES] = {{-1, 2, 3, 1, 0}, {-1, 1, 2, 0, -1}, {-1, 1, 2, 0, -1}, {-1, 1, 2, 0, -1}, {-1, 1, 2, 0, 3}};
    const float wild = 1 - town.care;
    const int now = age_now(), next = age_after(now);
    int age = now;
    float p = 0, built = 1;
    if (next > now) {
        const int turn = TURN[now][kind_of(site, next)];
        const float each = .9f / (TURN[now][CHURCH] < 0 ? 3 : 4), from = .01f + turn * each;
        if (turn >= 0) age = town_site(from, from + 1.2f * each, &p);
    }
    if (p > 0 && p < .3f) built = 1 - p / .3f * .98f;          // what is there comes down first
    else if (p > 0) built = .02f + (p - .3f) / .7f * .97f, age = next;

    Thing* const t = &tree->things[site];
    const TownArt* a = stands_there(site, age);
    const int8_t (*mark)[2] = TOWN_MARKS[a->marks];
    const int written = mark[MARK_LIGHT][0] != NO_MARK, works = built < 1 && !written && wild <= .45f;        // written: it is made of light, and nobody needs a scaffold for that
    const int rows = (int)(a->h * built + .5f), middle = a->w / 2, ivy = (int)(wild * 185), lit = (int)((1 - wild) * night_town() * 235);
    memset(t->cells, 0, sizeof(t->cells));
    // Behind it: the crane, on the ground until the walls are as high as it is, and the smoke
    if (works) {
        const TownArt* crane = far_art(TOWN_SKY_CRANE, age, 0);
        put_art(t, crane, middle / 2, rows + 5 > crane->h ? rows + 5 - crane->h : 0, (int)(turns_at(ms, 8000) * 2 + site) & 1);
    }
    const int8_t* smoke = mark[mark[MARK_SMOKE][0] != NO_MARK ? MARK_SMOKE : MARK_STEAM];
    if (built >= 1 && smoke[0] != NO_MARK && wild < .5f)
        for (int i = 0; i < 6; i++) {
            float u = turns_at(ms, 6250) + i / 6.0f + site * .37f;
            u -= floor_int(u);
            const int size = (int)(u * (age == AGE_19TH ? 4 : 2.9f)), x = smoke[0] - middle + (int)(u * 9), y = a->h - smoke[1] + (int)(u * 11);
            for (int k = 0; k <= size; k++) for (int j = 0; j <= size; j++)
                if (size < 2 || (k && k < size) || (j && j < size)) put(t, x + k, y + j, PIXEL(M_SMOKE, (int)((1 - u) * 7.9f)));
        }
    const Art its = art_of_town(a);
    const float snow = weather.cover * 1.32f - .15f;
    uint8_t above[256];                // the last row there was something in, for every column: what has nothing over it is a roof, and white
    memset(above, 254, a->w);
    for (Reading q = reading(&its); next_run(&q);) {
        const Run* r = &q.run;
        const int y = a->h - 1 - r->row, glows = TOWN_GLOW[a->color0 + r->color];
        if (y >= rows) continue;
        for (int i = r->from; i < r->to; i++) {
            const int x = i - middle, roof = !glows && above[i] != (uint8_t)(r->row - 1);
            const uint32_t g = hash3(x + site * 31, y, 125);
            uint8_t c = TOWN_COLORS + r->color;
            above[i] = r->row;
            if (wild > .55f && y > a->h * (1.5f - wild) && (g & 7) < 3) continue;       // holes
            if (glows == GLOW_ALWAYS) {                    // nothing grows on light: it fails, here and there
                if ((int)(g >> 8 & 255) >= lit + 20) continue;
            } else if (roof && (g >> 12 & 255) < snow * 256) c = PIXEL(M_SNOW, 3);
            else if (ivy && (int)(g >> 24) < ivy * (1.15f - y / (float)a->h)) c = PIXEL(M_OAK, 2 + (g >> 5 & 3));
            else if (glows && ((int)(g >> 8 & 255) >= lit || (g >> 16 & 3) == 0)) c = PIXEL(M_STONE, 1);        // nobody is in
            put(t, x, y, c);
        }
    }
    if (written && built < 1) for (int x = -middle; x < a->w - middle; x++) put(t, x, rows, PIXEL(M_LAMP, 7));       // the line that is being written
    if (works) {                       // poles, boards, and who works there
        for (int y = 0; y < rows + 4 && y < a->h + 2; y++)
            for (int x = -middle; x <= middle; x++)
                if (x == -middle || x == middle || y % 5 == 4) put(t, x, y, PIXEL(M_PLANK, y % 5 == 4 ? 6 : 3));
        for (int i = 0; i < 3; i++) {
            const int hop = ((int)(ms / 260) + i * 3) % 4 == 0;
            put_art(t, far_art(TOWN_SKY_CREW, age, hop), (i - 1) * 4 + (int)(1.6f * sine(turns_at(ms, 3700) + i * .4f)), (i == 1 ? 0 : rows) + hop, i & 1);
        }
    }
    const int8_t* red = mark[MARK_BLINK];
    if (built >= 1 && red[0] != NO_MARK && wild < .6f && (int)(turns_at(ms, 1800) * 2) & 1) put(t, red[0] - middle, a->h - 1 - red[1], RED_LAMP);
    thing_done(t);
    t->ms = ms;
}
// Where they stand: beside the crown, and the next beside that one, with the same sky between them, and less of it where both
// would not be on the glass when the tree is furthest to the other side.
static float site_room(int site, int age) { return fmaxf(stands_there(site, age)->w, stands_there(site, age_after(age))->w); }
static float swing(void) { return (glass.right - glass.left) * (layout.round ? .25f : .20f); }
static float by_water;                 // 1: the land before the town is flat, or it is the sea. 0: hills are, and hide where it stands
static void sites_place(void) {
    const int now = age_now();
    const float most = ((glass.right - glass.left) * (layout.round ? .40f : .50f) + swing()) / pixel - crown;
    const float turns = clampf((town.age - now - .97f) / .03f, 0, 1);         // nothing is being built any more: they make room for the next age
    float at[SITES], room[SITES];
    for (int i = HOMES; i < SITES; i++) room[i] = site_room(i, now) + (site_room(i, age_after(now)) - site_room(i, now)) * turns;
    for (int side = -1; side < 2; side += 2) {
        const int near = side < 0 ? WORK : LANDMARK, far = side < 0 ? HOMES : CHURCH;
        const float gap = clampf((most - room[near] - room[far]) * .5f - 2, 5, 14);
        at[near] = side * (crown + gap + room[near] * .5f);
        at[far] = at[near] + side * (room[near] * .5f + gap + room[far] * .5f);
    }
    at[HUT] = -(thick * 2.3f + 9);
    for (int i = 0; i < SITES; i++) {
        Thing* t = &tree->things[i];
        const float slope = 1 - (FOOT + 1) * (at[i] / hill_half) * (at[i] / hill_half);
        t->x = place_x + at[i] * pixel;
        // Before the sea one sees what it stands on: there the outer ones go down with the hill, by their outer end.
        const float end = i == HUT ? 0 : (fabsf(at[i]) + .5f * room[i]) / hill_half, stands = fmaxf(slope - .5f, -3);
        t->foot = foot_y - (stands + (fminf(fmaxf(1 - (FOOT + 1) * end * end, 1 - FOOT), stands) - stands) * by_water) * pixel;
        t->keep = 1 - (i == HUT ? 0 : i == HOMES || i == CHURCH ? .22f : .12f) * (.4f + .6f * day.night);         // the outer two are a little further into the air
    }
}

// What flies over it, one at a time. Each time it comes from another side, and higher or lower. Now and
// then it doesn't. All of that is settled before it sets out: so what is in the air at dusk flies on, and nothing is
// suddenly there. The geese sleep while there are stars: before the moon they would look like dirt on it.
static struct { int n, left, there; float up; } flyer;     // n: the crossing it is. Below 0: nobody has seen it yet
static float aside;                    // so far it has gone out of the picture with the coast, in pixels (on_the_land)
static float flies_at;                 // in pixels to his right. NEVER: nothing does
int flyers_side(void) { return fabsf(flies_at) > (glass.right - glass.left) * .5f || day.night > .8f ? 0 : flies_at < 0 ? -1 : 1; }
static void flyer_place(void) {
    Thing* const t = &tree->things[FLYER];
    float u = pic.ms * (4 / CLOCKS_BACK) + .23f;
    const int n = floor_int(u) + rounds * 4;
    u -= floor_int(u);
    if (flyer.n != n) {
        const uint32_t q = hash3(n, 1, vg_seed + 240);
        const TownArt* it = far_art(TOWN_SKY_FLYER, age_now(), n & 1);          // the first is the geese
        flyer.n = n;
        flyer.left = q & 1;
        flyer.there = town.care > .5f && (q >> 1 & 3) < 3 && !(day.night > .05f && it == far_art(TOWN_SKY_FLYER, age_now(), 0));
        flyer.up = fminf((high - FOOT) * (.37f + .10f * (q >> 12 & 255) / 255.0f), high - FOOT - 3 - it->h);
        memset(t->cells, 0, sizeof(t->cells));
        put_art(t, it, 0, 0, flyer.left);
        thing_done(t);
    }
    t->keep = flyer.there;
    t->x = CENTER + (flyer.left ? .5f - u : u - .5f) * (glass.right - glass.left + 20 * pixel) + aside;
    t->foot = foot_y - (flyer.up + 1.5f * sine(u * 5)) * pixel;
    flies_at = flyer.there ? t->x - screen_x(pic.x, pic.zoom) : NEVER;
}

// ---- Its shape, out of its age

static void clump_add(float x, float y, float z, float r) {
    if (r < 1 || n_clumps == MAX_CLUMPS) return;
    y = fminf(y, height * (1 - .30f * (x * x + z * z) / fmaxf(crown * crown, 1)) - r * .76f);       // a dome
    tree->clumps[n_clumps] = (Clump){x, y, z, r, n_clumps};
    n_clumps++;
}
static void limb(int i, float age, int draw) {
    const float born = i < 3 ? 0 : (i - 2) * .075f, up = i / (float)(N_LIMBS - 1), u = clampf((age - born) / .20f, 0, 1);
    if (u <= 0) return;
    const float a = i * .381966f - .03f, y0 = fork * (.80f + .3f * rand01(i, 1, 96)) + (height - fork) * .42f * up;
    const float far = crown * (1 - .62f * up) * (.72f + .28f * rand01(i, 2, 96)) * (.35f + .65f * u);
    const float x = far * sine(a + .25f), z = far * sine(a), y = y0 + (height - fork) * (.16f + .34f * up);
    const float r = (height * .13f + crown * .05f) * (.45f + .55f * u) * (1 - .15f * up);
    if (draw) {
        wood(0, y0, 0, x, y, z, thick * .42f, .3f);
        return;
    }
    clump_add(x, y, z, r);
    clump_add(x * .62f, y + r * .35f, z * .62f, r * .92f);
    if (u < .5f) return;
    const float side = (u - .5f) * 2;
    for (int k = -1; k <= 1; k += 2) {
        const float b = a + k * (.075f + .03f * rand01(i, k + 4, 96)), f = far * (.86f + .14f * rand01(i, k + 6, 96));
        clump_add(f * sine(b + .25f), y + r * (.30f * rand01(i, k + 8, 96) - .25f), f * sine(b), r * .74f * side);
    }
    if (age > .55f) clump_add(x * 1.12f, y - r * .55f, z * 1.12f, r * .62f * clampf((age - .55f) * 4, 0, 1));
}
static void shape(void) {
    const float age = age_of(hours), grown = clampf(age, .06f, 1.02f);
    height = (high - FOOT - 4) * fminf(.09f + .91f * grown, 1);
    crown = height * (.44f + .96f * grown * grown);
    const float most = (glass.right - glass.left) * (layout.round ? .42f : .40f) / pixel;
    if (crown > most) crown = most;
    crown = fminf(crown, height * (layout.round ? .64f : .74f));        // room for a town beside it
    fork = height * (.34f + .08f * grown);
    thick = height * (.030f + .075f * grown * grown);
    n_clumps = 0;
    for (int i = 0; i < N_LIMBS; i++) limb(i, grown, 0);
    const float top = height * .15f + 1;                  // and its head
    clump_add(0, height - top * .9f, 0, top * 1.15f);
    clump_add(-top * .9f, height - top * 1.5f, top * .4f, top);
    clump_add(top * .9f, height - top * 1.6f, -top * .4f, top);
    clump_add(0, height - top * 2.3f, top, top * 1.2f);
}

// air: how much of it by day there is before it, more than at any other hour.
static void color(int at, float r, float g, float b, float glow, float by_day) {
    const float more = by_day * day.clear, air = (.20f + more) * pic.sky, k = 1 - (.13f + more) * pic.sky;
    if (glow > 0) colors[at] = rgb565(r * glow + (1 - glow) * r * day.tint[0] * .8f, g * glow + (1 - glow) * g * day.tint[1] * .8f, b * glow + (1 - glow) * b * day.tint[2] * .8f);
    else colors[at] = rgb565(r * k * day.tint[0] + day.fog[0] * air, g * k * day.tint[1] + day.fog[1] * air, b * k * day.tint[2] + day.fog[2] * air);
    if (!colors[at]) colors[at] = 0x2000;
}
static void colors_now(void) {
    static const uint8_t from_to[N_MATERIALS][2][3] = {
        [M_OAK] = {{34, 73, 47}, {148, 193, 85}}, [M_LIME] = {{52, 89, 45}, {188, 213, 99}},
        [M_BARK] = {{66, 46, 36}, {160, 116, 78}}, [M_HILL] = {{44, 84, 48}, {128, 176, 80}},
        [M_LAMP] = {{216, 116, 44}, {255, 240, 184}}, [M_PLANK] = {{82, 54, 36}, {200, 150, 96}}, [M_WARM] = {{74, 58, 40}, {244, 190, 92}},
        [M_SNOW] = {{150, 160, 180}, {244, 248, 255}}, [M_STONE] = {{74, 80, 96}, {222, 220, 212}},
        [M_SMOKE] = {{206, 212, 220}, {206, 212, 220}}};
    for (int i = 0; i < 8; i++) {      // the hill comes out of the haze the far land ends in
        const float u = (i + 1) * .125f, haze = (1 - u) * .62f * pic.sky;
        const float lies = clampf(weather.cover * 1.32f - .15f, 0, 1), v = u + (.55f + .45f * u - u) * lies;       // snow has less shade in it than grass
        colors[PIXEL(M_HILL, i)] = rgb565((118 + 96 * lies) * v * day.tint[0] + day.fog[0] * haze, (168 + 54 * lies) * v * day.tint[1] + day.fog[1] * haze, (78 + 156 * lies) * v * day.tint[2] + day.fog[2] * haze) | 0x2000;
    }
    for (int m = 1; m < N_MATERIALS; m++)
        if (m != M_HILL) for (int i = 0; i < 8; i++) {
            const float u = i * (1 / 7.0f), warm = u * (1 - u) * 22;      // the middle ones are a little richer
            const uint8_t* a = from_to[m][0];
            const uint8_t* b = from_to[m][1];
            const float glow = m == M_LAMP ? 1 : m == M_WARM ? .85f : 0;
            const float air = m == M_OAK || m == M_LIME || m == M_BARK ? .14f : m == M_SMOKE ? 0 : .22f;
            color(PIXEL(m, i), a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u + (m <= M_LIME ? warm : 0), a[2] + (b[2] - a[2]) * u - warm, glow, air);
        }
    color(RED_LAMP, 255, 62, 44, 1, 0);
    // The town is a little more of one colour than it is drawn, but for its lights. By day a window is glass.
    static const uint8_t PANE[3] = {112, 140, 162}, DUST[3] = {150, 145, 140};
    const int first = far_art(TOWN_SKY, 0, 0)->color0;
    for (int i = 0; i < TOWN_SKY_COLORS; i++) {
        const int glows = TOWN_GLOW[first + i];
        const float n = glows == GLOW_ALWAYS ? 1 : glows ? day.night : 0, glass = glows ? 1 - n : 0, dust = (.06f + .10f * day.night) * (1 - n);
        float rgb[3];
        for (int k = 0; k < 3; k++) {
            rgb[k] = TOWN_RGB[first + i][k] + (PANE[k] - TOWN_RGB[first + i][k]) * glass;
            rgb[k] += (DUST[k] - rgb[k]) * dust;
        }
        color(TOWN_COLORS + i, rgb[0], rgb[1], rgb[2], n * (1 - .45f * day.clear), .04f);
    }
}

// ---- A little of it in every picture

#define CLUMPS_AT_ONCE 14
enum { STEP_BEGIN, STEP_WOOD, STEP_LAMPS = 100, STEP_DONE };
static void draw_step(void) {
    if (step == STEP_BEGIN) {
        shape();
        memset(tree->cells[!shown], 0, sizeof(tree->cells[0]));
        memset(tree->depth, 0, sizeof(tree->depth));
        hill_draw();
        step = STEP_WOOD;
    } else if (step == STEP_WOOD) {
        trunk_draw();
        for (int i = 0; i < N_LIMBS; i++) limb(i, clampf(age_of(hours), .06f, 1.02f), 1);
        step++;
    } else if (step < STEP_LAMPS) {
        int i = (step - STEP_WOOD - 1) * CLUMPS_AT_ONCE;
        const int end = i + CLUMPS_AT_ONCE;
        for (; i < end && i < n_clumps; i++) leaves_draw(&tree->clumps[i]);
        step = i >= n_clumps ? STEP_LAMPS : step + 1;
    } else if (step == STEP_LAMPS) {
        lamps_draw();
        for (int y = 0; y < high; y++) row_ends(tree->cells[!shown][y], TREE_W, &tree->from[!shown][y], &tree->to[!shown][y]);
        step = STEP_DONE;
    }
}

// It stands on his land. Where that ends at the water it stays on this side of it: out at
// sea it goes out of the picture with the coast, and comes into it again with the next.
// When nobody sees a coast any more it goes to its place as fast as the land there goes by.
static float on_the_land(float x) {
    static float cam, ms;
    const float far = FAR_Z - 24, half = TREE_W / 2 * pixel, goes = fminf(fabsf(pic.cam_x - cam), 4) * glass.focal / far;
    float to = 0;
    if (beside.on && stage_count == 1 && (stages[0].place == PLACE_SEA || stages[NEIGHBOUR].place == PLACE_SEA)) {
        const float coast = screen_x(beside_line(far - LANE_Z), glass.focal / far);
        to = (stages[0].place == PLACE_SEA) == beside.right ? fmaxf(coast + half - x, 0) : fminf(coast - half - x, 0);
    }
    const int drawn = pic.ms >= ms && pic.ms - ms < 200;       // if it wasn't in the last picture it stands there
    const float wet = stage_top()->place == PLACE_SEA || (beside.on && fabsf(beside_line(0) - pic.cam_x) < 280);
    aside = drawn ? toward(aside, to, 1.25f * goes) : to;
    by_water = drawn ? toward(by_water, wet, (pic.ms - ms) / 1500) : wet;
    cam = pic.cam_x;
    ms = pic.ms;
    return x + aside;
}
// Where it stands: not quite in the middle, or it would be behind him all day.
// Under the clock with a little air.
void tree_draw(void) {
    int i = stage_count - 1;
    while (i >= 0 && !PLACES[stages[i].place].tree) i--;
    flies_at = NEVER;
    if (!tree || i < 0) return;
    pixel = layout.pixels[0] >= 5 ? TREE_PIXEL : 2;
    const float ceiling = on_picture_y(layout.clock.y) + (layout.round ? 16 : 12), stands = glass.horizon_home - 1.6f * layout.pixels[0];
    high = (int)((stands - ceiling) / pixel) + FOOT;
    if (high > TREE_H) high = TREE_H;
    if (high < 24) return;
    if (pic.ms - built_ms > 700 || pic.ms < built_ms) {        // nobody has seen it yet
        flyer.n = -1;
        for (int i = 0; i < SITES; i++) site_draw(i, site_moment(i));
        step = STEP_BEGIN;
        while (step != STEP_DONE) draw_step();
        shown = !shown;
        step = STEP_BEGIN;
        built_ms = pic.ms;
    } else {
        for (int i = 0; i < SITES; i++) if (site_moment(i) != tree->things[i].ms) site_draw(i, site_moment(i));
        draw_step();
        if (step == STEP_DONE) {
            shown = !shown;
            step = STEP_BEGIN;
            built_ms = pic.ms;
        }
    }
    colors_now();
    // It stands on the horizon of every place under the open sky, higher or lower. Where he goes from one to the next it stays.
    if (voyage_sails() && !stage_of(PLACE_HOME)) return;
    float up = PLACES[stages[i].place].tree * .01f;
    if (i && PLACES[stages[i - 1].place].tree) {
        const float from = PLACES[stages[i - 1].place].tree * .01f;
        up = from + (up - from) * ease((pic.ms - stages[i].t0) * (1 / 1200.0f));
    }
    up *= stage_standing(i, pic.cam_x, FAR_Z);
    if (i && !PLACES[stages[i - 1].place].tree) up *= clampf(stage_grown(i, stages[i].x, FAR_Z - 60), 0, 1);
    if (change.on) up *= clampf(change_risen(pic.cam_x, FAR_Z - 120), 0, 1) * change_stands(40);
    if (up <= .01f) return;
    place_x = CENTER + swing() * sine(lap_x(pic.x) / HOME_LAP + .10f);
    place_x = fminf(place_x, glass.left + TREE_W / 2 * pixel);          // coming home nobody sees where it ends
    place_x = on_the_land(place_x);
    foot_y = (int)(pic.horizon - 1.6f * layout.pixels[0] + (1 - up) * high * pixel);
    sites_place();
    flyer_place();
    const int top = foot_y - (high - FOOT) * pixel;
    shape_special(SHAPE_TREE, top, top + high * pixel, 0);
}
// So much of an ink, of 32, from a to b, and nothing beside the glass.
static inline void ink_run(uint16_t* line, int a, int b, int left, int right, uint16_t ink, int all) {
    if (a < left) a = left;
    if (b > right) b = right;
    if (all >= 32) {
        if (b > a) fill_pixels(line + a, b - a, ink);
    } else if (all > 0) for (; a < b; a++) line[a] = mix565(line[a], ink, all);
}
// The town in this row.
static void IRAM_ATTR things_row(int y, uint16_t* line, int left, int right) {
    const int night = day.night > .3f, first_ink = far_art(TOWN_SKY, 0, 0)->color0 - TOWN_COLORS;
    float rgb[3];
    sky_at((float)y, rgb);             // the air before it is of this colour. Never see-through, or one sees the stars through a house
    const uint16_t sky = rgb565(rgb[0], rgb[1], rgb[2]);
    for (const Thing* t = tree->things; t < tree->things + N_THINGS; t++) {
        const int down = y - floor_int(t->foot) + THING_H * pixel, row = down / pixel, keep = (int)(t->keep * 32), x0 = floor_int(t->x) - THING_W / 2 * pixel;
        if (keep <= 0 || down < 0 || row >= THING_H) continue;
        const uint8_t* cells = t->cells[row];
        for (int i = t->from[row], end = t->to[row]; i < end;) {
            const uint8_t c = cells[i];
            const int first = i;
            while (++i < end && cells[i] == c) {}
            if (!c) continue;
            const int smoke = c >> 3 == M_SMOKE, glows = c >= TOWN_COLORS ? TOWN_GLOW[first_ink + c] : 0;
            const int light = glows == GLOW_ALWAYS || (glows && night);        // it carries through the air
            const uint16_t ink = light || smoke ? colors[c] : mix565(sky, colors[c], keep);
            ink_run(line, x0 + first * pixel, x0 + i * pixel, left, right, ink, smoke ? (2 + 2 * (c & 7)) * keep >> 5 : 32);
        }
    }
}
void IRAM_ATTR tree_row(int y, uint16_t* line) {
    const int row = (y - (foot_y - (high - FOOT) * pixel)) / pixel;
    if (row < 0 || row >= high) return;
    const uint8_t* cells = tree->cells[shown][row];
    const int left = CENTER - half_width(y), right = CENTER + half_width(y), x0 = (int)place_x - TREE_W / 2 * pixel, end = tree->to[shown][row];
    const int dark = (int)(32 * (1 - haze(y)));
    for (int hill = 1; hill >= 0; hill--) {                    // the hill, the town on it, and then the tree before the town
        for (int i = tree->from[shown][row]; i < end;) {
            const uint8_t c = cells[i];
            const int first = i;
            while (++i < end && cells[i] == c) {}
            if (!c || (c >> 3 == M_HILL) != hill) continue;
            ink_run(line, x0 + first * pixel, x0 + i * pixel, left, right, dark > 0 && c >> 3 != M_LAMP ? mix565(colors[c], 0, dark) : colors[c], 32);
        }
        if (hill) things_row(y, line, left, right);
    }
}
