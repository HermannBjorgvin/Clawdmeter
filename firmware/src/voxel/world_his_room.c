// His own house, inside: one room, six times (tools/voxel/town/rooms.py has what stands
// there). A window, a wall full of ideas, a bench, and what he has begun and not
// finished. How much of it lies about is how much of the week is used: after the reset
// he has tidied up. It is as it was when he came in, for as long as he is there.
// What he does in there, one thing after the other: room_first and room_next.
#include "world_rhythm.h"
#include "world_room.h"
#include "world_shapes.h"

#include <string.h>

#define UNKNOWN_MESS 40                // percent: nobody has said how much of the week is used

static const Room ROOMS[TOWN_AGES] = {
    [AGE_17TH] = {EARTH, {{126, 98, 66}, {112, 86, 58}}, {{196, 170, 96}, {166, 138, 74}, {214, 190, 118}}, {176, 140, 92},
        {{0, 2, {120, 92, 62}}, {31, 33, {86, 56, 36}}, {33, 43, {150, 124, 66}}}, {{132, 108, 58}, {86, 56, 36}}, {120, 114, 108}, {88, 84, 82}, 3,
        {{150, 112, 70}, {196, 170, 96}, {112, 104, 96}, {206, 190, 150}},
        {-28, -14, 15, 28, 0, {86, 56, 36}}, {33, 14, {1.10f, .66f, .28f}, .16f},
        {{{206, 190, 150}, {186, 166, 124}, {196, 178, 136}}, {66, 54, 46}, 8, 8, 3, 1, 0}},
    [AGE_18TH] = {BOARDS, {{156, 116, 76}, {138, 100, 64}}, {{76, 100, 138}, {216, 200, 168}, {58, 78, 114}}, {226, 216, 194},
        {{0, 11, {52, 96, 116}}, {11, 13, {98, 66, 42}}, {38, 41, {98, 66, 42}}}, {{214, 202, 178}, {98, 66, 42}}, {146, 102, 64}, {108, 74, 46}, 11,
        {{146, 54, 48}, {58, 96, 78}, {214, 196, 152}, {104, 76, 56}},
        {-32, -11, 15, 34, TWO_UPRIGHTS | CROSSBAR, {244, 242, 234}}, {23, 34, {1.16f, .82f, .44f}, .07f},
        {{{240, 226, 188}, {224, 206, 164}, {232, 216, 176}}, {84, 62, 60}, 6, 8, 4, 2, 0}},
    [AGE_19TH] = {BOARDS, {{112, 74, 50}, {98, 62, 42}}, {{146, 40, 44}, {206, 160, 78}, {182, 72, 60}}, {74, 108, 90},
        {{0, 12, {92, 54, 36}}, {12, 14, {214, 170, 80}}, {37, 38, {214, 170, 80}}, {38, 43, {58, 84, 72}}}, {{58, 84, 72}, {150, 112, 50}}, {118, 66, 46}, {88, 48, 36}, 11,
        {{120, 52, 46}, {62, 66, 84}, {214, 170, 80}, {212, 196, 154}},
        {-31, -12, 15, 35, UPRIGHT | CROSSBAR, {240, 234, 220}}, {30, 34, {1.04f, 1.02f, .66f}, .02f},
        {{{52, 92, 160}, {44, 78, 140}, {60, 104, 172}}, {214, 228, 250}, 8, 8, 3, 2, 0}},
    [AGE_20TH] = {CHECKS, {{226, 218, 190}, {150, 200, 182}}, {{60, 130, 130}, {244, 236, 208}, {84, 154, 150}}, {244, 236, 208},
        {{0, 14, {168, 220, 200}}, {14, 15, {176, 180, 188}}}, {{232, 222, 194}, {168, 220, 200}}, {236, 228, 206}, {176, 180, 188}, 11,
        {{168, 220, 200}, {244, 236, 208}, {70, 74, 86}, {226, 120, 110}},
        {-33, -10, 17, 35, BLIND, {244, 242, 234}}, {24, 34, {.90f, .74f, .48f}, 0},
        {{{232, 240, 220}, {244, 236, 208}, {224, 232, 240}}, {214, 54, 46}, 7, 8, 3, 2, 0}},
    [AGE_21ST] = {PALE_BOARDS, {{206, 184, 150}, {194, 172, 138}}, {{150, 156, 164}, {120, 126, 136}, {176, 182, 190}}, {236, 236, 230},
        {{0, 1, {52, 56, 64}}}, {{222, 222, 216}, {52, 56, 64}}, {236, 236, 232}, {70, 74, 86}, 11,
        {{190, 150, 104}, {236, 236, 232}, {70, 74, 86}, {96, 140, 170}},
        {-34, -10, 9, 36, 0, {52, 56, 64}}, {28, 32, {.68f, .72f, .80f}, 0},
        {{{255, 226, 110}, {255, 150, 180}, {150, 200, 240}}, {120, 100, 70}, 5, 5, 5, 3, 0}},
    [AGE_22ND] = {PEARL, {{206, 204, 222}, {190, 188, 208}}, {{96, 160, 90}, {120, 190, 110}, {70, 130, 76}}, {226, 222, 236},
        {{0, 1, {120, 236, 250}}, {40, 43, {96, 160, 90}}}, {{212, 208, 226}, {120, 236, 250}}, {236, 232, 244}, {206, 204, 222}, 11,
        {{236, 232, 244}, {120, 236, 250}, {96, 160, 90}, {190, 170, 230}},
        {-33, -11, 14, 35, 0, {120, 236, 250}}, {33, 18, {.42f, .74f, .64f}, 0},
        {{{120, 236, 250}, {150, 255, 200}, {200, 250, 255}}, {44, 96, 120}, 7, 7, 3, 2, 1}},
};
// ---- What he does there. He comes in, and goes from one thing to the next; then he is off again

static struct {
    float mess;                        // 0 to 1, as it was when he came in
    int visit;
    struct { int8_t x; uint8_t act; uint8_t s; } todo[10];       // so far from the middle he does it, and for so many seconds he only stands there and looks
    int count, at;
    int quiet;                         // nobody worked when he came in: he goes when somebody does
    float aside;                       // 0 to 1: the camera makes room for his abacus
} his;
static struct {                        // over his abacus
    int sleeps, breaths;               // so many so far, and of this one
    int longer;                        // so many times more the key that is up
    int stirred;                       // how he did last
    float stirs;                       // ms into his sleep: the next time
} asleep;
static int known_week = UNKNOWN_MESS;
// There is one cat. She sits in the window outside, or she is in here with him: that is
// settled while the house is out of the picture. due: he will want to go home.
static struct { int in, settled; } cat;
int cat_in(void) { return cat.in; }
void room_street(int due) {
    if (cat.settled && !nobody_sees(DOOR_AT)) return;
    cat.settled = 1;
    cat.in = due;
}
void room_reset(void) {
    memset(&his, 0, sizeof(his));
    memset(&asleep, 0, sizeof(asleep));
    memset(&cat, 0, sizeof(cat));
    known_week = UNKNOWN_MESS;
}
void room_arrive(void) {
    if (!(told.none & 2) && told.used[1] >= 0) known_week = told.used[1];
    his.mess = clampf(known_week * .01f, 0, 1);
    his.at = his.count = 0;
    his.visit++;
    his.quiet = !day.busy;
}
// What he sits down to of an evening, and late at night. NOT_YET: nobody has drawn him at an adding machine, and until
// then he plays his tune, or he goes over his sheets.
#define NOT_YET 0xff
static const uint8_t SITS_AT[TOWN_AGES][2] = {
    [AGE_17TH] = {ACT_FINDS, ACT_DOZES}, [AGE_18TH] = {ACT_FINDS, ACT_DOZES}, [AGE_19TH] = {ACT_FINDS, ACT_DOZES},        // his abacus
    [AGE_20TH] = {NOT_YET, NOT_YET},
    [AGE_21ST] = {ACT_TINKER, ACT_TINKER}, [AGE_22ND] = {ACT_TINKER, ACT_TINKER},          // his laptop
};
static int late_at_night(void) { return hour_of_day() >= 22 || hour_of_day() < 5; }
#define AT_SHEETS (-17)                // there he stands to the left of them, and points
static void then(int x, int act) {
    his.todo[his.count].x = (int8_t)x;
    his.todo[his.count].s = 0;
    his.todo[his.count++].act = (uint8_t)act;
}
static void looks(int x, float s) {
    then(x, ACT_PAUSE);
    his.todo[his.count - 1].s = (uint8_t)s;
}
float rhythm_room_lot(int act) { return rand01(his.visit * 16 + his.at, act, vg_seed + 216); }
#define AT_WINDOW (-21)
// It is late, and he stays: from the window to his kettle, to what he sits down to, and back.
static void a_night(void) {
    const int sits = SITS_AT[town_inside(HIS_HOUSE)][1];
    his.count = his.at = 0;
    his.visit++;
    looks(AT_WINDOW, 20 + 25 * rhythm_room_lot(1));
    if (sits != NOT_YET) then(-9, sits); else then(AT_SHEETS, ACT_IDEA);
    looks(rhythm_room_lot(2) < .5f ? 9 : 0, 25 + 35 * rhythm_room_lot(3));
    if (rhythm_room_lot(4) < .3f) then(11, ACT_IDEA);
}
// Somebody works again: whatever he was up to at home, he goes. Quickly, as when he is called.
int room_over(void) { return vg_seed && his.quiet && day.busy && stage_top()->place == PLACE_ROOM; }
// act: what he set out for. By himself that is ACT_IDEA, and there is more to it: worked out once a visit.
int room_first(int act) {
    if (act != ACT_IDEA || his.count) return act;      // sent for something, or he has just walked to it
    const int chance = hash3(his.visit, town_inside(HIS_HOUSE), vg_seed + 215) & 15, late = day.night > .5f;
    his.count = his.at = 0;
    if (vg_seed) {
        rhythm_stays_in(world_now());
        looks(0, 0);                   // home. He looks round
    }
    if (rhythm_stays(world_now())) {
        a_night();
        return room_next();
    }
    if (his.mess >= .8f) then(-10, ACT_SQUEEZE);       // sideways, between the heaps
    then(11, ACT_IDEA);                // it boils over there, and he has seen it
    const int sits = SITS_AT[town_inside(HIS_HOUSE)][late_at_night()];
    if (sits != NOT_YET && (late || !(chance & 3))) then(-9, sits);
    else if (chance & 1 || (late && chance & 2)) then(-9, ACT_PRACTISE);
    else if (chance & 2) then(-9, ACT_JIG);
    else then(AT_SHEETS, ACT_IDEA);
    if (vg_seed) {                     // and another thing, and it has to be thought about first
        const int last = his.todo[his.count - 1].act;
        looks(chance & 4 ? AT_WINDOW : 4, 2);
        if (last != ACT_PRACTISE && !late && chance & 8) then(-9, ACT_PRACTISE);
        else if (last == ACT_IDEA) then(-9, sits != NOT_YET ? sits : ACT_JIG);
        else then(AT_SHEETS, ACT_IDEA);
    }
    if (chance >= 6) then(0, ACT_WORKED);
    return room_next();
}
// The next of it: ACT_ROAM: he walks there first, -1: that was all.
int room_next(void) {
    if (room_over()) his.at = his.count;
    if (his.at >= his.count) {
        if (!rhythm_stays(world_now())) return -1;
        a_night();
    }
    if (his.todo[his.at].act == ACT_PAUSE) rhythm_stands(his.todo[his.at].s * 1000.0f);
    const float x = stage_top()->arrival - stage_top()->base + his.todo[his.at].x;
    const int act = his.todo[his.at++].act;
    if (fabsf(x - player.x) < 3) return act;
    walk_to(x, player.deep);
    walk_then(act);
    return ACT_ROAM;
}

// He was called away from that one: it is the next again.
void room_again(void) { if (his.at > 0) his.at--; }
int room_goes_on(void) { return his.count ? room_next() : room_first(ACT_IDEA); }

// He is going out: into the middle first, where the hall is behind us. 0: there he is.
int room_middle(int next) {
    const float x = stage_top()->arrival - stage_top()->base;
    if (!door_leads_out() || fabsf(x - player.x) < 1.5f) return 0;
    walk_to(x, player.deep);
    walk_then(next);
    return 1;
}

// ---- At his abacus (tools/voxel/moves/abacus.py)

static const Holds* holds_at(int key) { return &HOLDS[key - ACTS[ACT_FINDS].in]; }
static inline int counts(void) { return player.act == ACT_FINDS || player.act == ACT_DOZES; }
// He is needed, or on his way to the meters: the key he puts it away with, -1: something is in the air, and he with it.
int abacus_lets_go(void) {
    if (!(call_pending || change.hurry > 0 || room_over()) || !counts()) return -1;
    const int away = holds_at(player.key)->away;
    return away ? ACTS[ACT_AWAY].loop + away - 1 : -1;
}
// Something of it is in the air, or he is putting it away: when he is called that has to be quick.
int abacus_in_hand(void) { return counts() || player.act == ACT_AWAY; }
// The same while the camera goes on without him (world_change_corner.c), a drawing for each picture: the key of the i-th after
// the key from, -1: nothing is left in his hands. What is in the air comes down first, and he with it.
int abacus_stows(int from, int i) {
    const int way = ACTS[ACT_AWAY].loop;
    int k = from;
    do {
        const int away = holds_at(k)->away;
        if (k >= way ? KEYS[k].flags & KEY_MAY_STOP : !away && KEYS[k + 1].anim != ANIM_COUNTING) return -1;
        k = k < way && away ? way + away - 1 : k + 1;
    } while (i-- > 0);
    return k;
}
// Asleep over it, for minutes: every breath takes its own time, and now and then he stirs, never the same way twice running.
#define AS_DRAWN 2                     // breaths: then he sleeps deeper, and they are slower
static float sleep_lot(int what) { return rand01(asleep.sleeps * 64 + asleep.breaths, what, vg_seed + 217); }
void abacus_nods_off(void) {
    asleep.sleeps++;
    asleep.breaths = asleep.longer = 0;
    asleep.stirs = 20000 + 24000 * sleep_lot(0);
}
int abacus_sleeps(float t) {
    const int first = ACTS[ACT_DOZES].loop, at = player.key - first, half = SLEEP_PARTS[1] / 2;
    int part = 0;
    while (at >= SLEEP_PARTS[part + 1]) part++;
    if (part == 0 && at % half == 0) asleep.longer = asleep.breaths < AS_DRAWN ? 0 : 1 + (int)(sleep_lot(1 + at) * 3.99f);
    if (part == 0 && at % half == 1 && asleep.longer > 0) {
        asleep.longer--;
        return player.key;
    }
    if (at + 1 < SLEEP_PARTS[part + 1]) return player.key + 1;
    if (part == 0) asleep.breaths++;
    const float slept = t - player.loop_ms;
    if (part || slept < asleep.stirs) return first;
    asleep.stirs = slept + 20000 + 38000 * sleep_lot(20);
    asleep.stirred = (asleep.stirred + 1 + (int)(sleep_lot(21) * (N_STIRS - 1.01f))) % N_STIRS;
    return first + SLEEP_PARTS[1 + asleep.stirred];
}
// The camera goes a little further than he is, so that he and his abacus are in the middle together: a narrow glass
// would cut it off. In cells, and how fast.
#define BESIDE_HIM 8
float abacus_leads(float* speed) {
    const float before = ease(his.aside);
    his.aside = toward(his.aside, counts() && KEYS[player.key].anim == ANIM_COUNTING, TICK / 1300);
    const float now = ease(his.aside);
    *speed = -BESIDE_HIM * (now - before) / (TICK * .001f);
    return -BESIDE_HIM * now;
}
// What is with him in the drawing that is up, 0: nothing.
const Holds* abacus_with_him(void) {
    return pic.anim != ANIM_COUNTING ? 0 : holds_at(change.him > 0 ? change.him_key : player.key);
}

// ---- What he has begun, on the floor

// Stacks of what he has begun. In front, to either side of where we look in, and along the
// foot of the back wall. There are more of them, and higher, the more of the week is used.
// His way through stays free.
static int heap(float dx, float z, int ix, int iz) {
    const float mess = his.mess, ax = fabsf(dx);
    if (mess < .06f || (z < 10 && z > -9 && ax < 30) || z < -34 || z >= BACK) return 0;
    const float front = hypotf((ax - 52) / (4 + 32 * mess), (z + 16) / (3 + 11 * mess));
    const float back = dx < 17 && z > 34 - 6 * mess ? 1.05f - 1.1f * mess + .2f * fabsf(dx + 24) / 32 + (BACK - z) * .03f : 2;
    const float out = fminf(front, back);
    if (out >= 1) return 0;
    const uint32_t chance = hash3(ix, iz, 211);
    if ((int)(chance & 15) < 2 + out * 9) return 0;
    return 2 + (int)((1 - out * out) * (front < back ? 13 : 11) * (.35f + .65f * ((chance >> 4) & 7) / 7.f));
}
static int his_ground(const Stage* s, float dx, float z, int ix, int iz, Look* k) {
    const Room* a = room_row(s);
    if (dx >= 18 && z >= 33) {         // the bench along the wall; in the first age the hearth
        k->h = k->full = a->bench_h;
        top(k, a->bench[0], a->bench[1], a->bench[2], dx < 22 || z < 35 ? .96f : 1.06f);
        front(k, a->bench_side[0], a->bench_side[1], a->bench_side[2]);
        return 1;
    }
    const int high = heap(dx, z, ix, iz);
    if (high) {
        const uint8_t* c = a->stuff[hash3(ix, iz, 212) & 3];
        k->h = k->full = high;
        top(k, c[0], c[1], c[2], .96f);
        front(k, PLAIN, PLAIN, PLAIN);
        k->kind = K_ROOM;
        return 1;
    }
    return 0;
}

// ---- On his wall: his sheets, and a shelf

// What he means to do, each on a sheet of its own: a balloon, a wheel, a boat, a fish ... Five rows of six.
static const uint8_t IDEAS[10][5] = {
    {0x0c, 0x1e, 0x1e, 0x0c, 0x0c}, {0x1e, 0x21, 0x2d, 0x21, 0x1e}, {0x08, 0x0c, 0x0e, 0x08, 0x3f}, {0x00, 0x1d, 0x3e, 0x1d, 0x00}, {0x0c, 0x1e, 0x3f, 0x12, 0x12},
    {0x21, 0x12, 0x3f, 0x0c, 0x0c}, {0x0c, 0x0c, 0x1e, 0x1e, 0x2d}, {0x30, 0x18, 0x0c, 0x06, 0x03}, {0x12, 0x3f, 0x12, 0x3f, 0x12}, {0x1e, 0x33, 0x06, 0x00, 0x0c}};
static void ideas(const Stage* s, const Room* a) {
    const int age = room_age(s), scrolls = age <= AGE_18TH;
    static const Rgb pin = {186, 60, 52};
    const int slots = a->sheets.cols * a->sheets.rows, many = 2 + (int)((slots - 2) * his.mess + .5f), w = a->sheets.w, h = a->sheets.h;
    const float pitch = 27.0f / a->sheets.cols, lift = a->sheets.rows > 1 ? 20.0f / a->sheets.rows : 10;
    for (int n = 0; n < many && n < slots; n++) {
        const uint32_t chance = hash3(n, age, 214);
        const float x = -7.5f + n % a->sheets.cols * pitch + (chance & 1) * .6f, v = 36.5f - (n / a->sheets.cols + 1) * lift + (lift - h) + ((chance >> 1) & 1) * .8f - (a->sheets.rows > 1 ? 0 : 1);
        room_light_at(s, x + w * .5f);
        if (a->sheets.glows) room_light_own();
        room_rect(x + .4f, v - .5f, x + w + .4f, v + h - .5f, a->wall, .66f);        // it stands off the wall
        room_rect(x, v, x + w, v + h, a->sheets.paper[(chance >> 2) % 3], 1);
        if (scrolls)      // unrolled, and held by the wood at its ends
            for (int end = 0; end < 2; end++) {
                static const Rgb wood = {128, 84, 52};
                room_rect(x - .7f, v + end * h - .6f, x + w + .7f, v + end * h + .5f, wood, 1);
            }
        const uint8_t* idea = IDEAS[n % 10];
        const float dot = fminf((w - 1) / 6.0f, (h - 1) / 5.0f), left = x + (w - 6 * dot) * .5f, up = v + (h + 5 * dot) * .5f;
        for (int j = 0; j < 5; j++)
            for (int from = 0; from < 6; from++) {
                int to = from;
                while (to < 6 && idea[j] >> (5 - to) & 1) to++;
                if (to > from) room_rect(left + from * dot, up - (j + 1) * dot, left + to * dot, up - j * dot, a->sheets.ink, 1);
                from = to;
            }
        if (!a->sheets.glows && !scrolls) room_rect(x + w * .5f - .5f, v + h - 1, x + w * .5f + .5f, v + h, pin, 1);
    }
}
#define SHELF_AT 36                    // its middle, and how high it is: what stands on it is a drawing
#define SHELF_H 30
static void shelf(const Stage* s) {
    static const Rgb wood = {98, 66, 42};
    room_light_at(s, SHELF_AT);
    room_rect(SHELF_AT - 16, SHELF_H - 1, SHELF_AT + 16, SHELF_H, wood, 1);
    room_rect(SHELF_AT - 16, SHELF_H - 1.6f, SHELF_AT + 16, SHELF_H - 1, wood, .6f);
}
static void his_wall(const Stage* s, const Room* a) {
    ideas(s, a);
    shelf(s);
}
const Inside HIS_ROOM = {HIS_HOUSE, ROOMS, his_ground, his_wall};

// ---- What stands there

static void steam(int id, float x, float z) {
    const TownArt* a = &TOWN_ART[id - TOWN_PROP];
    const int8_t* at = TOWN_MARKS[a->marks][MARK_STEAM];
    if (at[0] == NO_MARK) return;
    const float excited = player.act == ACT_IDEA && !(his.at && his.todo[his.at - 1].x == AT_SHEETS) ? 1 : 0;              // it boils over: he has seen it
    const int many = excited ? 5 : 2;
    const float stays = stage_top()->place == PLACE_ROOM ? 1 : 1 - clampf((pic.ms - stage_top()->t0) / 300, 0, 1);         // it goes down with the walls
    // So high, and a puff is up to 5 cells large: on a low glass, where the clock is before the wall, there is no room for it.
    const float from = a->h - at[1], rises = fminf(CAMERA_H + (glass.horizon_home - glass.top) * (LANE_Z + z) / glass.focal - from - 5, 9);
    if (rises < 2) return;
    for (int i = 0; i < many; i++) {
        const float u = turns_of(excited ? 1300 : 2100) + (float)i / many, up = u - floor_int(u);
        const float h = (from + up * rises) * stays, size = excited ? 1.1f : .8f, zoom = glass.focal / fmaxf(z + .2f + LANE_Z + stage_top()->z - pic.cam_z, 8);
        if (screen_y(h + 3 * size * (.55f + .9f * up), zoom) < glass.top) continue;
        prop_smoke(x + at[0] + .5f - a->w * .5f + 1.4f * sine(u * .8f), z + .2f, h, stays, size, up);
    }
}
void room_props(const Stage* s, float cx, float t) {
    (void)cx, (void)t;
    const Room* a = room_row(s);
    const float at = s->arrival;
    const int machine = room_drawing(s, TOWN_ROOM_MACHINE), project = room_drawing(s, TOWN_ROOM_PROJECT), bench = room_drawing(s, TOWN_ROOM_BENCH);
    const float x = room_beside(machine, 15, 37);
    prop_put(bench, at + 36, 37.5f, a->bench_h, 1);
    prop_put(machine, at + x, 15, 0, 1);
    steam(machine, at + x, 15);
    prop_put(project, at - room_beside(project, 10, 35), 10, 0, 1);
    prop_put(room_drawing(s, TOWN_ROOM_SHELF), at + SHELF_AT, 43.5f, SHELF_H, 1);
    room_hangs(s, TOWN_ROOM_HANGS);
    // The cat is wherever it is highest: on the sill, and later on top of what he has begun.
    float high = 0;
    for (int i = -4; i < -2; i++) for (int j = 9; j < 11; j++) high = fmaxf(high, heap(i * 4 + 2, j * 4 + 2, i, j));
    if (!cat.in) return;
    const int her = room_drawing(s, TOWN_ROOM_CAT);
    if (high > 3) prop_put(her, at - 12, 38, high, 1); else prop_put(her, at + a->window.x1 - 5, 43.6f, a->window.v0 - 1, 1);
}
