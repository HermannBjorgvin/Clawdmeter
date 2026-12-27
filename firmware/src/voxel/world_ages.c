// Six ages of his home, built by small ones of his kind. What it looks like is in
// tools/voxel/town/, here is where it stands, who builds it and what becomes of it
// when nobody works for some days. The town round the great tree: world_tree.c.
//
// In every age the sign comes first, then the yard the crew lives in. Then the
// head of the new road sets out from his door and goes round his lap, and all
// that stands there is new once it has passed: on every lap he comes from the new
// age into the old one once. His house is the last.
#include "world_places.h"
#include "world_weather.h"

struct Town town = {0, 1, 1, 0};
// Where something is being built there are people and things: they come when it
// begins and go when it is done, and none of them is there or gone all at once.
// GOAT, BOUGH: what is on his roof. BENCH: who sits at the yard. STAYED: who waits for him
// when nobody has worked for long. UPKEEP: when nothing is being built. KEEPER: who stands in the goal.
// DANCERS: before they have a house for it they dance round the fire when he comes.
enum { AT_SIGN, AT_YARD, AT_HOUSE, AT_ROAD, ROAD_RIGHT, ROAD_LEFT, MENDING, UPKEEP, GOAT, BOUGH, BENCH, STAYED, KEEPER, DANCERS, SITES };
static struct { float people, things; int on; } sites[SITES];
// Where they look after things, against his way: when he is past them they go on to the next, and
// he meets them once a lap. x on the lap, and how far from that two of them hammer, right and left of it.
static const struct { short x; int8_t aside, z; } KEEPS[] = {{ZONE_WOOD * ZONE_W + 57, 9, 13}, {ZONE_FIELDS * ZONE_W + 57, 9, 13}, {ZONE_ORCHARD * ZONE_W + 167, 9, 13}, {ZONE_HILLS * ZONE_W + 112, 15, 24}, {ZONE_MEADOW * ZONE_W + 112, 15, 24}};
#define N_KEEPS ((int)(sizeof(KEEPS) / sizeof(KEEPS[0])))
static int keep;
static int passes;                     // whoever goes by has set out, and goes on
static float worked_ms = -NEVER;       // somebody did, the last time
static int there;                      // the age of where he goes: nothing changes while he is away
int town_there(void) { return there; }
static int inside[N_HOUSES];           // and of the houses he goes into
int town_inside(int house) { return inside[house]; }

// ---- When in a century what is built. The houses: world_map.c, theirs before the road and his after it

#define SIGN_FROM .03f
#define SIGN_TO .13f
#define ROAD_FROM .27f
#define ROAD_TO .80f
#define ROAD_TAKES .025f               // that is 80 cells of it at a time
#define PASSES 39.0f                   // seconds from one who goes by to the next. Four times that is CLOCKS_BACK
#define PASSER_FROM 420                // so far from him they come, and go

static void sites_tick(float dt);
static int along_road(float x, float* p);
static void street_tick(int all);
static void leaves_for(void) {
    float p;
    there = floor_int(town.age);
    for (int i = 0; i < N_HOUSES; i++) inside[i] = house_site(&HOUSES[i], &p);
}
void town_reset(void) {
    town = (struct Town){town_clamp(vg_town) * .001f, 1 - town_worn(), 1, 0};
    worked_ms = pic.ms;
    leaves_for();
    street_tick(1);
    sites_tick(1000);
    passes = town.care >= .6f;
}
void town_younger(float by) { clock_back(&worked_ms, by); }
#define STAYS_ON_MS 600000.0f          // so long after that the crew is still at it
void town_tick(void) {
    const float dt = TICK * .001f, left = town_clamp(vg_town) * .001f - town.age, most = .01f * dt, care = 1 - town_worn();
    if (stage_count == 1 && stage_top()->place == PLACE_HOME) town.age += clampf(left, -most, most);
    else if (!stage_of(PLACE_HOME)) town.age += left;      // a leap only while nobody sees it, and nothing while he goes in at a door or comes out
    if (care > town.care + .02f) town.mends = 1;
    if (care >= 1 && town.care > .995f) town.mends = 0;
    town.care += clampf(care - town.care, -.35f * dt, (town.mends ? .06f : .35f) * dt);
    if (day.busy) worked_ms = pic.ms;
    const int here = (pic.ms - worked_ms < STAYS_ON_MS && care > .45f) || town.mends;
    town.out += clampf(here - town.out, -dt / 14, dt / 14);
    if (stage_count == 1 && stage_top()->place == PLACE_HOME) leaves_for();
    street_tick(0);
    sites_tick(dt);
}
int town_site(float from, float to, float* p) {
    const int k = floor_int(town.age);
    const float u = (town.age - k - from) / (to - from);
    *p = u >= 1 || u <= 0 || k + 1 >= TOWN_AGES ? 0 : u;      // nothing comes after the 22nd
    return u >= 1 && k + 1 < TOWN_AGES ? k + 1 : k;
}
static int later(int age) { return age + 1 < TOWN_AGES ? age + 1 : age; }
static float worn(void) { return 1 - town.care; }
static float moss(void) { return fminf(worn(), .65f); }          // some, and never all of a roof

// While he goes out to sea nobody works round the quay, and where his path ends there is no road to lay (world_port.c).
static int by_the_port(float at) { return port.on && fabsf(port_inland(at, 0)) < 150; }
// The head of the new road: where it is on the lap. 0: there is none.
static int road_head_at(float* at, float* water) {
    const float built = town.age - floor_int(town.age);
    *at = DOOR_X + clampf((built - ROAD_FROM) / (ROAD_TO - ROAD_TAKES - ROAD_FROM), 0, 1) * HOME_LAP;
    *water = lap_delta(*at - BRIDGE_X - 6);
    return built > ROAD_FROM && built <= ROAD_TO - ROAD_TAKES && town.age < TOWN_AGES - 1 && (*water <= -72 || *water >= 82) && !by_the_port(*at);
}
static int left_empty(void) { return town.care < .45f && !town.mends; }
static int bough_time(void) {          // for a while, where nothing else stands up there
    const int k = floor_int(town.age);
    const float built = town.age - k;
    return (built > .98f || (built < .10f && k >= 1)) && worn() < .1f && k != AGE_18TH && k != AGE_20TH;
}
static int road_built(void) {
    float p;
    town_site(ROAD_FROM, ROAD_TO, &p);
    return p > 0;
}
static void sites_tick(float dt) {
    const float to_fire = lap_delta(FIRE_X - lap_x(player.x));
    float p[3], at, water, goal;
    town_site(SIGN_FROM, SIGN_TO, &p[0]);
    house_site(&HOUSES[THEIR_HOUSE], &p[1]);
    house_site(&HOUSES[HIS_HOUSE], &p[2]);
    const int road = road_head_at(&at, &water), by_water = water > -160 && water < 0, late = day.hour >= 23.5f || day.hour < 6;
    const int on[SITES] = {p[0] > 0, p[1] > 0, p[2] > 0, road, road && !by_water, road && by_water, town.mends, !(p[0] > 0 || p[1] > 0 || p[2] > 0 || town.mends || road_built() || by_the_port(KEEPS[keep].x)), p[2] <= 0 && !bough_time() && worn() < .66f, p[2] <= 0 && bough_time(), !left_empty() && !late && p[1] <= 0, left_empty(), !left_empty() && !late && along_road(GOAL_X, &goal) < AGE_19TH && goal <= 0,
        !left_empty() && !late && p[1] <= 0 && town.age < AGE_19TH && to_fire > -45 && to_fire < 170};
    for (int i = 0; i < SITES; i++) {
        sites[i].on = on[i];
        sites[i].things += clampf(on[i] - sites[i].things, -dt / 1.4f, dt / 1.4f);
        sites[i].people += clampf(on[i] - sites[i].people, -dt / 9, dt / 9);
    }
    const float past = lap_delta(lap_x(player.x) - KEEPS[keep].x);
    if ((past > 150 && past < 200) || (by_the_port(KEEPS[keep].x) && stage_top()->place == PLACE_SEA)) keep = (keep + 1) % N_KEEPS;       // where they were nobody is when he comes ashore
    const float turn = pic.ms * .001f / PASSES;
    if (turn - floor_int(turn) < .02f) passes = worn() <= .4f && !port.on;
    else if (port.on && fabsf(2 * (turn - floor_int(turn)) - 1) * PASSER_FROM > 130 * fmaxf(1, glass.wide)) passes = 0;         // nobody drives into the sea
}
// What stands at that x of the lap.
static int along_road(float x, float* p) {
    const float past_door = (x - DOOR_X) / HOME_LAP;
    const float at = ROAD_FROM + (ROAD_TO - ROAD_TAKES - ROAD_FROM) * (past_door - floor_int(past_door));
    return town_site(at, at + ROAD_TAKES, p);
}

// ---- The drawings

int town_art(int thing, int age) { return TOWN_PROP + TOWN_THINGS[thing][age].art; }
// Frames follow the clock, kinds are told apart by which.
static int look(int thing, int age, int which) {
    const TownThing* a = &TOWN_THINGS[thing][age];
    return TOWN_PROP + a->art + wrap_int(a->every ? floor_int(turns_of(a->every * a->many) * a->many) + which : which, a->many);      // which may be below 0
}
int town_look(int thing, int age) { return look(thing, age, 0); }
int town_is(int id, int thing) {
    for (int k = 0; id >= TOWN_PROP && k < TOWN_AGES; k++) {
        const TownThing* a = &TOWN_THINGS[thing][k];
        if (id - TOWN_PROP >= a->art && id - TOWN_PROP < a->art + a->many) return k;
    }
    return -1;
}
static const TownArt* art(int id) { return &TOWN_ART[id - TOWN_PROP]; }
// A mark of it, from the middle of its foot. 0: it has none.
static int mark(int id, int which, float* x, float* h) {
    const TownArt* a = art(id);
    const int8_t* at = TOWN_MARKS[a->marks][which];
    if (at[0] == NO_MARK) return 0;
    *x = at[0] + .5f - a->w * .5f;
    *h = a->h - at[1];
    return 1;
}

// How high it is, so far from the middle of its foot.
static float roof(int id, float x) {
    const TownArt* a = art(id);
    const int column = (int)(x + a->w * .5f);
    int row = a->h;
    const Art its = art_of_town(a);
    for (Reading q = reading(&its); next_run(&q);)
        if (column >= q.run.from && column < q.run.to) {
            row = q.run.row;
            break;
        }
    return a->h - row;
}

static void puffs(float x, float z, float h, int white) {
    if (!header_clear()) return;         // none behind the clock, where that is right over his roof
    for (int i = 0; i < 6; i++) {
        float u = turns_of(5500) + i / 6.0f;
        u -= floor_int(u);
        if (screen_y(h + 2 + u * 11, glass.focal / fmaxf(z + LANE_Z - pic.cam_z, 8)) < glass.top) continue;        // he is right before the house
        prop_smoke(x + u * (6 + 13 * u) + sine(u * 1.4f + i * .3f) * u, z, h - 1 + u * 11, white ? 1.1f : .8f, 1, u);
    }
}
// Something of the town, with what its marks say.
static float stands_scale = 1, stands_light = 1;
static void stands(int id, float x, float z, float h) {
    float mx, mh;
    prop_worn = moss();
    prop_put_scaled(id, x, z, h, stands_light, stands_scale);
    prop_worn = 0;
    if (prop_built < 1 || worn() > .5f) return;
    for (int m = MARK_SMOKE; m <= MARK_STEAM; m++)
        if (mark(id, m, &mx, &mh)) puffs(x + (prop_mirrored ? -mx : mx), z + 2, h + mh, m == MARK_STEAM);
}
static void so_far(int id, float x, float z, float h, float built) {
    if (built <= 0) return;
    prop_built = fminf(built, 1);
    stands(id, x, z, h);
    prop_built = 1;
}
// The new one goes up row by row, and what was there comes down from the top.
static void replaced(int was, float was_x, int will, float will_x, float z, float h, float p) {
    so_far(was, was_x, z + 1.5f, h, 1 - (p - .40f) / .45f);
    so_far(will, will_x, z, h, (p - .06f) / .74f);
}
// What stands beside his road: one of a thing, or two of them while the head passes.
static void beside_road(int thing, int which, float x, float z, float h) {
    float p;
    const int k = along_road(x, &p);
    if (p > 0) replaced(look(thing, k, which), x, look(thing, later(k), which), x, z, h, p);
    else stands(look(thing, k, which), x, z, h);
}

// ---- What there is along his road

// What he walks on and what grows beside it is of the age the road has got to there. It turns into the next
// one where nobody sees it: every stretch keeps its age for as long as it can be in the picture.
#define STRETCH 8
#define STRETCHES (HOME_LAP / STRETCH)
static uint8_t street[STRETCHES];
static int street_next;
int town_street(float lx) { return street[wrap_int(floor_int(lx / STRETCH), STRETCHES)]; }
static void street_tick(int all) {
    for (int n = all ? STRETCHES : 8; n; n--) {
        const int i = street_next = (street_next + 1) % STRETCHES;
        const float x = (i + .5f) * STRETCH;
        float p;
        if (!all && !(stage_count == 1 && indoors()) && fabsf(lap_delta(x - lap_x(pic.cam_x))) < 200 * fmaxf(1, glass.wide)) continue;
        const int k = along_road(x, &p);
        street[i] = p > .5f ? later(k) : k;
    }
}
int town_since(int age, float x) {
    float p;
    const int k = along_road(x, &p);
    return (p > .5f ? later(k) : k) >= age;
}
float town_comes(int age, float x, float* left) {
    float p;
    const int k = along_road(x, &p), now = p > 0 && k + 1 == age;
    if (left) *left = now ? clampf(1 - (p - .40f) / .45f, 0, 1) : k < age;
    return now ? clampf((p - .06f) / .74f, 0, 1) : k >= age;
}
float town_clears(int age, float x) {
    const float past_door = (x - DOOR_X) / HOME_LAP, at = ROAD_FROM + (ROAD_TO - ROAD_TAKES - ROAD_FROM) * (past_door - floor_int(past_door));
    return clampf((town.age - (age - 1 + at - ROAD_TAKES)) / ROAD_TAKES, 0, 1);
}
int town_at_work(float x) {
    float p;
    along_road(x, &p);
    return p > 0;
}
const uint8_t* town_path(int k, int ix, int iz) {
    const TownArt* a = art(town_art(TOWN_PATH, k));
    const int below = 1 - iz - a->h, row = below < 0 ? 1 - iz : a->h - 4 + (below & 3), column = wrap_int(ix, a->w);
    const Art its = art_of_town(a);
    Reading q = reading(&its);
    for (q.row = row - 1; next_run(&q) && q.run.row == row;)
        if (column >= q.run.from && column < q.run.to) return its.rgb[q.run.color];
    return 0;
}
void town_mill(float x) {
    float p;
    const int k = along_road(x, &p);
    stands_scale = .95f;
    if (p > 0) replaced(look(TOWN_MILL, k, 0), x, look(TOWN_MILL, later(k), 0), x, 104, 0, p);
    else stands(look(TOWN_MILL, k, 0), x, 104, 0);
    stands_scale = 1;
}
void town_beacon(float x) {
    stands_scale = clampf((glass_ceiling(BEACON_Z, 1) - 1) / 40, .6f, 1);          // on a low glass smaller: its fire is clear of the clock
    beside_road(TOWN_BEACON, 0, x, BEACON_Z, 0);
    stands_scale = 1;
}
void town_well(float x) { beside_road(TOWN_WELL, 0, x, 28, 0); }
void town_rail(float x) { for (int i = -1; i <= 1; i++) beside_road(TOWN_RAIL, i + 1, x + i * 24, 9, 3); }

// Before anybody had lanterns there was a torch at his door and one at the yard.
static int torch_there(int i) { i = wrap_int(i, HOME_LAP / LANTERN_STEP); return i == 1 || i == (FIRE_X + 40) / LANTERN_STEP; }
// And at first a lantern at every other post.
static int no_lamp_yet(int k, int i) { return (k == AGE_17TH || (k == AGE_18TH && (wrap_int(i, HOME_LAP / LANTERN_STEP) & 1))) && !torch_there(i); }
static float lamp_stays(int i) {       // they go out one by one, from the far side of the lap towards his door
    const float far = fabsf(lap_delta(lantern_x(i) - DOOR_X)) / (HOME_LAP / 2);
    return clampf((.40f - .32f * far - worn()) * 25, 0, 1);
}
// From 2026 on a lamp knows that he comes: it goes on before him and out some seconds after him.
static float lamp_near(int i) {
    const float ahead = lap_delta(lantern_x(i) - lap_x(pic.x));
    return ahead > 0 ? clampf((52 - ahead) / 10, 0, 1) : clampf((46 + ahead) / 26, 0, 1);
}
float town_lamp_on(int i, const float** rgb) {
    static const float light[TOWN_AGES][3] = {{1.36f, .62f, .20f}, {1.18f, .80f, .40f}, {.84f, 1.08f, .62f}, {1.20f, .88f, .40f}, {.78f, .98f, 1.22f}, {.42f, 1.10f, .92f}};
    float p;
    const int k = along_road(lantern_x(i), &p);
    *rgb = light[k];
    if (p > 0 || no_lamp_yet(k, i) || port_h(lantern_x(i)) > 0) return 0;
    return lamp_stays(i) * (k == AGE_17TH ? 1 + .12f * sine(turns_of(310)) + .08f * sine(turns_of(173)) : k == AGE_21ST ? 1.3f * lamp_near(i) : k == AGE_22ND ? .8f + .3f * lamp_near(i) : 1);
}
void town_lamp(int i, float x) {
    if (port_h(x) > 0) return;         // none on a quay
    i = wrap_int(i, HOME_LAP / LANTERN_STEP);       // the same one on every lap
    float p;
    const int k = along_road(x, &p), none = no_lamp_yet(k, i);
    prop_dark = lamp_stays(i) < .5f;
    if (p > 0) {
        if (!none) so_far(look(TOWN_LAMP, k, i), x, 12.5f, 0, 1 - (p - .4f) / .45f);
        so_far(look(TOWN_LAMP, later(k), i), x, 11, 0, (p - .06f) / .74f);
    } else if (!none) stands(look(TOWN_LAMP, k, k == AGE_21ST ? lamp_near(i) < .4f : i), x, 11, 0);
    prop_dark = 0;
}

// ---- The small ones

enum { HAMMERS, CARRIES, WAITS, PLANS };
// Their cart, with its near side at x, to the right of that or to the left. Nobody stands or walks
// nearer to it than BY_CART: right in front of its chimney a hard hat would be a top hat.
#define BY_CART 18
static void cart(int site, int age, float x, float z, int right) {
    const int id = look(TOWN_CART, age, 0);
    prop_put_grown(id, x + (right ? .5f : -.5f) * art(id)->w, z, sites[site].things);
}
static int is_noon(void) { return day.hour >= 12 && day.hour < 13; }
// How far number seed is on his way to work: 1 he is there.
static int works_at;
static float arrived(int seed) { return clampf(fminf(town.out, sites[works_at].people) * 1.7f - (seed * 5 % 8) * .1f, 0, 1); }
static float person_grown = 1;
static void one(int thing, int age, int which, float x, float z, float h, int left) {
    if (person_grown <= 0) return;
    const int id = look(thing, age, which);
    prop_lamplit = age >= AGE_OF_LIGHT;   // what they work with there is light, and it shines on them
    prop_mirrored = left;
    if (person_grown < 1) prop_put_grown(id, x + (left ? -3 : 3), z, person_grown);
    else prop_put(id, x + (left ? -3 : 3), z, h, 1);        // he is on the left of his drawing
    prop_mirrored = prop_lamplit = 0;
}
static float hops(int seed) { return 2.2f * fabsf(sine(turns_of(625) + seed * .37f)); }
void town_one(int thing, int age, int which, float x, float z, float h, int hop, int left) {
    person_grown = 1;
    one(thing, age, which, x, z, h + (hop ? 1.4f * hops(hop) : 0), left);
}
// One who has nothing to build: no hat, and an arm up as he jumps.
static void free_one(int age, float x, float z, float h, float hop, int left) { one(TOWN_CREW_FREE, age, hop > 1, x, z, h + hop, left); }
static int glad;
static float come_from = 150;         // where they come from: never past the cart
static void crew(float x, float z, float h, int age, int seed, int what, int left) {
    const float at = arrived(seed);
    if (at <= 0) return;
    if (at < 1) {                      // from the yard, or home to it
        person_grown = fminf(at * 12, 1);          // where he sets out he comes up out of the ground, as all does here
        one(TOWN_CREW_WAIT, age, 0, x + (1 - at) * come_from, z, person_grown < 1 ? 0 : hops(seed), (sites[works_at].on && (town.mends || worked_ms + STAYS_ON_MS > pic.ms)) == (come_from > 0));
        person_grown = 1;
        return;
    }
    if (glad && what != CARRIES) { one(TOWN_CREW_WAIT, age, 0, x, z, h + hops(seed) * 1.4f, left); return; }
    if (is_noon() && what != CARRIES) { one(TOWN_CREW_LUNCH, age, seed, x, z, h, left); return; }
    const float rest = turns_of(25000) + seed * .3f;
    if (what == HAMMERS) one(rest - floor_int(rest) < .82f ? TOWN_CREW : TOWN_CREW_REST, age, seed, x, z, h, left);
    else if (what == CARRIES) one(TOWN_CREW_CARRY, age, seed, x, z, h + hops(seed), left);
    else if (what == PLANS) one(TOWN_FOREMAN, age, 0, x, z, h, left);
    else one(TOWN_CREW_WAIT, age, seed, x, z, h + hops(seed) * (rest * 9 - floor_int(rest * 9) > .9f), left);
}
void town_person(int cheers, float x, float z, int seed, int left) {
    const float rest = turns_of(5200) + seed * .3f;
    free_one(there, x, z, 0, cheers ? hops(seed) : rest - floor_int(rest) > .8f ? hops(seed) * .6f : 0, left);
}
// One in a stand, as small as he looks from the road. up: an arm.
void town_fan(int up, float x, float z, float h, float scale, int left) {
    prop_mirrored = left;
    prop_put_scaled(look(TOWN_CREW_FREE, there, up), x, z, h, 1, scale);
    prop_mirrored = 0;
}
// To and fro between two places: there with something, back without.
static void carrier(float x0, float x1, float z, int age, int seed) {
    float u = turns_of(14300) + seed * .29f;
    u = 2 * (u - floor_int(u));
    const int back = u > 1;
    if (back) u = 2 - u;
    const float x = x0 + (x1 - x0) * ease(u);
    if (arrived(seed) < 1) crew(x, z, 0, age, seed, WAITS, 0);
    else if (back) one(TOWN_CREW_WAIT, age, 0, x, z, hops(seed), x1 > x0);
    else crew(x, z, 0, age, seed, CARRIES, x1 < x0);
}

// ---- Football

void town_goal(float x) {
    beside_road(TOWN_GOAL, 0, x, GOAL_Z, 0);
    if (sites[KEEPER].things <= 0) return;
    // He goes from one hat to the other, and the nearer the ball is the more he jumps.
    float p;
    const float near = clampf(1.6f - fabsf(lap_delta(GOAL_X - lap_x(pic.x))) / 44, 0, 1);
    person_grown = sites[KEEPER].things;
    free_one(along_road(GOAL_X, &p), x + 3 + 7 * sine(turns_of(7800)), GOAL_Z - .5f, 0, hops(2) * near, 1);
    person_grown = 1;
}
void town_stand(float x, float z) {
    static const int8_t seats[5][2] = {{15, 24}, {31, 24}, {8, 31}, {23, 31}, {38, 31}};       // the middle and the row of his feet, SEATS in tools/voxel/town/pitch.py
    const int id = look(TOWN_STAND, AGE_19TH, 0);
    const TownArt* a = art(id);
    stands(id, x, z, 0);
    prop_on = (struct On){a->h, x, z};
    for (int i = 0; i < 5; i++) free_one(AGE_19TH, x + seats[i][0] + 1 - a->w * .5f, z - (i < 2 ? .3f : .6f), a->h - 1 - seats[i][1], (i < 2 ? .3f : .8f) * hops(i), 0);
    prop_on.high = 0;
}

// The billboard for Opus 5.6: the board, and the name painted on it.
void town_board(float x, float z, float h) {
    for (int i = 0; i < 2; i++) {
        const int thing = i ? TOWN_BILLBOARD_NAME : TOWN_BILLBOARD;
        const float far = distance_light(LANE_Z + z);
        stands_light = i ? 1 / far : .5f + .5f / far;          // it is to be read from his path
        beside_road(thing, 0, x, z - .1f * i, h);
    }
    stands_light = 1;
}

// ---- His house, the sign and what is around them

#define HOUSE_Z HOUSE_AT
#define SIGN_Z 11
// The front of a house with the middle of its door at x: that is half a cell further than the mark says, for it is an even
// number of cells wide.
static float front_x(int id, float door) { return door + art(id)->w * .5f - TOWN_MARKS[art(id)->marks][MARK_DOOR][0]; }
int town_front(const House* h, uint8_t hole[4]) {
    float p;
    const int id = look(h->front, house_site(h, &p), 0), middle = TOWN_MARKS[art(id)->marks][MARK_DOOR][0];
    hole[0] = middle - 9;
    hole[1] = middle + 9;
    hole[2] = art(id)->h - 20;
    hole[3] = art(id)->h;
    return id;
}
// It goes up row by row, and where he goes in it has none of its wall. door: the middle of that, x of this lap.
static void front_put(const House* h, int id, float door, float z, float built) {
    if (built >= 1) prop_hole = door_hole(h);
    so_far(id, front_x(id, door), z, 0, built);
    prop_hole = 0;
}
// To the right of where he waves, over his head, and all of the number on the glass.
// Where that is too low it hangs further off and is smaller.
static float sign_scale = 1;
static float sign_x(int id, float door) {
    char says[SIGN_ROOM];
    float x, h;
    const float half = (glass.right - glass.left) * .5f * (LANE_Z + SIGN_Z) / glass.focal, room = glass_ceiling(SIGN_Z, 1), number = fminf((town_sign(says, &told) * 4 - 1) * SIGN_DOT, SIGN_W - 4) * .5f + 1.5f;
    sign_scale = clampf(room / 28, .6f, 1);
    const float middle = sign_scale < .97f ? 34 : fminf(16, half - number);
    return door + GREETS_X - DOOR_X + middle - (mark(id, MARK_TEXT, &x, &h) ? (x + SIGN_W * .5f) * sign_scale : 0);
}
// Where the ivy goes on each house, in columns of its drawing: up the wall and how high, and down from which row. Never over the
// door or a window. Hangers come one after the other and get longer.
static const struct { int8_t climb[2][2], hang[3][3]; } IVY_ON[TOWN_AGES] = {
    {{{22, 16}, {88, 9}}, {{38, 12, 3}, {52, 18, 1}, {87, 14, 1}}},
    {{{8, 22}, {88, 24}}, {{9, 25, 3}, {86, 25, 3}, {62, 25, 1}}},
    {{{57, 24}, {93, 11}}, {{57, 18, 2}, {39, 18, 2}, {84, 18, 2}}},
    {{{57, 26}, {86, 17}}, {{29, 13, 3}, {64, 13, 2}, {92, 13, 1}}},
    {{{90, 24}, {57, 12}}, {{60, 6, 3}, {94, 28, 2}, {4, 24, 3}}},
    {{{57, 10}, {85, 10}}, {{20, 38, 2}, {92, 20, 3}, {45, 41, 1}}},
};
static void ivy(int k, int id, float x) {
    const TownArt* a = art(id);
    for (int i = 0; i < 2; i++) {
        const int8_t* c = IVY_ON[k].climb[i];
        const float up = clampf((worn() - .28f - .10f * i) * 1.9f, 0, 1) * c[1];
        prop_built = up / art(look(TOWN_IVY, k, 0))->h;
        if (up >= 2) prop_put(look(TOWN_IVY, k, 0), x + c[0] + .5f - a->w * .5f, HOUSE_Z - .6f, 0, 1);
    }
    prop_built = 1;
    for (int i = 0; i < 3; i++) {
        const int8_t* c = IVY_ON[k].hang[i];
        const int length = (int)fminf((worn() - .34f - .09f * i) * 8 + 1, c[2]);
        if (worn() > .34f + .09f * i) {
            const int g = look(TOWN_IVY, k, length);
            prop_built = fminf((worn() - .34f - .09f * i) * 20, 1);
            prop_put(g, x + c[0] + .5f - a->w * .5f, HOUSE_Z - .8f, a->h - c[1] - art(g)->h, 1);
        }
    }
    prop_built = 1;
}
// How much there is of what hangs on his door: he takes it in before they build.
float house_wreath(void) {
    float p;
    house_site(&HOUSES[HIS_HOUSE], &p);
    return p > 0 ? clampf(fmaxf(1 - p / .05f, (p - .92f) / .06f), 0, 1) : 1;
}
// One thing on a roof besides the smoke: the bough for a while, or who lives there.
static void on_his_roof(int id, int age, float x) {
    float mx, mh;
    if (sites[GOAT].things > 0 && mark(id, MARK_TOP, &mx, &mh)) {
        prop_built = sites[GOAT].things;
        prop_put(look(TOWN_GOAT, age, 0), x + mx, HOUSE_Z + 1, mh - 1, 1);
    }
    if (sites[BOUGH].things > 0) {
        prop_built = sites[BOUGH].things;
        prop_put(look(TOWN_BOUGH, age, 0), x + 4, HOUSE_Z + 1, roof(id, 4) - 1, 1);
    }
    prop_built = 1;
}
// Who builds it, or mends it.
#define SCAFFOLD 1.6f                  // the drawing is 60 wide, and his house 96
static void his_builders(float door, int age, float x, float high) {
    const int builds = sites[AT_HOUSE].people >= sites[MENDING].people;
    works_at = builds ? AT_HOUSE : MENDING;
    prop_built = fmaxf(sites[AT_HOUSE].things, sites[MENDING].things);
    if (prop_built > 0) prop_put_scaled(look(TOWN_SCAFFOLD, age, 0), x, HOUSE_Z - 1, 0, .94f, SCAFFOLD);
    prop_built = 1;
    if (sites[works_at].people <= 0) return;
    const float up = high < 13 * SCAFFOLD || (!sites[AT_HOUSE].on && !sites[MENDING].on) ? 0 : 12 * SCAFFOLD;
    if (builds) come_from = -150;
    crew(x - 14 * SCAFFOLD, HOUSE_Z - 2, up, age, 1, HAMMERS, 0);
    crew(x + 13 * SCAFFOLD, HOUSE_Z - 2, up, age, 2, HAMMERS, 1);
    crew(x - 34, 40, 0, age, 0, PLANS, 0);
    carrier(builds ? door + 76 - BY_CART : door + 70, x + 18, 40, age, 4);
    if (builds) crew(x + 36, 47, 0, age, 3, HAMMERS, 1);
    come_from = 150;
    if (sites[AT_HOUSE].things > 0) cart(AT_HOUSE, age, door + 76, 46, 1);
}
static void his_house(float door) {
    float p;
    const int k = house_site(&HOUSES[HIS_HOUSE], &p), next = later(k);
    const int was = look(TOWN_FRONT, k, 0), will = look(TOWN_FRONT, next, 0);
    prop_dark = night.lights_out > 0 ? 2 : worn() > .60f;
    prop_lit = (const uint8_t*)TOWN_MARKS[art(was)->marks][MARK_WINDOW];       // and up to MARK_WINDOW_END: one window stays lit however long nobody comes
    door += DOOR_AT - DOOR_X;
    const float x = front_x(was, door);
    his_builders(door, p > 0 ? next : k, p > 0 ? front_x(will, door) : x, p > 0 ? (p - .06f) / .74f * art(will)->h : 99);
    if (p > 0) {
        if (!cat_in()) so_far(look(TOWN_CAT_OUT, k, 0), x, HOUSE_Z + 1.4f, 0, 1 - (p - .34f) / .06f);          // she goes when it begins to come down
        replaced(was, x, will, front_x(will, door), HOUSE_Z, 0, p);
        prop_dark = 0;
        prop_lit = 0;
        on_his_roof(was, k, x);
        return;
    }
    front_put(&HOUSES[HIS_HOUSE], was, door, HOUSE_Z, 1);
    if (!cat_in()) prop_put(look(TOWN_CAT_OUT, k, 0), x, HOUSE_Z - .05f, 0, 1);
    prop_lit = 0;
    prop_dark = 0;
    on_his_roof(was, k, x);
    if (worn() > .28f) ivy(k, was, x); // green comes up from the ground
}
static void his_sign(float door) {
    float p;
    const int k = town_site(SIGN_FROM, SIGN_TO, &p), next = later(k), was = look(TOWN_SIGN, k, 0);
    works_at = AT_SIGN;
    if (sites[AT_SIGN].people > 0) {
        const int age = p > 0 ? next : k;
        const float x = sign_x(look(TOWN_SIGN, age, 0), door);
        crew(x + 30, SIGN_Z + 10, 0, age, 5, HAMMERS, 1);
        crew(x + 6, SIGN_Z + 12, 0, age, 6, HAMMERS, 0);
        crew(x + 44, SIGN_Z + 14, 0, age, 0, PLANS, 1);
    }
    if (p > 0) {
        // The new one goes up right behind the old one, which has the number until that has it.
        const int will = look(TOWN_SIGN, next, 0);
        const float x = sign_x(will, door), was_x = sign_x(was, door);
        stands_scale = sign_scale;
        so_far(will, x, SIGN_Z + 1.5f, 0, p / .6f);
        so_far(was, was_x, SIGN_Z, 0, 1 - (p - .65f) / .3f);
        stands_scale = 1;
    } else {
        const float x = sign_x(was, door);
        stands_scale = sign_scale;
        stands(was, x, SIGN_Z, 0);
        stands_scale = 1;
    }
}
// In winter it is another: what was in it goes under the snow, and the other comes up.
static void his_garden(float x) {
    float p;
    const float white = snow_at(x, 44), there = ease(fabsf(2 * white - 1));
    const int thing = white < .5f ? TOWN_YARD : TOWN_YARD_WINTER, k = along_road(x, &p);
    if (p > 0 || there >= 1) beside_road(thing, 0, x, 44, 0);
    else prop_put_grown(look(thing, k, 0), x, 44, there);
}
void town_home(float door, float t) {
    float p;
    (void)t;
    his_house(door);
    his_sign(door);
    his_garden(door - 44);
    const float w = worn();
    if (w > .10f) for (int i = 0; i < 3; i++) prop_put_grown(look(TOWN_WEEDS, 0, 0), door - 7 - i * 6, 36 - i * 9, clampf((w - .10f - .03f * i) * 12, 0, 1));       // in the joints of the garden path
    if (w > .60f) prop_put_grown(look(TOWN_WEEDS, 0, 3), door - 18, 28, clampf((w - .60f) * 3.4f, .3f, 1));       // a sapling in the garden path
    if (w > .42f) prop_put_grown(look(TOWN_WEEDS, 0, 2), door - 11, 18, clampf((w - .42f) * 5, .3f, 1));
    if (w > .30f) prop_put_grown(look(TOWN_WEEDS, 0, 1), door + 22, 26, clampf((w - .30f) * 5, .3f, 1));
    const int k = along_road(DOOR_X + 46, &p), letters = worn() < .12f ? 0 : (int)fminf(1 + (worn() - .12f) * 5, 4);
    // Under the sign: where he waves he hides neither it nor his door. A sign of light has its own light there: beside that.
#define POST_X(age) ((age) == AGE_22ND ? 63 : 46)
    const float post = door + POST_X(k);
    if (p > 0) replaced(look(TOWN_POST, k, 0), post, look(TOWN_POST, later(k), 0), door + POST_X(later(k)), 11, 0, p);
    else stands(look(TOWN_POST, k, 0), post, 11, 0);
    if (w > .45f) {                    // nobody fetches the mail, so somebody has moved in, right on top
        static const int8_t top[TOWN_AGES] = {6, 12, 11, 8, 10, 9};
        prop_built = clampf((w - .45f) * 12, 0, 1);
        prop_put(look(TOWN_NEST, k, day.night > .5f ? 2 : (int)(turns_of(5100) * 3) % 3 == 2), post, 10.5f, top[k], 1);
        prop_built = 1;
    }
    if (letters) prop_put_grown(look(TOWN_LETTERS, k, letters - 1), post + 9, 10, clampf((w - .12f) * 16, 0, 1));
    for (int i = 0; i < 3; i++) {      // it falls down, one piece at a time
        if (i && town_street(KICK_X) >= AGE_19TH) break;            // then the pitch begins there
        const float x = door + 74 + i * 24, down = clampf((w - .38f - .14f * i) * 10, 0, 1);
        if (down <= 0) { beside_road(TOWN_FENCE, i, x, 15, 0); continue; }
        const int age = along_road(x, &p);
        so_far(look(TOWN_FENCE, age, i), x, 15, 0, 1 - down);
        prop_put_grown(look(TOWN_FENCE_DOWN, age, i), x, 14.5f, down);
    }
    if (sites[STAYED].things > 0) {    // one of them has stayed, and is glad to see him
        const float x = door + 58;
        person_grown = sites[STAYED].things;
        one(TOWN_CREW_STAYED, k, 0, x, 19, fabsf(lap_delta(DOOR_X + 58 - lap_x(pic.x))) < 44 ? hops(3) * 1.4f : 0, 1);
        person_grown = 1;
    }
}

// ---- The yard at the camp: their house, a bench, and their hats on the pegs

// A tent and a hut. From the 19th century on it is as large as his, and at night one
// hears where they are: then it is the club, and never dark but when all have left.
static void their_house(int k, int hats, float fire, float behind, float built, int dark) {
    const int club = k >= HOUSES[THEIR_HOUSE].since, id = look(club ? HOUSES[THEIR_HOUSE].front : TOWN_YARD_HOUSE, k, hats);
    prop_dark = club ? left_empty() : dark;
    if (club) front_put(&HOUSES[THEIR_HOUSE], id, fire + CLUB_AT - FIRE_X, HOUSE_AT + behind, built);
    else so_far(id, fire - 55, 34 + behind, 0, built);
    prop_dark = 0;
}
void town_yard(float fire) {
    float p;
    const int k = house_site(&HOUSES[THEIR_HOUSE], &p), next = later(k), left = left_empty();
    const float in = office_in();      // a case
    const int home = (int)(4 * (1 - town.out) + .5f), late = day.hour >= 23.5f || day.hour < 6;
    const float x = fire - 55;
    their_house(k, home, fire, p > 0 ? 1.5f : 0, p > 0 ? 1 - (p - .40f) / .45f : 1, left || late || (home < 1 && day.night > .3f));
    if (p > 0) their_house(next, 0, fire, 0, (p - .06f) / .74f, left);
    if (in > 0 && office_case() == A_CASE)             // tape across their door
        prop_put_grown(town_look(TOWN_CASE_TAPE, k), fire + CLUB_AT - FIRE_X, HOUSE_AT - 2, in - clampf((player_deep(pic.ms) - (HOUSE_AT - 34)) / 12, 0, 1));          // he takes it down as he goes in
    works_at = AT_YARD;
    const int builds = p > 0 ? next : k, wall = builds >= HOUSES[THEIR_HOUSE].since ? HOUSE_AT - 2 : 32;
    if (sites[AT_YARD].people > 0) {
        crew(x - 22, wall, 0, builds, 1, HAMMERS, 0);
        crew(x + 24, wall, 0, builds, 2, HAMMERS, 1);
    }
    if (sites[AT_YARD].things > 0) cart(AT_YARD, builds, x - 22 - BY_CART, 40, 0);
    beside_road(TOWN_YARD_BENCH, 0, x + 28, 26, 0);
    // Three come out of it and dance behind the fire, to its left and to its right. Nobody before it: it is what they dance round.
    for (int i = 0; i < 3; i++) {
        const float at = clampf(sites[DANCERS].people * 1.6f - .3f * i, 0, 1), turn = turns_of(9200) + i / 3.0f, on = ease(at);
        if (at <= 0) continue;
        person_grown = fminf(at * 12, 1);
        free_one(k, x + 5 + (53 + 17 * sine(turn)) * on, 31 + (-3 - 7 * sine(turn + .25f)) * on, 0, hops(2 * i) * 1.3f, at < 1 ? !sites[DANCERS].on : sine(turn + .25f) < 0);
    }
    person_grown = 1;
    // The evening is theirs.
    person_grown = fminf(sites[BENCH].things, clampf(4 * (1 - town.out) - .4f, 0, 1));
    one(TOWN_CREW_LUNCH, k, 0, x + 23, 25, 0, 0);
    person_grown = fminf(sites[BENCH].things, clampf(4 * (1 - town.out) - 2.4f, 0, 1));
    one(TOWN_CREW_LUNCH, k, 1, x + 36, 25, 0, 1);
    person_grown = 1;
}

// ---- All that isn't in one place

static void upkeep(float cx) {
    float p;
    if (sites[UPKEEP].things <= 0 && sites[UPKEEP].people <= 0) return;
    const float at = KEEPS[keep].x, x = on_this_lap(at, cx), aside = KEEPS[keep].aside, z = KEEPS[keep].z;
    if (!in_sight(x - cx, sites[UPKEEP].people < 1 || town.out < 1 ? 300 : 150)) return;           // some may be on their way
    const int age = along_road(at, &p);
    works_at = UPKEEP;
    glad = fabsf(lap_delta(at - lap_x(pic.x))) < 34;       // to see him
    come_from = -150;
    crew(x - aside, z, 0, age, 1, HAMMERS, 0);
    crew(x + aside, z + 2, 0, age, 2, HAMMERS, 1);
    crew(x + aside + 15, 20, 0, age, 0, PLANS, 1);
    come_from = 150;
    if (sites[UPKEEP].people > 0) carrier(x + 46, x + aside + 26, 27, age, 3);
    cart(UPKEEP, age, x - aside - BY_CART, 30, 0);
    glad = 0;
}
// The head of the new road: here the old age ends and the next one begins.
static void road_head(float cx) {
    float at, water;
    road_head_at(&at, &water);
    if (sites[AT_ROAD].people <= 0 && sites[ROAD_RIGHT].things <= 0 && sites[ROAD_LEFT].things <= 0) return;
    const float x = on_this_lap(at, cx);
    const int next = later(floor_int(town.age));
    works_at = AT_ROAD;
    come_from = water > -160 && water < 0 ? 150 : -150;
    crew(x - 26, 13, 0, next, 1, HAMMERS, 0);
    crew(x - 6, 16, 0, next, 2, HAMMERS, 0);
    crew(x + 12, 21, 0, next, 0, PLANS, 1);
    come_from = 150;
    if (sites[ROAD_LEFT].things > 0) cart(ROAD_LEFT, next, x - 26 - BY_CART, 30, 0);          // not into the pond
    works_at = ROAD_RIGHT;
    if (sites[ROAD_RIGHT].people > 0) carrier(x + 34, x - 16, 25, next, 3);
    if (sites[ROAD_RIGHT].things > 0) cart(ROAD_RIGHT, next, x + 34 + BY_CART, 30, 1);
}
// What goes by behind the fields now and then, once this way and once that.
#define LANE_FAR 84                    // on a lane of their own, behind the pond
int town_lane(float z) { return z >= LANE_FAR - 4 && z < LANE_FAR + 4; }
static void passer(float cx, float t) {
    float p;
    const int n = floor_int(t / PASSES), left = n & 1, age = along_road(cx, &p);
    const float u = t / PASSES - n, x = cx + (left ? 1 - 2 * u : 2 * u - 1) * PASSER_FROM;
    if (!passes || !header_clear()) return;
    prop_mirrored = left;
    stands(look(TOWN_PASSER, age, 0), x, LANE_FAR - 1, age == AGE_22ND ? 9 + sine(t / 3) : 0);
    prop_mirrored = 0;
}
void town_props(float cx, float t) {
    road_head(cx);
    upkeep(cx);
    passer(cx, t);
    const float wild = clampf((worn() - .05f) * 2.6f, 0, 1);
    if (wild <= 0) return;
    float p;
    const int k = along_road(cx, &p);
    ALONG(i, cx, 56, 10) {             // weeds on his path, where nobody walks but he
        const uint32_t q = hash3(wrap_int(i, HOME_LAP / 10), 3, 123);
        if ((q & 255) > wild * 200) continue;
        const float z = -6 + (int)(q >> 16 & 15) * .9f;        // the high ones never before him
        prop_put_grown(look(TOWN_WEEDS, k, (q >> 8 & 63) < 26 && worn() > .55f && z > 3 ? 2 : (q >> 8 & 63) < 38 && worn() > .3f ? 1 : 0), i * 10 + (int)(q >> 12 & 7), z, clampf((wild * 200 - (q & 255)) * .08f, .5f, 1));
    }
}
