// Winter: what becomes of everything that stands at his home while snow lies,
// and what he does about it. The snow itself is in world_weather.c. All of it
// follows from how much lies, so in a thaw it goes back the way it came: what
// is small sinks and something else comes up, and a tree has its leaves again
// one after the other.
#include "world_weather.h"
#include "world_places.h"

// ---- A tree without its leaves

const uint8_t WINTER_BARE[sizeof(PROPS) / sizeof(PROPS[0])] = {
    [PROP_OAK] = PROP_OAKW, [PROP_LIME] = PROP_LIMEW, [PROP_BIRCH] = PROP_BIRCHW, [PROP_CHERRY] = PROP_CHERRYW, [PROP_CHERRY2] = PROP_CHERRY2W, [PROP_MAPLE] = PROP_MAPLEW,
};
uint8_t winter_bark[32];               // a bit for each colour of the props: it is wood, and stays

void winter_ready(void) {
    for (int id = PROP_OAKW; id <= PROP_MAPLEW; id++) {
        const Art art = art_of(id);
        for (Reading q = reading(&art); next_run(&q);) winter_bark[q.run.color >> 3] |= 1 << (q.run.color & 7);
    }
}
// How much of its leaves this tree has lost. They go with the first snow, one
// tree after the other.
float winter_leaves(float x, float z) {
    const float first = .02f + .40f * rand01(floor_int(x - HOME_LAP * floor_int(x / HOME_LAP)), floor_int(z), 79);
    return clampf((weather.cover - first) * 4, 0, 1);
}

// ---- What he has made of it: a snowman, with the hat of the scarecrow. And
// that is the joke: it looks round for him, and after him when he has gone by.

#define MAN_X (ZONE_MEADOW * ZONE_W + 86)
#define MAN_Z 20
#define LOOKS 13                       // so far from it he has its nose in front of him
static float hat;                      // how much of it there is
static int crow_bare, wreath;
float house_wreath(void);

int winter_taken(float x, float z) { return z > 6 && z < 26 && fabsf(lap_delta(x - MAN_X)) < 15; }
static float man(void) { return ease((weather.cover - .72f) * 4); }
static int out_of_sight(float from_middle) { return fabsf(from_middle) > 78 * glass.wide; }

int winter_scarecrow(float from_middle) {
    if (out_of_sight(from_middle)) crow_bare = weather.cover > .5f;
    return crow_bare ? PROP_CROWW : PROP_CROW;
}
static void snowman(float cx) {
    const float x = on_this_lap(MAN_X, cx), up = man(), him = lap_delta(lap_x(pic.x) - MAN_X);
    // When it has thawed the hat lies there, until nobody is looking and the scarecrow has it back.
    if (up > 0) hat = fminf(up * 5, 1);
    else if (out_of_sight(x - cx)) hat = 0;
    if (up > 0) prop_put_grown(him < -LOOKS ? PROP_SNOWMANL : him > LOOKS ? PROP_SNOWMANR : PROP_SNOWMAN, x, MAN_Z, up);
    if (hat > 0) prop_put_part(PROP_HAT, x, MAN_Z - .1f, fmaxf(PROPS[PROP_SNOWMAN].h * up - 1, 0), 1, hat);
}

// ---- Advent: a tree in his garden, a wreath on his door, and lights

#define TREE_X (DOOR_X + 92)
#define TREE_Z 31
static void advent(float cx) {
    const float x = on_this_lap(DOOR_X, cx), up = ease(weather.advent);
    // As tall as the header lets it be: its star never stands before a letter.
    if (up > 0) prop_put_part(PROP_FIR, x + TREE_X - DOOR_X, TREE_Z, 0, clampf((glass_ceiling(TREE_Z, 0) - 1) / PROPS[PROP_FIR].h, .4f, 1), up);
    const float much = house_wreath();
    if (wreath && much > 0 && !door_hole(&HOUSES[HIS_HOUSE])) prop_put_scaled(PROP_WREATH, x + DOOR_AT - DOOR_X, HOUSE_AT - .5f, 9 + PROPS[PROP_WREATH].h * .45f * (1 - much), 1, .9f * much);
}

int winter_lights;                     // some of them are lit
// What they do to the ground, as lamp_light. Four colours in turn, one lamp
// every few cells: x is that of the lap.
#define LIGHT_ON .85f
static const float COLORS[4][3] = {{1.05f, .42f, .24f}, {.26f, .52f, 1.05f}, {.95f, .68f, .20f}, {.30f, .78f, .34f}};
static void shine(int i, float k, float* rgb) {
    for (int j = 0; j < 3; j++) rgb[j] += (COLORS[i & 3][j] - .55f * rgb[j]) * k;       // over white light it would be lost
}
static inline void lights(float x, float z, float* rgb) {
    const float d = lap_delta(x - DOOR_X);
    if (d < -24 || d > 84) return;
    const float on = LIGHT_ON * weather.lamps;
    if (d < 24) {                      // under his eaves
        if (z > 36 && z < 54) shine(floor_int((d + 24) / 6), on * (z - 36) / 16, rgb);
        return;
    }
    const float tx = d - (TREE_X - DOOR_X), tz = z - TREE_Z + 3, r2 = tx * tx + tz * tz;
    if (r2 < 20 * 20) shine(floor_int((tx + 40) / 5) + floor_int(z / 8), on * 1.1f * (1 - r2 / 400), rgb);
    const float fence = 1 - fabsf(z - 13) * (1 / 9.0f);
    if (d > 21 && fence > 0) shine(floor_int((d - 22) / 6), on * fence, rgb);
}
// While places change: as much of them as there is of what carries them, as with every lamp (lamp_add in world_day.c).
static __attribute__((noinline)) void lights_go(float x, float z, float* rgb) {
    const Stage* home = stage_of(PLACE_HOME);
    // He is back, and the wave has gone over all of it: nobody has to ask.
    if (home == stage_top() && ((pic.ms - home->t0) * .001f - .05f - home->dur) * home->speed > 260) {
        lights(x, z, rgb);
        return;
    }
    const float there = home ? clampf(stage_grown((int)(home - stages), x - home->base, z + LANE_Z), 0, 1) : 1;
    if (there <= 0) return;
    float lit[3] = {rgb[0], rgb[1], rgb[2]};
    lights(x, z, lit);
    for (int j = 0; j < 3; j++) rgb[j] += (lit[j] - rgb[j]) * there;
}
void winter_light(float x, float z, float* rgb) {
    if (stage_count > 1) lights_go(x, z, rgb);
    else lights(x, z, rgb);
}

// ---- All of it

void winter_props(float cx) {
    if (weather.cover <= 0 && weather.advent <= 0 && !wreath && hat <= 0) return;
    const float door = on_this_lap(DOOR_X, cx) - cx;
    if (out_of_sight(door)) wreath = weather.advent > .5f;             // he hangs it up when nobody looks
    if (in_sight(door, 170)) advent(cx);
    if (hat > 0 || man() > 0) snowman(cx);
}
void winter_opened(void) {
    wreath = weather.advent > .5f;
    hat = man() > 0;
    crow_bare = weather.cover > .5f;
}
