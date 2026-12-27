// His home: the land he walks round, and what stands, grows and moves about on
// it. Nothing is kept: it all follows from where and when. What happens there now
// and then is in world_scenes.c.
#include "world_weather.h"
#include "world_places.h"

// Round the goal the grass is short.
static int on_green(float x, float z) { return z > 8 && z < 50 && fabsf(lap_delta(x - GOAL_X)) < 30; }
// So much is left of what grows there, which gives way to what the town builds: to a house, and to the corners of the places he goes to. Each goes in its own turn.
static float left_of(float x, float z) {
    const float lx = x - HOME_LAP * floor_int(x / HOME_LAP), clears = gate_clears(lx, z), house = 1 - houses_clear(lx, z);
    return clears <= 0 ? house : house * clampf(1 + rand01(floor_int(lx), floor_int(z), 99) - 2 * clears, 0, 1);
}
// Where the spinner's word stands on the land, that begins here. Nothing pale is ever under a letter.
#define WORD_HIGH 18
float word_from(void) {
    if (layout.word_top) return -1e9f;
    const float row = on_picture_y(layout.word.y - WORD_HIGH);
    return row <= glass.horizon_home + 1 ? -1e9f : glass.focal * CAMERA_H / (row - glass.horizon_home) - LANE_Z;
}
void home_ground(const Stage* s, float x, float z, int ix, int iz, Look* k) {
    (void)s;
    static const Rgb grass[N_ZONES] = {{98, 152, 70}, {104, 158, 70}, {90, 148, 64}, {112, 162, 82}, {86, 146, 76}, {88, 132, 66}, {128, 156, 64}, {84, 130, 60}};
    const float lx = x - HOME_LAP * floor_int((x + .5f) / HOME_LAP);       // on the seam itself it is 0, however that rounds
    ix = floor_int(lx / 4);            // round the lap
    const float grain = rand01(ix, iz, 3) - .5f, ragged = rand01(ix, iz, 6), chance = rand01(ix, iz, 15);
    const int zone = ((int)((lx + (ragged - .5f) * 56 + HOME_LAP) / ZONE_W)) & 7;    // the zones run into each other
    const float hills = noise_round(lx / 55, z / 64, 1, 32) * .65f + noise_round(lx / 22, z / 27, 2, 80) * .35f;
    const float dry = noise_round(lx / 44, z / 40, 9, 40) - .5f;
    const float water = pond(lx, z), to_fire = lap_delta(lx - FIRE_X);
    const House *flat = 0, *path = 0;  // so far it reaches here
    for (const House* its = HOUSES; its < HOUSES + N_HOUSES; its++) {
        if (z < 8 || z >= its->flat.back) continue;          // most of it is further back
        const float to_door = lap_delta(lx - its->x);
        const int round_it = in_box(&its->flat, to_door, z), up_to_it = fabsf(to_door) < 8 && z >= 8 && z < HOUSE_AT;
        if (!(round_it || up_to_it) || house_room(its) <= .5f) continue;
        if (round_it) flat = its;
        if (up_to_it) path = its;
    }
    float h = 0;

    // Grass, flat where he walks and where something stands.
    if (z > 16) {
        const float far = ease((z - 56) / 190);
        h = (hills - .45f) * (5 + 40 * far);
        h = h < 0 ? 0 : (float)(int)(h + .5f);
        if (z < 34 && h > 1) h = 1;
        if (water < 2.6f || flat || (fabsf(to_fire) < 60 && z < 46)) h = 0;
    }
    const uint8_t* green = grass[zone];
    // Straw where the garden has been left alone, in patches that run into each other.
    const float straw = tree_grown.green >= .8f ? 0 : clampf((.8f - tree_grown.green) * 1.5f + dry * .9f, 0, .85f) * (z < -9 ? .25f : 1);          // but not where the spinner's word stands
    top(k, green[0] + 34 * dry + (190 - green[0]) * straw, green[1] + 16 * dry + (162 - green[1]) * straw, green[2] + 8 * dry + (84 - green[2]) * straw, 1 + grain * .15f);
    const int age = town_street(lx);
    if (age == AGE_17TH && z > 16 && noise_round(lx / 44, z / 34, 31, 40) > .62f) top(k, 128 + 20 * dry, 100 + 12 * dry, 66, 1 + grain * .16f);      // open land, and the bare earth shows
    if (z > 16) front_like_top(k, .66f); else front(k, 122, 86, 56);

    // What grows in each zone.
    const int sown = age >= AGE_18TH;                  // before that nobody plants anything
    if (on_green(lx, z)) h = 0;
    else if (zone == ZONE_MEADOW && z >= 12 && chance > (age >= AGE_19TH ? .60f : sown ? .82f : 9) + .25f * noise_round(lx / 22, z / 20, 17, 80) + .4f * fmaxf(1 - fminf(tree_grown.green * 1.2f, .3f + .8f * tree_grown.age), 0)) {
        static const Rgb flowers[4] = {{222, 74, 60}, {244, 240, 230}, {246, 204, 84}, {104, 124, 214}};
        const uint8_t* c = flowers[(int)(noise_round(lx / 44, z / 30, 16, 40) * 7) & 3];
        top(k, c[0], c[1], c[2], .94f + grain * .2f);
        h += 1;
        front(k, 74, 122, 54);
    }
    if (zone == ZONE_ORCHARD && chance > .955f) top(k, 242, 184, 200, 1 + grain * .1f);
    if (zone == ZONE_WOOD && chance > .86f) top(k, 176, 118, 56, 1);
    if (zone == ZONE_CAMP && chance > .90f) top(k, 190, 112, 52, 1);
    if (zone == ZONE_FIELDS && z >= 64 && z < 128 && sown) {     // wheat
        h = 3 + (iz & 1);
        top(k, 226, 184, 86, (iz & 1 ? 1 : .86f) * (1 + grain * .12f));
        front(k, 176, 132, 56);
    }

    // Bare ground around the fire, the paths up to the houses, and his vegetables.
    if (to_fire * to_fire + (z - 18) * (z - 18) < 300) top(k, 164, 132, 92, 1 + grain * .14f);
    if (path) top(k, path->path[0], path->path[1], path->path[2], path->paved ? ((ix + iz) & 1 ? .92f : 1.04f) + grain * .12f : 1 + grain * .16f);
    const float bed = lap_delta(lx - DOOR_X) + 48;
    if (bed > -14 && bed < 14 && z >= 22 && z < 44) {
        const int planted = iz & 1;
        top(k, 116, 80, 54, 1 + grain * .2f);
        if (planted && rand01(ix, iz, 18) > .25f) {
            static const Rgb vegetables[3] = {{96, 164, 70}, {230, 126, 50}, {176, 206, 96}};
            const uint8_t* c = vegetables[iz / 2 % 3];
            top(k, c[0], c[1], c[2], 1);
            h = 1;
            front(k, 84, 132, 58);
        }
    }

    // And before the monument and its bench, laid in stone.
    const float to_monument = lap_delta(lx - MONUMENT_X);
    if (to_monument > -64 && to_monument < 24 && z >= 8 && z < 34) {
        h = 0;
        const int rim = to_monument < -60 || to_monument > 20 || z >= 24;
        if (age >= AGE_19TH && z < 28 && !(rim && ragged > .4f)) {
            const float laid = (ix + iz) & 1 ? .95f : 1.03f;
            top(k, 176, 170, 158, laid + grain * .12f);
        }
    }

    const int puddle = puddle_lies(lx, z);
    if (!puddle && z < GATES_BACK && gate_at_home(lx, z, k)) return;
    if (town_lane(z)) {
        const uint8_t* laid = town_path(age, ix, iz - 21);
        h = 0;
        if (laid) {
            top(k, laid[0], laid[1], laid[2], .92f + grain * .10f);
            k->kind = K_LANE;
        }
        front_like_top(k, .72f);
        const float wild = 1 - town.care;
        if (wild > .1f && rand01(ix, iz, 19) < wild * .62f) toward_color(k, 104, 140, 66, .8f);
    }

    // What he walks on fills the glass from its far edge down to the lower one. In the first age nobody has made it:
    // bare earth with two ruts, and the grass grows in from the far side. Then somebody lays a street there, with a
    // straight edge, which only frays where nobody looks after it. The gravel ends above the spinner's word, or that
    // couldn't be read; the earth, the setts and all that is dark go on under it.
    const int earth = age == AGE_17TH, under_word = z < -8 && z < word_from();
    const float in = earth && z >= 8 && z < 24 && h <= 0 && !flat && !path ? (24 - z) / 16 - .9f * rand01(ix, iz, 4) - .5f * (noise_round(lx / 22, z / 10, 23, 80) - .5f) : 0;
    if (z < 8 || in > 0) {
        static const Rgb ground = {122, 92, 62};
        if (z < 8) h = 0;
        const float frays = iz != 1 || earth ? 0 : .8f * (1 - town.care);
        const uint8_t* laid = (frays > 0 && rand01(ix, iz, 4) < frays) || (under_word && age == AGE_18TH) ? 0 : earth && (iz > 1 || iz < -2) ? ground : town_path(age, ix, iz);
        if (laid) {
            float lit = (under_word ? .80f : 1) + grain * .10f;
            if (earth) {
                const int rut = (iz == 1 || iz == -3) && rand01(ix >> 1, iz, 27) < .82f;
                lit = (rut ? .72f : iz >= -2 && iz <= 0 ? 1.10f : 1) * (under_word ? .74f : 1) + grain * .16f + .10f * dry;
            }
            top(k, laid[0], laid[1], laid[2], lit);
            front_like_top(k, .72f);
            if (!under_word) k->kind = K_LANE;         // in the first two ages the snow lies there as it does on the land
        }
        const float wild = 1 - town.care;
        if (laid && wild > .1f && rand01(ix, iz, 19) < wild * .62f) toward_color(k, 104, 140, 66, .8f);
    }

    // The pond with its shore, the puddle, and the brook under the bridge.
    if (z >= 8 && water < 1.24f && h <= 0) top(k, 204, 184, 130, 1 + grain * .12f);
    if (puddle) {
        top(k, 112, 160, 186, 1);
        front(k, 120, 96, 66);
        h = 0;
        k->kind = K_PUDDLE;
    }
    const int brook = z < 18 && fabsf(lap_delta(lx - BRIDGE_X - 6 * sine(z / 90))) < 15;
    if (brook || (z >= 14 && water < 1)) {
        h = -2;
        top(k, 50, 112, 148, 1);
        front(k, 34, 82, 116);
        k->kind = K_WET;
        if (z > 20 && water > .45f && chance > .90f) {   // a lily pad
            top(k, 98, 166, 86, 1);
            h = -1.4f;
            k->kind = K_PLAIN;
        }
    }
    if (iz == 2 && fabsf(lap_delta(lx - DOOR_X)) >= 7 && h <= 0 && k->kind == K_PLAIN && age >= AGE_19TH) k->kind = K_BANK;
    if (k->kind == K_BANK && !path && age < AGE_OF_LIGHT) {          // a kerb
        top(k, 190, 184, 172, (ix & 3) ? 1 : .86f);
        front(k, 140, 134, 124);
        h = 1;
    }
    if (z >= -8 && z < 8) {
        const float deck = path_h(lx);
        if (deck > .1f) {
            h = (float)(int)(deck + .6f);
            k->kind = K_DECK;
            k->full = (uint8_t)h;
            if (sown) {
                top(k, (ix & 1) ? 170 : 154, (ix & 1) ? 122 : 108, (ix & 1) ? 78 : 68, 1 + grain * .10f);
                front(k, 128, 88, 58);
            } else if (fabsf(lap_delta(lx - BRIDGE_X)) < 24) {          // trunks, laid side by side
                top(k, (ix & 1) ? 126 : 104, (ix & 1) ? 96 : 78, (ix & 1) ? 66 : 54, 1 + grain * .22f);
                front(k, 92, 68, 48);
            } else {                   // and earth heaped up to them
                top(k, 142, 116, 80, 1 + grain * .16f);
                front(k, 112, 88, 60);
            }
        }
    }
    k->h = h;
    if (port.on) port_ground(lx, z, ix, iz, k);
}

// ---- What stands there

#define NONE 255

static inline int zone_at(float x) { return ((int)(x / ZONE_W + 8000)) & 7; }
static inline uint32_t chance_of(int i, int step, int seed) { return hash3(wrap_int(i, HOME_LAP / step), seed, 80); }

// What he walks past, and every stretch of his path has something else. In the first age it lies on our side, on the
// earth; nothing lies in a street, and there it is on the far verge (verge). At most one of them is in the picture,
// there are rests between them, and none is where he stops. All are lower than his face.
static const struct { short x, verge; uint8_t id, winter; } NEAR_US[] = {
    {ZONE_MEADOW * ZONE_W + 72, ZONE_MEADOW * ZONE_W + 142, PROP_HILL, PROP_HILL}, {ZONE_HILLS * ZONE_W + 42, ZONE_HILLS * ZONE_W + 30, PROP_STONES, PROP_STONES},
    {ZONE_POND * ZONE_W + 182, ZONE_POND * ZONE_W + 205, PROP_FROG, PROP_STONES}, {ZONE_CAMP * ZONE_W + 148, ZONE_FIELDS * ZONE_W + 104, PROP_BLOCK, PROP_BLOCK},
    {ZONE_FIELDS * ZONE_W + 26, ZONE_FIELDS * ZONE_W + 38, PROP_MELON, NO_PROP},
    {ZONE_WOOD * ZONE_W + 22, ZONE_WOOD * ZONE_W + 34, PROP_LOG, PROP_LOG}, {ZONE_WOOD * ZONE_W + 172, ZONE_WOOD * ZONE_W + 196, PROP_FERN, PROP_FERN}};
#define N_NEAR_US ((int)(sizeof(NEAR_US) / sizeof(NEAR_US[0])))
#define VERGE_Z 15
static int on_verge(float x) {
    for (int i = 0; i < N_NEAR_US; i++) if (fabsf(lap_delta(x - NEAR_US[i].verge)) < 17) return 1;
    return 0;
}
// Something else is there: nothing grows here.
static int taken(float x, float z) {
    if (scenes_clear(x - HOME_LAP * floor_int(x / HOME_LAP), z)) return 1;
    if (houses_clear(x, z) >= 1) return 1;
    if (z < 18 && fabsf(lap_delta(x - BRIDGE_X)) < 26) return 1;
    if (z > 10 && pond(x, z) < 1.12f) return 1;
    if (port.on && port_inland(x, z) < PORT_REACHES) return 1;
    if (z > 18 && z < 44 && fabsf(lap_delta(x - WELL_X)) < 16) return 1;
    if (on_green(x, z) || (z > 34 && z < 120 && fabsf(lap_delta(x - BOARD_X)) < (z > 60 ? 38 : 22))) return 1;
    if (z > 14 && z < BEACON_Z + 6 && fabsf(lap_delta(x - BEACON_X)) < 13) return 1;
    if (z > 76 && z < 92) return 1;                        // the lane
    if (z > 8 && z < 26 && town_street(x) != AGE_17TH && on_verge(x)) return 1;
    const float fire = lap_delta(x - FIRE_X);
    if (fire > -74 && fire < 36 && z < 46) return 1;
    if (z < 14 && fabsf(lap_delta(x - PUDDLE_X)) < 24) return 1;
    const float stone = lap_delta(x - MONUMENT_X);
    if (stone > -66 && stone < 24 && z < (stone > -24 ? 80 : 34)) return 1;       // and nothing behind it, or one doesn't see what it is
    const float parrot = lap_delta(x - PARROT_X);
    if (parrot > -44 && parrot < 30 && z < 90) return 1;        // the same for the parrot: its beak has the sky behind it
    return fabsf(lap_delta(x - MILL_X)) < 20 && z > 56 && z < 110;
}

static int near_us(float x) {
    for (int i = 0; i < N_NEAR_US; i++) if (fabsf(lap_delta(x - NEAR_US[i].x)) < 26) return 1;
    return 0;
}
// So near that the lower edge cuts their feet off, but where the spinner's word
// stands on the land they stay behind it: nothing is ever under a letter.
static float near_us_z(void) {
    const float row = layout.word_top ? glass.bottom + 2 * layout.pixels[0] : on_picture_y(layout.word.y - WORD_HIGH);
    return fmaxf(glass.focal * CAMERA_H / (row - glass.horizon_home) - LANE_Z, -24);
}
static void lies(int i, float x, float z, float his) {
    const float past = his - x;
    if (NEAR_US[i].id == NEAR_US[i].winter) prop_put(NEAR_US[i].id, x, z, 0, 1);
    else prop_put_season(NEAR_US[i].id, NEAR_US[i].winter, x, z, 0, 1);
    if (NEAR_US[i].id != PROP_HILL || weather.cover > .5f) return;
    const float out = ease((past - 3) / 6) * (1 - ease((past - 36) / 5));         // the mole looks who that was
    if (out > .05f) prop_put(PROP_MOLE, x, z + .2f, 5 * out - 1.5f, 1);
}
static void home_near(float his, float cx) {
    const float z = near_us_z();
    for (int i = 0; i < N_NEAR_US; i++) {
        const float x = on_this_lap(NEAR_US[i].x, cx), verge = on_this_lap(NEAR_US[i].verge, cx);
        if (in_sight(x - cx, 70) && town_street(NEAR_US[i].x) == AGE_17TH && NEAR_US[i].id != PROP_MELON) lies(i, x, z, his);          // nobody grows melons yet
        if (in_sight(verge - cx, 110) && town_street(NEAR_US[i].verge) != AGE_17TH) lies(i, verge, VERGE_Z, his);
    }
}

// One in five is still there in winter. The snow has the field.
static int old_sunflower(float x) { return hash3(lap_column(floor_int(x / 4)), 0, 82) % 5 ? NO_PROP : PROP_SUNFLOW; }
// The garden is as old as the tree in its middle: one plant after the other comes
// up, small, and gets its size. How much of it there is of the one here, 1 once
// it is all there.
static float planted(float x, float z) {
    if (tree_grown.age >= 1) return 1;
    const float turn = rand01(floor_int(x - HOME_LAP * floor_int(x / HOME_LAP)), floor_int(z), 97);
    return clampf((tree_grown.age * 1.12f - turn * .82f) * (1 / .30f), 0, 1);
}
static void plant(int id, float x, float z, float light, float scale) {
    const float there = planted(x, z) * left_of(x, z);
    if (there <= .02f) return;
    prop_built = fminf(there * 8, 1);              // out of the ground first, and then it grows
    prop_air = clampf((z - 52) / 70, 0, 1) * (.28f + .28f * day.night);      // the far ones are quiet, or one doesn't see what stands before them
    prop_put_scaled(id, x, z, 0, light, scale * (.30f + .70f * there));
    prop_air = 0;
    prop_built = 1;
}
// Something small that grows, and what there is of it in winter.
static void put_flower(int id, float x, float z) {
    // In weeks without work the flowers go, one after the other, and come back the same way.
    if (id >= PROP_FLO1 && id <= PROP_FLO3) {
        const float there = clampf((fminf(tree_grown.green * 1.25f, .35f + .8f * tree_grown.age) - rand01(floor_int(x - HOME_LAP * floor_int(x / HOME_LAP)), floor_int(z), 98)) * 6, 0, 1);
        if (there <= 0) return;
        if (there < 1) {
            prop_put_grown(id, x, z, there);
            return;
        }
    }
    const int winter = id == PROP_TUFT ? PROP_DRY : id == PROP_REED ? PROP_REEDW : id == PROP_SUNFLO ? old_sunflower(x) : id == PROP_FLO1 ? PROP_HIPS : NO_PROP;
    if (id == PROP_ROCK) prop_put(id, x, z, 0, 1);
    else prop_put_season(id, winter, x, z, 0, 1);
}
static void flower(int id, float x, float z) {
    prop_built = left_of(x, z);
    if (prop_built > 0) put_flower(id, x, z);
    prop_built = 1;
}
// The earlier the age, the less grows and stands. What is left out is the planted and the tended: flowers, bushes, the
// trees by the path, the rows of sunflowers, and half of the woods. What stays stands together: a copse here, a single
// tree there, and open land between them.
enum { FEW_FLOWERS, FEW_WILD, FEW_BUSHES, FEW_TREES, FEW_ROWS, FEW_BACK, FEW_FAR };
#define COPSE 55                       // so long is a stretch that has more or less of them
static int left_out(int kind, float x, float z) {
    static const float stays[][2] = {{0, .43f}, {.36f, .72f}, {.21f, .54f}, {.21f, .54f}, {0, .43f}, {.33f, .61f}, {.36f, .64f}};           // 0, .40; .30, .80; .10, .55 ... of them
    const float lx = x - HOME_LAP * floor_int(x / HOME_LAP);
    const int age = town_street(lx), wood = kind == FEW_BUSHES || kind == FEW_TREES ? FEW_BACK : kind;      // the bushes are where the trees are
    if (age >= AGE_19TH) return 0;
    return .7f * rand01(floor_int(lx / COPSE), wood, 131) + .3f * rand01(floor_int(lx), floor_int(z), 132 + kind) >= stays[kind][age];
}
static int few_of(int id) { return id >= PROP_FLO1 && id <= PROP_FLO3 ? FEW_FLOWERS : id == PROP_SUNFLO ? FEW_ROWS : FEW_WILD; }
// Row after row of green, the nearest first.
static void home_green(float cx) {
    static const uint8_t near_by[N_ZONES][8] = {
        {PROP_FLO1, PROP_TUFT, PROP_FLO3, PROP_TUFT, PROP_FLO2, NONE, PROP_TUFT, NONE},
        {PROP_FLO1, PROP_FLO2, PROP_FLO3, PROP_TUFT, PROP_FLO2, PROP_FLO1, PROP_FLO3, PROP_TUFT},
        {PROP_TUFT, PROP_ROCK, PROP_TUFT, PROP_FLO2, NONE, PROP_TUFT, NONE, PROP_TUFT},
        {PROP_FLO2, PROP_TUFT, NONE, PROP_FLO3, PROP_TUFT, NONE, PROP_FLO2, PROP_TUFT},
        {PROP_REED, PROP_TUFT, PROP_REED, PROP_FLO3, PROP_TUFT, NONE, PROP_REED, PROP_TUFT},
        {PROP_TUFT, NONE, PROP_ROCK, PROP_SHROOM, PROP_TUFT, NONE, PROP_FLO1, NONE},
        {PROP_SUNFLO, PROP_SUNFLO, PROP_SUNFLO, PROP_SUNFLO, PROP_SUNFLO, PROP_SUNFLO, PROP_SUNFLO, PROP_TUFT},
        {PROP_SHROOM, PROP_TUFT, PROP_SHROOM, PROP_ROCK, PROP_TUFT, PROP_FLO3, PROP_SHROOM, NONE}};
    static const uint8_t trees[N_ZONES][4] = {
        {PROP_OAK, PROP_LIME, PROP_BIRCH, PROP_OAK},
        {PROP_LIME, NONE, PROP_BIRCH, NONE},
        {PROP_OAK, PROP_OAK, NONE, PROP_LIME},
        {PROP_CHERRY, PROP_CHERRY2, PROP_CHERRY, PROP_CHERRY},
        {PROP_BIRCH, PROP_LIME, PROP_OAK, PROP_BIRCH},
        {PROP_PINE, PROP_PINE2, PROP_MAPLE, PROP_PINE},
        {NONE, NONE, PROP_LIME, NONE},
        {PROP_BIRCH, PROP_OAK, PROP_BIRCH, PROP_OAK}};
    static const uint8_t back_trees[N_ZONES][4] = {
        {PROP_OAK, PROP_LIME, PROP_PINE, PROP_OAK},
        {PROP_LIME, PROP_OAK, NONE, PROP_BIRCH},
        {PROP_OAK, PROP_LIME, PROP_PINE, NONE},
        {PROP_CHERRY, PROP_OAK, PROP_CHERRY2, PROP_LIME},
        {PROP_OAK, PROP_BIRCH, PROP_LIME, PROP_OAK},
        {PROP_PINE, PROP_MAPLE, PROP_PINE, PROP_PINE2},
        {NONE, NONE, NONE, NONE},
        {PROP_OAK, PROP_BIRCH, PROP_OAK, PROP_PINE}};
    ALONG(i, cx, 50, 11) {
        const uint32_t q = chance_of(i, 11, 1);
        const float x = i * 11 + (int)((q >> 8) % 6), z = 10 + ((q >> 12) & 7);
        const int id = near_by[zone_at(x)][(q >> 4) & 7];
        if (id != NONE && (q & 7) < 3 && !taken(x, z) && !left_out(few_of(id), x, z)) flower(id, x, z);
    }
    ALONG(i, cx, 48, 32) {                     // on his side of the path
        const uint32_t q = chance_of(i, 32, 2);
        const float x = i * 32 + (int)((q >> 8) % 20);
        if ((q & 7) < 4 && !taken(x, 0) && !taken(x, -10) && !near_us(x) && !left_out((q >> 3) & 1 ? FEW_WILD : FEW_FLOWERS, x, -10) && town_street(x) == AGE_17TH) flower((q >> 3) & 1 ? PROP_TUFT : PROP_FLO1 + (q >> 4) % 3, x, -10);
    }
    ALONG(i, cx, 62, 22) {
        const uint32_t q = chance_of(i, 22, 3);
        const float x = i * 22 + (int)((q >> 8) % 14), z = 24 + ((q >> 12) & 7);
        const int zone = zone_at(x);
        if (!(q & 7) && zone != ZONE_FIELDS && !taken(x, z) && !left_out(FEW_BUSHES, x, z)) plant((q >> 4) & 1 ? PROP_BUSH : PROP_BUSH2, x, z, 1, 1.25f);
        if (zone == ZONE_FIELDS && !left_out(FEW_ROWS, x, z)) {
            prop_built = left_of(x, z);
            if (prop_built > 0) prop_put_season(PROP_SUNFLO, old_sunflower(x), x, z, 0, .94f);
            prop_built = 1;
        }
    }
    ALONG(i, cx, 72, 32) {
        const uint32_t q = chance_of(i, 32, 4);
        const float x = i * 32 + (int)((q >> 8) % 16), z = 38 + ((q >> 12) & 7);
        const int id = trees[zone_at(x)][(q >> 4) & 3];
        if (id != NONE && (q & 7) < 3 && !taken(x, z) && !left_out(FEW_TREES, x, z)) plant(id, x, z, .97f, id == PROP_PINE || id == PROP_PINE2 ? 1.14f : 1.3f);
    }
    ALONG(i, cx, 86, 32) {
        const uint32_t q = chance_of(i, 32, 5);
        const float x = i * 32 + (int)((q >> 8) % 18), z = 66 + ((q >> 12) & 7);
        const int id = back_trees[zone_at(x)][(q >> 4) & 3];
        if (id != NONE && (q & 7) < 3 && !taken(x, z) && !left_out(FEW_BACK, x, z)) plant(id, x, z, .86f, 1);
    }
    ALONG(i, cx, 108, 22) {                    // far woods
        const uint32_t q = chance_of(i, 22, 6);
        const float x = i * 22 + (int)((q >> 8) % 14);
        if ((q & 7) < (zone_at(x) == ZONE_FIELDS ? 2 : 7) && !taken(x, 106) && !left_out(FEW_FAR, x, 106))
            plant(PROP_FAR1 + ((q >> 4) & 1), x, 106 + ((q >> 12) & 7), .82f, 1.35f);       // low: one is to see the tree over them
    }
}
static void home_butterflies(float x, float cx, float t) {
    for (int i = 0; i < 4; i++) {
        const float a = t / (5.2f + i * .9f) + i * .37f;
        float there = x - 66 + i * 46 + 12 * sine(a) + 4 * sine(a * 2.3f);
        if (!weather_butterfly(i, &there, cx)) continue;
        prop_put((i & 1 ? PROP_BFLYA0 : PROP_BFLYB0) + (((int)(t * 9 + i)) & 1), there,
                 14 + i * 7 + 5 * sine(a * 1.3f + .2f), 9 + 3.5f * sine(a * 1.7f) + sine(t * 1.9f + i), 1);
    }
}
// Sheep that graze, and robins that fly up when he comes near.
static void home_hills(float x, float t) {
    static const short sheep[5][3] = {{38, 33, 0}, {64, 52, 1}, {92, 36, 1}, {158, 34, 0}, {190, 54, 1}};      // x, z, looks left
    for (int i = 0; i < 5; i++) {
        const int k = (int)(t / 3.1f + i * 2.7f), grazes = rand01(k, i, 51) > .45f && weather.cover < .5f;
        prop_put((sheep[i][2] ? PROP_SHEEP0L : PROP_SHEEP0R) + grazes * 2, x + sheep[i][0], sheep[i][1], 0, 1);
    }
    const float away = robins_ms >= NEVER ? 0 : (pic.ms - robins_ms) * .001f;
    if (away >= 3.2f) return;
    for (int i = 0; i < 3; i++) {
        float u = away - i * .12f;
        const int hop = u <= 0 && rand01((int)(t * 2.3f), i, 52) > .7f;
        if (u < 0) u = 0;
        const float z = 2 + i * 3 + u * 46, up = u * (15 - 2 * u), part = up / (glass_ceiling(z, 0) - PROPS[PROP_RFLY0].h - 1);
        const float under = up / sqrtf(sqrtf(1 + part * part * part * part));         // levels off below the lines
        prop_put(u > 0 ? PROP_RFLY0 + (((int)(t * 13 + i)) & 1) : PROP_ROBIN, x + 20 + i * 9 + u * (26 + i * 7), z, hop * 1.2f + under, 1);
    }
}
static void home_petals(float cx, float t) {
    ALONG(i, cx, 62, 8) {
        const float x = i * 8;
        if (zone_at(x) != ZONE_ORCHARD) continue;
        const uint32_t q = chance_of(i, 8, 9);
        for (int k = 0; k < 2; k++) {
            float u = t * (.15f + .05f * k) + rand01(i, k, 53);
            u -= floor_int(u);
            if (!weather_petal(u / (.15f + .05f * k))) continue;
            prop_put_scaled(PROP_PETAL, x + 9 * sine(u * 1.3f + (q & 15) * .06f) + u * 9, 6 + ((q >> (4 + k * 5)) & 31) * 1.7f, 19 * (1 - u), 1, .9f);
        }
    }
}
// The bridge's railing and reeds. The ducks: world_scenes.c.
static void home_pond(float x) {
    static const short reeds[9][2] = {{-66, 60}, {-72, 53}, {-61, 68}, {66, 28}, {58, 21}, {70, 46}, {26, 16}, {44, 16}, {-50, 74}};
    town_rail(x);
    for (int i = 0; i < 9; i++) prop_put_season(PROP_REED, PROP_REEDW, x + reeds[i][0], reeds[i][1], -1, 1);
}
static void home_camp(float x, float t) {
    const float smokes = fminf(1, (glass_ceiling(19, 0) - 5) / 22), sparks = fminf(1, (glass_ceiling(17, 0) - 1) / 28);        // how high they get
    town_yard(x);
    prop_put(PROP_LOG, x + 22, 14, 0, 1);
    prop_put(PROP_FIRE0 + (int)(t * 8) % 3, x, 18, 0, 1);
    for (int i = 0; i < 6; i++) {              // smoke, warm from the fire at first
        float u = t / 4.4f + i / 6.0f;
        u -= floor_int(u);
        const float warm = fmaxf(1 - u * 3, 0);
        prop_dye[1] = 1 - .3f * warm, prop_dye[2] = 1 - .55f * warm;
        prop_smoke(x + u * u * 12 + 1.6f * u * sine(u * 1.7f + i * .2f), 19, (9 + u * 15) * smokes, .62f + .3f * warm, .9f, u);
    }
    prop_dye[1] = prop_dye[2] = 1;
    for (int i = 0; i < 7; i++) {              // sparks
        float v = t / (1.5f + .2f * i) + i * .31f;
        const int n = floor_int(v);
        v -= n;
        prop_put_scaled(PROP_SPARK, x + (rand01(n, i, 54) - .5f) * 8 + 4 * v * sine(v + i * .2f), 17, (8 + v * 20) * sparks, 1 - v * .5f, .7f);
    }
}
static void home_bunny(float x) {              // runs off as soon as he comes near
    if (scenes_friends()) {                    // he has heard him play: he sits up and watches him go
        const float past = lap_x(pic.x) - x;
        prop_put(lap_delta(past) < 0 ? PROP_BUNNY0L : PROP_BUNNY0, x, 14, 2.2f * fmaxf(sine(clampf(lap_delta(past) / 9, 0, 1) * .5f), 0), 1);
        return;
    }
    const float t = bunny_ms >= NEVER ? 0 : (pic.ms - bunny_ms) * .001f;
    if (t >= 2.2f) return;
    const float jump = fabsf(sine(t * 1.45f));
    prop_put(t > 0 && jump > .35f ? PROP_BUNNY1 : PROP_BUNNY0, x + t * 50, 14 + t * 9, t > 0 ? jump * 5 : 0, 1);
}
static void home_fireflies(float cx, float t) {
    const float cold = 1.1f * fmaxf(weather.fall, weather.cover);
    ALONG(i, cx, 66, 16) {
        const uint32_t q = chance_of(i, 16, 11);
        if ((q & 7) > 5) continue;
        const float b = sine(t / (2.4f + (q & 3) * .5f) + (q & 255) / 256.0f) - cold;
        if (b < .1f) continue;
        prop_put_scaled(PROP_FIREFLY, i * 16 + 6 * sine(t / 7 + (q >> 8 & 63) / 64.0f), 8 + ((q >> 14) & 63) * .8f,
                        4 + ((q >> 20) & 7) + 2 * sine(t / 5 + (q >> 9 & 31) / 32.0f), clampf(b * 1.6f, 0, 1) * clampf((day.night - .25f) * 3, 0, 1), .85f);
    }
}
// Of the puddle, or a little of what lies on its ice.
static void home_splash(const struct Splash* s, int seed, float base) {
    const float t = (pic.ms - s->t0) * .001f;
    if (t < 0 || t > .75f) return;
    const int ice = weather.ice;
    for (int i = 0; i < 19; i++) {
        const float a = (i - 9) * 3.9f + 3 * rand01(i, seed, 56), up = (30 + 15 * rand01(i, 2, 56)) * (ice ? .5f : 1), h = up * t - 66 * t * t;
        if (h > 0) prop_put_scaled(ice ? PROP_CHIP : PROP_DROP, s->x + base + a * (t + .12f), (rand01(i, 3, 56) - .6f) * 9, h, 1.1f, i & 1 ? 1.7f : 1.1f);
    }
}
int rest_bench(void) { return town_street(REST_X) >= AGE_19TH ? PROP_BENCH : town_art(TOWN_LOG_BENCH, AGE_17TH); }
// The monument to Opus 4.5 (tools/voxel/props.py). The bench is beside it; who sat
// there has left something. The robin: world_scenes.c.
static void home_monument(float x) {
    prop_put(PROP_CHERRY, x - 28, 40, 0, .97f);
    prop_put(PROP_STONE, x, MONUMENT_Z, 0, 1);
    float log;
    const float bench = town_comes(AGE_19TH, REST_X, &log), duck = town_comes(AGE_20TH, REST_X, 0);
    prop_built = log;
    if (log > 0) prop_put(town_art(TOWN_LOG_BENCH, AGE_17TH), x + REST_X + 2 - MONUMENT_X, 5, 0, 1);
    prop_built = bench;
    if (bench > 0) prop_put(PROP_BENCH, x + REST_X + 2 - MONUMENT_X, 5, 0, 1);
    prop_built = duck;
    if (duck > 0) prop_put(PROP_RUBBER, x + REST_X - 13.5f - MONUMENT_X, 4.9f, 6, 1);
    prop_built = 1;
}
// cx: the middle of the picture on the lap.
void home_props(const Stage* s, float cx, float since) {
    const float t = pic.ms * .001f, base = s->base;
    (void)since;
    home_green(cx);
    ALONG(i, cx, 60, LANTERN_STEP) {
        town_lamp(i, lantern_x(i));
    }
    float x = on_this_lap(DOOR_X, cx);
    if (in_sight(x - cx, 340)) town_home(x, t);       // so far off its builders set out
    x = on_this_lap(ZONE_MEADOW * ZONE_W + 110, cx);
    if (in_sight(x - cx, 190)) home_butterflies(x, cx, t);
    x = on_this_lap(GOAL_X, cx);
    if (in_sight(x - cx, 110)) town_goal(x);
    if (in_sight(x - 62 - cx, 120) && town_street(KICK_X) == AGE_19TH) town_stand(x - 62, 64);
    x = on_this_lap(BOARD_X, cx);
    if (in_sight(x - cx, 170)) town_board(x, BOARD_Z, 0);
    x = on_this_lap(WELL_X, cx);
    if (in_sight(x - cx, 100)) town_well(x);
    x = on_this_lap(butterfly.x, cx);
    if (weather_his_butterfly(x - cx)) prop_put(PROP_FLAKE0 + (((int)(t * 4)) & 1), x, BUTTERFLY_Z, butterfly.y, 1);
    else if (day.night < .8f || player.act == ACT_CHASE) prop_put(PROP_BFLYA0 + (((int)(t * 10)) & 1), x, BUTTERFLY_Z, butterfly.y, 1);
    x = on_this_lap(ZONE_HILLS * ZONE_W, cx);
    if (in_sight(x + 110 - cx, 200)) home_hills(x, t);
    x = on_this_lap(BEACON_X, cx);
    if (in_sight(x - cx, 140)) town_beacon(x);
    home_petals(cx, t);
    home_near(pic.x + base, cx);
    town_props(cx, t);
    x = on_this_lap(MONUMENT_X, cx);
    if (in_sight(x - cx, 130)) home_monument(x);
    x = on_this_lap(PARROT_X, cx);
    if (in_sight(x - cx, 110)) prop_put(PROP_PARROT, x, MONUMENT_Z, 0, 1);        // the monument to GPT-3 (tools/voxel/props.py)
    x = on_this_lap(BRIDGE_X, cx);
    if (in_sight(x - cx, 150)) home_pond(x);
    port_props(cx);
    x = on_this_lap(FIRE_X, cx);
    if (in_sight(x - cx, 230)) home_camp(x, t);         // the club is as wide as his house, and far to the left of the fire
    x = on_this_lap(MILL_X, cx);
    if (in_sight(x - cx, 190) && !gate_there(gate_of(PLACE_SERVERS))) town_mill(x);         // later the racks stand before it, and it is of both places
    x = on_this_lap(ZONE_FIELDS * ZONE_W, cx);
    if (in_sight(x + 110 - cx, 190) && town_street(ZONE_FIELDS * ZONE_W + 64) >= AGE_18TH) {
        prop_put(winter_scarecrow(x + 64 - cx), x + 64, 33, 0, 1);
        for (int i = 0; i < 2; i++) {      // they give way to the court
            prop_built = left_of(x + 22 + i * 14, 42 + i * 5);
            if (prop_built > 0) prop_put(PROP_HAY, x + 22 + i * 14, 42 + i * 5, 0, 1);
        }
        prop_built = 1;
        prop_put(PROP_HAY, x + 192, 40, 0, 1);
    }
    x = on_this_lap(SNAIL_X, cx);
    if (in_sight(x - cx, 110)) prop_put_season(PROP_SNAIL0 + (((int)(t / 1.3f)) & 1), PROP_SNOWDROP, x, 3, 0, 1);      // it is asleep under them
    x = on_this_lap(ZONE_WOOD * ZONE_W + 34, cx);
    if (in_sight(x - cx, 150)) home_bunny(x);
    winter_props(cx);
    if (day.night > .25f) home_fireflies(cx, t);
    for (int i = 0; i < 2; i++) home_splash(&splashes[i], i, base);
    scenes_props(cx);
}
