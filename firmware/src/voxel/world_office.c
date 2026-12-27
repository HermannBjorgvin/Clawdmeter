// The builders' office, where the detective's case is: a build has failed, and it is
// theirs. On their table stands his house, small, and a piece of it is gone; on the wall
// hangs their plan of it, with the place marked. They are at work outside: he is alone with it.
// The bug that has it is always where he is not looking. One sees from the street that
// there is a case: office_case().
#include "world_room.h"

#include <string.h>

#define TABLE_X (-27)                  // the middle of their table,
#define TABLE_Z 34
#define TABLE_H 4
#define BENCH_AT 17                    // and from there on their bench, under the window
#define BENCH_Z 36
#define BENCH_H 5
#define THEIRS {11, 13, {250, 206, 70}}                // the stripe along their walls, in the yellow of their hats
static const Room OFFICES[TOWN_AGES] = {
    [AGE_17TH] = {EARTH, {{126, 98, 66}, {112, 86, 58}}, {{0}}, {168, 132, 88},
        {{0, 2, {104, 78, 52}}, THEIRS, {41, 43, {104, 78, 52}}}, {{132, 100, 66}, {86, 56, 36}}, {146, 106, 68}, {104, 74, 46}, 0, {{0}},
        {16, 34, 16, 29, UPRIGHT, {104, 78, 52}}, {2, 24, {1.10f, .70f, .32f}, .14f}, {{{0}}}},
    [AGE_18TH] = {BOARDS, {{156, 116, 76}, {138, 100, 64}}, {{0}}, {216, 206, 184},
        {{0, 2, {98, 66, 42}}, THEIRS, {41, 43, {98, 66, 42}}}, {{200, 188, 164}, {98, 66, 42}}, {146, 102, 64}, {108, 74, 46}, 0, {{0}},
        {16, 38, 16, 31, TWO_UPRIGHTS | CROSSBAR, {244, 242, 234}}, {2, 24, {1.14f, .82f, .44f}, .07f}, {{{0}}}},
    [AGE_19TH] = {BOARDS, {{118, 82, 56}, {104, 70, 46}}, {{0}}, {164, 92, 72},
        {{0, 11, {70, 74, 80}}, THEIRS, {41, 43, {62, 62, 72}}}, {{128, 70, 58}, {62, 62, 72}}, {138, 92, 58}, {96, 62, 40}, 0, {{0}},
        {16, 38, 16, 31, TWO_UPRIGHTS | CROSSBAR, {62, 62, 72}}, {2, 24, {1.04f, 1.00f, .66f}, .02f}, {{{0}}}},
    [AGE_20TH] = {CHECKS, {{212, 208, 188}, {146, 156, 160}}, {{0}}, {214, 212, 190},
        {{0, 11, {120, 150, 156}}, THEIRS}, {{196, 194, 174}, {120, 150, 156}}, {176, 180, 188}, {110, 116, 126}, 0, {{0}},
        {16, 40, 16, 31, BLIND, {176, 180, 188}}, {2, 24, {.90f, .86f, .66f}, 0}, {{{0}}}},
    [AGE_21ST] = {PALE_BOARDS, {{176, 178, 180}, {164, 166, 170}}, {{0}}, {232, 232, 226},
        {{0, 1, {52, 56, 64}}, THEIRS}, {{214, 214, 208}, {52, 56, 64}}, {190, 150, 104}, {128, 98, 66}, 0, {{0}},
        {15, 41, 15, 32, 0, {52, 56, 64}}, {2, 24, {.74f, .76f, .80f}, 0}, {{{0}}}},
    [AGE_22ND] = {PEARL, {{206, 204, 222}, {190, 188, 208}}, {{0}}, {222, 220, 234},
        {{0, 1, {120, 236, 250}}, THEIRS}, {{208, 206, 222}, {120, 236, 250}}, {236, 232, 244}, {190, 186, 208}, 0, {{0}},
        {16, 40, 15, 32, 0, {120, 236, 250}}, {2, 24, {.46f, .74f, .72f}, 0}, {{{0}}}},
};

static int office_ground(const Stage* s, float dx, float z, int ix, int iz, Look* k) {
    (void)ix, (void)iz;
    const Room* a = room_row(s);
    const int table = fabsf(dx - TABLE_X) < 20 && fabsf(z - TABLE_Z) < 6;
    if (!table && (dx < BENCH_AT || z < BENCH_Z)) return 0;
    k->h = k->full = table ? TABLE_H : BENCH_H;
    top(k, a->bench[0], a->bench[1], a->bench[2], 1);
    front(k, a->bench_side[0], a->bench_side[1], a->bench_side[2]);
    return 1;
}
const Inside OFFICE = {THEIR_HOUSE, OFFICES, office_ground, 0};

// ---- The case

static struct {
    int is, settled;                   // NO_CASE ...
    float in;                          // so much of the tape is up: all of it with a case, and it comes down when their house is rebuilt
    float x, v;                        // the bug: from where he arrived, cells a second
    int found, has_it;
    float dropped, drop_h;             // where it has let go of the piece, and how high that still is
} the;
void office_reset(void) { memset(&the, 0, sizeof(the)); }
int office_case(void) { return the.is; }
float office_in(void) { return the.in; }
// Nothing of it comes or goes while one looks: only while their house is out of the picture.
void office_street(int due) {          // due: it is time for one
    const int opens = house_opens(&HOUSES[THEIR_HOUSE]);
    if (the.settled && !nobody_sees(CLUB_AT)) {
        the.in = toward(the.in, the.is != NO_CASE && opens, TICK / 1200);
        return;
    }
    the.settled = 1;
    if (the.is == SOLVED || !opens) the.is = NO_CASE;
    if (due && opens) the.is = A_CASE;
    the.in = the.is != NO_CASE;
}
void office_arrive(void) {
    the.x = -66;
    the.v = 0;
    the.found = 0;
    the.has_it = 1;
}
void office_tick(float t) {
    const Key* k = &KEYS[player.key];
    const int lens = k->anim == ANIM_MAGNIFIER ? LENS_X[k->frame] : LENS_NONE;
    float to = -66;
    if (player.act == ACT_SLEUTH && player.seg == SEG_OUT && player_dropped() != ACT_SLEUTH) {
        the.found = 1;
        the.is = SOLVED;
    }
    if (the.found && the.has_it && fabsf(the.x) >= 17) {       // it runs, and leaves what it had, not behind him
        the.has_it = 0;
        the.dropped = the.x;
        the.drop_h = 6;
    }
    if (the.found) to = the.x > 0 ? 66 : -66;
    else if (lens != LENS_NONE) to = lens > 0 ? -25 : 27;
    else if (player.act == ACT_SLEUTH && player.seg == SEG_IN && t - player.act_ms > 1500) to = -25;
    const float way = to - the.x, speed = the.found ? 70 : lens == LENS_NONE ? 30 : 46;
    the.v = fabsf(way) < .6f ? 0 : way > 0 ? speed : -speed;
    the.x += the.v * (TICK * .001f);
    the.drop_h = fmaxf(the.drop_h - 30 * (TICK * .001f), 0);
}

// ---- What stands there

// His house on their table, so small, and where in its front the piece is missing: from its left, and up
#define MODEL .33f
static const uint8_t PIECE_AT[TOWN_AGES][2] = {{34, 20}, {34, 30}, {38, 25}, {38, 24}, {30, 38}, {34, 30}};
void office_props(const Stage* s, float cx, float t) {
    (void)cx, (void)t;
    const float at = s->arrival, x = at + TABLE_X;
    const int age = room_age(s), house = room_drawing(s, TOWN_FRONT);
    prop_put(room_drawing(s, TOWN_CASE_PLAN), x, 43.5f, 15, 1);
    prop_put(PROP_TAPE, at, 42.6f, 34, 1);
    room_hangs(s, TOWN_CASE_HANGS);
    prop_put_scaled(house, x, TABLE_Z, TABLE_H, 1, MODEL);
    prop_put(room_drawing(s, TOWN_CASE_HOLE), x + (PIECE_AT[age][0] - art_of(house).w * .5f) * MODEL, TABLE_Z - .6f, TABLE_H + PIECE_AT[age][1] * MODEL - 4, 1);
    prop_put(PROP_TENT1, at - 21, 14, 0, 1);
    prop_put(PROP_TENT2, at + 24, 10, 0, 1);
    prop_put(PROP_BUG0 + (fabsf(the.v) > 4 ? ((int)(pic.ms / 60)) & 1 : 0), at + the.x, 21, 0, 1);
    prop_put(room_drawing(s, TOWN_CASE_BLOCK), at + (the.has_it ? the.x - 1 : the.dropped), 20.8f, the.has_it ? 6 : the.drop_h, 1);
}
