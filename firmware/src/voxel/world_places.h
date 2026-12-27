#pragma once
#include "world_internal.h"

// What the files of the places share.

typedef uint8_t Rgb[3];

static inline void top(Look* k, float r, float g, float b, float light) {
    k->r = r * light;
    k->g = g * light;
    k->b = b * light;
}
static inline void front(Look* k, float r, float g, float b) {
    k->side_r = r;
    k->side_g = g;
    k->side_b = b;
}
static inline void front_like_top(Look* k, float light) { front(k, k->r * light, k->g * light, k->b * light); }
static inline void toward_color(Look* k, float r, float g, float b, float u) {
    k->r += (r - k->r) * u;
    k->g += (g - k->g) * u;
    k->b += (b - k->b) * u;
}

static inline void nothing(Look* k) {
    top(k, 0, 0, 0, 1);
    front(k, 0, 0, 0);
}

// Soft hills of chance between 0 and 1, one a unit. They repeat every so many
// units along x. In line: his home asks for it six times a block.
static inline float noise_round(float x, float z, int seed, int period) {
    int i = floor_int(x);
    const int j = floor_int(z);
    float u = x - i, w = z - j;
    u = u * u * (3 - 2 * u);
    w = w * w * (3 - 2 * w);
    i %= period;
    if (i < 0) i += period;
    const int next = i + 1 == period ? 0 : i + 1;
    return (rand01(i, j, seed) * (1 - u) + rand01(next, j, seed) * u) * (1 - w) +
           (rand01(i, j + 1, seed) * (1 - u) + rand01(next, j + 1, seed) * u) * w;
}

// Every step cells along x, as far as half cells to either side of the middle
// of the picture, more on a wide one. A few are asked for too many:
// prop_put_scaled drops them.
#define ALONG(i, middle, half, step) \
    for (int i = floor_int(((middle) - (half) * glass.wide) / (step)), i##_end = floor_int(((middle) + (half) * glass.wide) / (step)) + 1; i <= i##_end; i++)
// The same for something there is only one of; reach has its own width in it.
static inline int in_sight(float from_middle, float reach) { return fabsf(from_middle) < reach * glass.wide; }
void meadow(Look* k, int ix, int iz);  // nothing but grass, to the horizon
void woods(Look* k, float x, float z, int ix, int iz);     // behind a place, up to the horizon (world_places.c)
// White as at home on what moves by itself, in the light its row gets anyway.
void whiten(Look* k, float white);
// The stand (world_arenas.c), from STAND_AT behind his lane on. Its rows: how far behind the lane, how high, from one seat to the next, how large who stands there is.
#define STAND_AT 40
enum { STAND_UPPER = 3 };              // three rows of steps, and one up in the tiers
extern const struct StandRow { float z, h; int seat; float large, light; } STAND_ROWS[STAND_UPPER + 1];
void stand_ground(float z, int ix, int iz, int light, Look* k);
typedef struct {
    float x;                           // from here the seats count, on this stage
    int rows, empty;                   // of 100 seats so many are
    float light;                       // on them
    int (*seats)(float x, int row);    // is there one?
    float (*glad)(float x);            // how much who sits there jumps just now, up to 1
} Stand;
void stand_people(const Stand* s, float cx);
void arena_people(const Address* a, float x, float cx);    // of one on his lap, which is at x now
// Another Clawd, MAX_GUESTS in a picture: on key k, which is loop_key of an act,
// ms after he began it; way: how far his feet have carried him by then, or 0.
int loop_key(int act, float ms, float* way);
void guest_put(int k, int mirrored, float x, float z, float h, float r, float g, float b);
static inline int flap(void) { return ((int)(pic.ms / 70)) & 1; }      // 0 and 1 in turn

// The houses of the city are 9 blocks wide. What chance has in store for one,
// 0: there is a side street instead; and how high it is.
static inline uint32_t city_house(int number) {
    const uint32_t house = hash3(number, 0, 90);
    return house & 7 ? house : 0;
}
static inline int city_roof(uint32_t house) { return (int)(22 + ((house >> 4) & 31) * .6f); }
