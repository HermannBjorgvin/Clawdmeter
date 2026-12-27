// The map of his lap: the houses with a door, and the places he goes to. Who wants
// to know where one is, from which age on or what is cleared for it asks here:
// what he does next (world_player.c), the way through the doors (world_door.c), the
// corners (world_places.c), who builds (world_ages.c), the prints in the snow
// (world_weather.c) and the ground with what grows on it (world_home.c).
// A new one is a row, at the end. matrix.py looks whether it can be.
#include "world_internal.h"

const House HOUSES[N_HOUSES] = {
    [HIS_HOUSE] = {.x = DOOR_AT, .since = AGE_17TH, .from = .82f, .to = .98f, .front = TOWN_FRONT, .leaf = TOWN_LEAF,
        .flat = {-62, 58, 16, 92}, .bare = {{-15, 11, -128, 74}, {-50, 46, 30, 74}, {-66, 62, 20, 44}},           // his bushes stand close by it
        .path = {206, 190, 158}, .hall = {K_WOOD, {118, 72, 42}, {138, 88, 52}, {38, 62, 74}, {150, 118, 62}}},
    // Until the 19th century they have a tent and a hut nearer to their fire, without a door for him: their_house() in world_ages.c.
    [THEIR_HOUSE] = {.x = CLUB_AT, .since = AGE_19TH, .from = .15f, .to = .25f, .front = TOWN_YARD_FRONT, .leaf = TOWN_YARD_LEAF,
        .flat = {-26, 102, 16, 92}, .bare = {{-26, 102, 16, 92}},
        .path = {168, 164, 160}, .paved = 1, .hall = {K_BRICK, {104, 54, 44}, {92, 62, 46}, {40, 58, 116}, {110, 170, 226}}},
};

// The land turns into a place from in_x, in_z on: a door, a shore, a goal; and there it turns back. A ship is for the
// first three ages, a cloud for the others.
const Address ADDRESSES[N_ADDRESSES] = {
    // The builders' house has two rooms: the club, and their office when there is a case (its_turn() in world_player.c).
    {ACT_SLEUTH, PLACE_OFFICE, .busy = 1, .from = AGE_19TH, .to = AGE_22ND, .x = CLUB_AT, .in_x = CLUB_AT, .in_z = HOUSE_AT, .house = &HOUSES[THEIR_HOUSE]},
    // In the first two ages he plays on the green, with two of them, and there is no pitch. Round the goal it is on_green() (world_home.c) in every age.
    {ACT_KICK, PLACE_PITCH, .on_lap = 1, .busy = 1, .from = AGE_17TH, .to = AGE_22ND, .built = AGE_19TH, .x = KICK_X, .in_x = GOAL_X, .in_z = GOAL_Z,
        .laid = {-32, 64, -28, 76}},
    {ACT_FLY, PLACE_SKY, .busy = 2, .from = AGE_20TH, .to = AGE_22ND, .x = ZONE_HILLS * ZONE_W + 40, .in_x = ZONE_HILLS * ZONE_W + 40},
    // New York, put by: finished and kept, but no part of his days. Without .put_by he skates there again, and its corner is
    // by the bench. What belongs to it (world_city.c, PROP_SUBWAY, PROP_HYDRANT) is no dead code.
    {ACT_SKATE, PLACE_CITY, .put_by = 1, .busy = 1, .from = AGE_20TH, .to = AGE_22ND, .x = REST_X - 35, .in_x = REST_X - 67, .in_z = 13,
        .laid = {-64, 8, -60, 12}, .things = {{PROP_SUBWAY, -32, 13}, {PROP_HYDRANT, -58, 12}}},
    // He goes by his boat. From here nobody sees yet that his path will end at a quay (world_voyage.c).
    {ACT_SAIL, PLACE_SEA, .busy = 1, .from = AGE_17TH, .to = AGE_19TH, .x = ZONE_HILLS * ZONE_W + 20, .in_x = ZONE_HILLS * ZONE_W + 20},
    {ACT_DANCE, PLACE_CLUB, .busy = 1, .from = AGE_19TH, .to = AGE_22ND, .x = CLUB_AT, .in_x = CLUB_AT, .in_z = HOUSE_AT, .house = &HOUSES[THEIR_HOUSE]},
    {ACT_DANCE, PLACE_HOME, .busy = 1, .from = AGE_17TH, .to = AGE_18TH, .x = FIRE_X - 27, .in_x = FIRE_X - 27},         // round their fire, before they have a house
    {ACT_BALL, PLACE_COURT, .on_lap = 1, .busy = 1, .from = AGE_20TH, .to = AGE_22ND, .x = HOOP_X, .in_x = HOOP_X + 46, .in_z = 40,
        .laid = {-20, 64, -28, 76}, .things = {{PROP_HOOP, 46, 40}}},
    {ACT_TYPE, PLACE_SERVERS, .busy = 1, .from = AGE_21ST, .to = AGE_22ND, .x = RACKS_X, .in_x = RACKS_X + 20, .in_z = 32,
        .laid = {12, 28, 16, 56}},         // its racks are blocks of the ground, and the mill beside them is of both (gate_put)
    // He walks there, and from here nobody sees it yet (world_track.c).
    {ACT_RACE, PLACE_RACE, .busy = 2, .from = AGE_20TH, .to = AGE_22ND, .walks = 1, .x = TRACK_X - 292, .in_x = TRACK_X + 22, .in_z = 25,
        .laid = {-16, 44, -60, 24}, .things = {{PROP_GANTRY, 22, 25}}},
    // Home: the same door, and behind it his own room as it is in every age.
    {ACT_IDEA, PLACE_ROOM, .busy = 1, .from = AGE_17TH, .to = AGE_22ND, .x = DOOR_AT, .in_x = DOOR_AT, .in_z = HOUSE_AT, .house = &HOUSES[HIS_HOUSE]},
};

// ---- Addresses

int goes_there(const Address* a, int age) { return !a->put_by && age >= a->from && age <= a->to; }
int trip_in(int act, int age) {
    for (int i = 0; i < N_ADDRESSES; i++) if (ADDRESSES[i].act == act && goes_there(&ADDRESSES[i], age)) return 1;
    return 0;
}
int address_place(const Address* a) { return a->on_lap ? PLACE_HOME : a->place; }
int indoors(void) { return stage_count && room_of(stage_top()->place); }
int act_place(int act) {
    if (ACTS[act].kind == KIND_GLASS && (indoors() || track_walks())) return stage_top()->place;          // he comes up to the glass wherever there is a room round him
    for (int i = 0; i < N_ADDRESSES; i++) if (ADDRESSES[i].act == act && goes_there(&ADDRESSES[i], floor_int(town.age))) return address_place(&ADDRESSES[i]);
    for (int i = 0; i < N_ADDRESSES; i++) if (ADDRESSES[i].act == act && ADDRESSES[i].on_lap) return PLACE_HOME;
    return ACTS[act].place;            // he was sent there, in an age that hasn't got it
}
const Address* gate_of(int place) {
    for (int i = 0; i < N_ADDRESSES; i++) if (has_corner(&ADDRESSES[i]) && ADDRESSES[i].place == place) return &ADDRESSES[i];
    return 0;
}
const Address* room_of(int place) {
    for (int i = 0; i < N_ADDRESSES; i++) if (ADDRESSES[i].house && ADDRESSES[i].place == place) return &ADDRESSES[i];
    return 0;
}
const Address* room_for(int act) {
    for (int i = 0; i < N_ADDRESSES; i++) if (ADDRESSES[i].house && (ADDRESSES[i].act == act || ADDRESSES[i].place == ACTS[act].place)) return &ADDRESSES[i];
    return 0;
}

int nobody_sees(float x) { return stage_count == 1 && stage_top()->place == PLACE_HOME && fabsf(lap_delta(x - lap_x(player.x))) > 200 * fmaxf(1, glass.wide); }

// ---- Houses

int house_site(const House* h, float* p) { return town_site(h->from, h->to, p); }
int house_done(const House* h) {
    float p;
    house_site(h, &p);
    return p <= 0;
}
int house_opens(const House* h) { return house_done(h) && floor_int(town.age) >= h->since; }
float house_room(const House* h) {
    float p;
    const int k = house_site(h, &p);
    return k >= h->since ? 1 : k == h->since - 1 ? clampf(p / .06f, 0, 1) : 0;
}
float houses_clear(float lx, float z) {
    float most = 0;
    for (const House* h = HOUSES; h < HOUSES + N_HOUSES; h++) {
        const float x = lap_delta(lx - h->x);
        if (x > -128 && x < 128 && (in_box(&h->bare[0], x, z) || in_box(&h->bare[1], x, z) || in_box(&h->bare[2], x, z))) most = fmaxf(most, house_room(h));
    }
    return most;
}
