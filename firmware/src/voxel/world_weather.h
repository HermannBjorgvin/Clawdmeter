#pragma once
#include "world_internal.h"

// The weather over his home (world_weather.c): what comes down, and what lies.
// Everything that is drawn of it follows from `fall` and `cover`, and all of it
// is gone while both are 0.
extern struct Weather {
    float fall;                        // 0 to 1, how much is coming down
    float cover;                       // 0 to 1, how much lies on the land
    float air;                         // 1: flakes may be seen, 0: he is away, or somebody is needed, as long as it says so
    int ice;                           // the puddle on his path is frozen (world_ice.c). The pond is too deep for that
    int line;                          // cover as snow_on() counts it. 0: nothing lies
    float tint[3];                     // the light of the hour as snow takes it, instead of day.tint
    float since_ms;                    // since then his trees have been in bloom, or haven't
    float lamps;                       // how many of the coloured lamps at his house are lit, 1: all
    float advent;                      // how much there is of the tree in his garden and the wreath
    float aurora;                      // and of the northern lights
    uint8_t* trodden;                  // every 4 cells of his path: how much he has walked there. 0: no memory for it
    uint8_t climbed[N_HOUSES][HOUSE_AT / 4];   // and of the ways up to the doors, from his lane on
} weather;
static inline int weather_dry(void) { return weather.fall <= 0 && weather.cover < .05f; }

void weather_memory(int have);
void weather_reset(void);              // from the beginning
void weather_opened(void);             // nobody has been looking: it is as it is, without the way there
void weather_tick(float t, unsigned n);        // n: which tick it is
void weather_younger(float by);
int weather_word(void);                // the spinner's while it changes, -1: any

// ---- What lies

// The turn of a block of his home: 1 is white first, 254 last, 0 never.
// Fields far away first, in patches, his path at the end.
int snow_order(float x, float z, int ix, int iz, const Look* k);
int snow_there(int place, float z, int ix, int iz);      // the same away from home (Place.snows)
// Between nothing and all of it a block takes as long as three turns.
#define SNOW_TURN 85
#define SNOW_ALL (254 * SNOW_TURN + 256)
// How white, of 256.
static inline int snow_lies(int order) {
    const int v = weather.line - order * SNOW_TURN;
    return !order || v <= 0 ? 0 : v > 256 ? 256 : v;
}
float snow_at(float x, float z);       // 0 to 1, on the block that is there
static inline int snow_mix(int from, int to, int k) { return from + ((to - from) * k >> 8); }
// Which column of his lap that is. Whatever chance has to say about a block of
// his home asks with this: ix itself starts again further on now and then
// (player_shift), and everything would look different in a single picture.
static inline int lap_column(int ix) { return wrap_int(ix, HOME_LAP / 4); }
// Before the light of the hour. The front turns blue with the top, or a white
// meadow is a maze of green lines.
void pond_freezes(Block* b, int k, int ix, int iz);
static inline int on_lane(int kind, int k) { return kind == K_LANE ? k * 7 >> 4 : k; }         // one still sees what it is laid with
static inline void snow_on(Block* b, int k, float z, int ix, int iz) {        // k: of snow_lies
    if (b->h < -1) {
        pond_freezes(b, k, ix, iz);
        return;
    }
    const int kind = block_kind(b), bank = kind == K_BANK;
    k = on_lane(kind, k);
    const int grain = (hash3(lap_column(ix), iz, 3) & 0xffff) * 14 >> 16, path = z >= -8 && z < 8, before = z < -8;
    b->r = snow_mix(b->r, (path ? 208 : 228) + grain, k);
    b->g = snow_mix(b->g, (path ? 215 : 233) + grain, k);
    b->b = snow_mix(b->b, (path ? 232 : 244) + grain / 2, k);
    if (kind == K_DECK) return;        // planks
    if (z >= 8 && b->h < 3) b->h += k * (1 / 256.0f);  // so his path runs in a shallow trench
    if (bank) b->h += k * (1 / 256.0f);
    b->side = snow_mix(b->side >> 11, (path ? 138 : before ? 168 : 150) >> 3, k) << 11 | snow_mix(b->side >> 5 & 63, (path ? 152 : before ? 178 : 166) >> 2, k) << 5 |
              snow_mix(b->side & 31, (path ? 186 : before ? 204 : 198) >> 3, k);
}

// The puddle: ice as thin as glass, streaked, and in front of him it mirrors
// him. x: from the middle of him. How much it shines in the moonlight, of 256.
static inline int ice_on(Block* b, float x, float z, int ix, int iz) {
    ix = lap_column(ix);
    const int streak = ((ix + 2 * iz) % 5 + 5) % 5, up = streak == 1 ? 60 : streak == 2 ? 26 : (int)(rand01(ix, iz, 74) * 10);
    int c[3] = {132 + up, 184 + up * 3 / 4, 220 + up / 2};
    const float beside = fabsf(x);
    if (z < 0 && beside < 12) {        // his body is 16 wide
        const int m = (int)(110 * fminf((12 - beside) * .25f, 1));
        c[0] = snow_mix(c[0], 222, m);
        c[1] = snow_mix(c[1], 115, m);
        c[2] = snow_mix(c[2], 86, m);
    }
    b->r = (uint8_t)c[0];
    b->g = (uint8_t)c[1];
    b->b = (uint8_t)c[2];
    return 44 + up * 2;
}

// ---- He on it (world_ice.c)

void ice_new(void);                    // he doesn't know it yet
int puddle_lies(float lx, float z);    // is this block of his lap under it, frozen or not?
void ice_tick(int opens);
int ice_here(float x);
int ice_under(void);
int ice_ahead(void);
void ice_crossed(void);
int ice_lets_go(void);

// ---- And on the props

extern const uint8_t SNOW_ON_PROP[];   // 0: none stays on it, 1: on what is open to the sky, above that also on so many rows of its roof or its crown
// 0 to 1, on this open top.
static inline float snow_cap(const Run* r) {
    return weather.cover >= 1 ? 1 : clampf((weather.cover * 1.32f - .15f - rand01(r->from, r->row, 77)) * 50, 0, 1);
}
static inline int snow_stays(int id, const Run* r) { return id < PROP_OAKW || id > PROP_MAPLEW || PROP_RGB[r->color][1] == 132; }       // not on a steep limb: only where the drawing has SNOWY
int snow_roof(int id, const Run* r);   // 1: this piece of it is white, 2: a little darker
extern const uint8_t SNOW_WHERE_LIT[]; // and of a green thing what is lit from above: at least so green. 0: none
// Light on snow: of the hour, and only a third of what lamps add. A lit roof would outshine the numbers.
static inline float snow_light(const Prop* p, int i) { return weather.tint[i] + .35f * (p->tint[i] - day.tint[i]); }

// ---- What comes down

void weather_prepare(void);            // before the two cores draw
void trail_draw(int k);                // his prints on row k
void flakes_before(int k);             // those between row k and the one behind it

// ---- What gives way to snow

int weather_petal(float age);          // seconds since it began to fall. 0: none did, it was winter
int weather_butterfly(int i, float* x, float cx);      // of those in the meadow. 0: it isn't there
int weather_his_butterfly(float from_middle);          // 1: his is a large flake
int pond_frozen(float x, float z);     // there is ice there

// ---- Winter: what becomes of everything that stands there (world_winter.c)

#define NO_PROP 255
extern const uint8_t WINTER_BARE[];    // the same tree without its leaves, 0: it isn't one
extern uint8_t winter_bark[32];
static inline int is_bark(int color) { return winter_bark[color >> 3] >> (color & 7) & 1; }
void winter_ready(void);
void winter_opened(void);              // it is as it is
float winter_leaves(float x, float z); // how much of them the tree there has lost, 1: all
int winter_taken(float x, float z);    // he has something standing there
int winter_scarecrow(float from_middle);       // with or without its hat
void winter_props(float cx);
// One of them sinks into the ground as the snow covers it, and the other comes up. winter: NO_PROP: nothing does
void prop_put_season(int id, int winter, float x, float z, float h, float light);