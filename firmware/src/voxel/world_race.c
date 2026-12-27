// The racetrack. It comes round again every RACE_LAP cells.
#include "world_places.h"

#define RACE_LAP 1056                  // cells from one start line to the next

enum { TIERS, WOODS, TOWERS };
// No two sections alike.
static int section_at(float along) {
    static const uint8_t sections[11] = {0, 1, 2, 0, 3, 1, 2, 0, 1, 2, 0};      // 3: the wheel (race_props), woods behind it
    return sections[wrap_int(floor_int(along / 96), 11)];
}

// Tarmac, kerbs, run-off, barrier, grandstand. No lawn. Behind it the upper
// tiers, the paddock towers, the wheel, woods and hills.
void race_ground(const Stage* s, float x, float z, int ix, int iz, Look* k) {
    float lx;
    if (track_land(x, z, &lx)) {
        PLACES[PLACE_HOME].ground(s, lx, z, floor_int(lx / 4), iz, k);
        return;
    }
    const float across = track_across(x, z), arrival = s->arrival, dx = from_gate(s, x), a = fabsf(across);
    if (a < 24) ix = floor_int(dx / 4);        // what is under his wheels counts from the start, so that it lies as on his lap
    const float grain = grain_at(ix, iz);
    k->h = 0;
    if (a < 16) {
        const int under_word = z < -8 && z < word_from();
        const float rubber = under_word ? .80f : fabsf(z) < 7 ? .86f : 1;
        top(k, 74, 76, 84, rubber * (1 + grain * .10f));
        front(k, 50, 50, 54);
        if (a >= 12) top(k, 214, 214, 208, 1);
        if (!under_word && wrap_int((int)floorf(dx) - 20, RACE_LAP) < 16) {      // the start line
            const int white = (ix + iz) & 1;
            top(k, white ? 232 : 28, white ? 232 : 28, white ? 228 : 32, 1);
        }
        return;
    }
    if (a < 24) {
        const int red = floor_int(dx / 8) & 1;
        k->h = fabsf(z) < 8 ? 0 : 1;   // but not where his path comes to it
        top(k, red ? 206 : 238, red ? 52 : 234, red ? 44 : 226, 1);
        front_like_top(k, .8f);
        return;
    }
    if (z < 36) {
        const int blue = wrap_int(floor_int(x / 4) + iz, 8) < 3;
        top(k, blue ? 44 : 92, blue ? 86 : 94, blue ? 164 : 104, 1 + grain * .06f);
        front(k, 60, 62, 70);
        return;
    }
    if (z < 40) {
        static const Rgb boards[4] = {{190, 44, 44}, {38, 84, 168}, {32, 34, 42}, {204, 106, 74}};
        const uint8_t* c = boards[wrap_int(floor_int(x / 48), 4)];
        k->h = k->full = 8;
        top(k, 236, 236, 232, 1);
        front(k, c[0], c[1], c[2]);
        k->kind = K_BOARD;
        return;
    }
    if (z >= STAND_AT && z < 84) {
        stand_ground(z, ix, iz, of_light(PLACE_RACE), k);
        return;
    }
    if (z >= 84 && z < 92) {
        k->h = 23;
        top(k, 150, 154, 166, 1);
        front(k, 46, 50, 64);
        k->kind = K_LED;
        return;
    }
    const float along = x - arrival;
    const int section = section_at(along), w = wrap_int(floor_int(along / 4), 24);
    if (section != TIERS && of_light(PLACE_RACE)) { meadow(k, ix, iz); return; }
    if (section == TIERS && z < 116) {
        if ((w < 1 || w > 22) && of_light(PLACE_RACE)) meadow(k, ix, iz);
        else if (w < 1 || w > 22) {
            k->h = 38;
            top(k, 130, 134, 146, 1);
            front(k, 96, 100, 112);
        } else {
            k->h = STAND_ROWS[STAND_UPPER].h + (z >= 104 ? 4 : 0);
            top(k, 104, 106, 118, 1 + grain * .06f);
            front(k, 66, 68, 82);
        }
        return;
    }
    if (section == TOWERS && z < 112 && w >= 5 && w < 19) {
        k->h = k->full = w >= 9 && w < 14 ? 37 : 28;
        top(k, 186, 192, 204, 1);
        front(k, 72, 86, 116);
        k->kind = K_TOWER;
        return;
    }
    woods(k, along, z, ix, iz);
    if (circuit.on) k->h *= .15f + .85f * ease((track_line(x, z) - TRACK_REACHES) * .008f);        // out of his own land it grows
}

// Its stand is full along all of it, and up in the tiers. Where he goes by they jump, and as he gets out.
static int tiers_from;                 // sections count from here
static int race_seats(float x, int row) {
    return track_stands(x, STAND_ROWS[row].z, 5) && (row < STAND_UPPER || (section_at(x - 6 - tiers_from) == TIERS && section_at(x + 6 - tiers_from) == TIERS));
}
static float race_glad(float x) {
    if (player.act != ACT_RACE || change.on) return 0;
    const int out = player.seg == SEG_OUT && KEYS[player.key].anim == ANIM_RACING_CAR && KEYS[player.key].frame > 30;
    return 1.4f - fabsf(x - pic.x - stages[prop_stage].base + (out ? 0 : 12)) * (1 / 44.0f);
}

void race_props(const Stage* s, float cx, float t) {
    const float arrival = s->arrival;
    prop_light = of_light(PLACE_RACE);
    ALONG(i, cx, 100, 24) if (track_stands(i * 24 + 12, 85, 4)) prop_put(PROP_FLAGA0 + wrap_int(i, 3) + 3 * ((((int)(pic.ms / 90)) + i) & 1), i * 24 + 12, 85, 23, 1.25f);
    ALONG(i, cx, 130, RACE_LAP) {
        for (int j = 0; j < 4; j++) {
            const float x = arrival + i * RACE_LAP + (j * 3 + (j > 1)) * 96 % RACE_LAP + 48;
            if (track_stands(x, 90, 48)) prop_put_scaled(PROP_ROOF, x, 90, 36, 1.35f, 1.02f);
        }
        const float x = arrival + i * RACE_LAP + 4 * 96 + 48;
        if (track_stands(x, 120, 40)) prop_put_scaled(PROP_WHEEL0 + ((int)(pic.ms / 170)) % 3, x, 120, 2, 1.5f, 1.05f);
    }
    ALONG(i, cx, 110, 192) if (track_stands(arrival + i * 192 + 96, 96, 8)) prop_put(PROP_MAST, arrival + i * 192 + 96, 96, 8, 1.35f);
    if (circuit.on) t = (pic.ms - circuit.go_ms) * .001f;      // it comes when he is off
    if (t >= 0) prop_put_scaled(PROP_BLIMP, cx + 120 - t * 11, 190, 29 + 1.5f * sine(t / 5), 1.5f, 1.45f);
    // Half way round there is an arch, unless it is where he stops: there is the start again (gate_put).
    ALONG(i, cx, 80, RACE_LAP) {
        const float x = arrival + i * RACE_LAP + 22 + RACE_LAP / 2;
        if (s->gate_out == NO_GATE || fabsf(x - s->gate_out - 22) > 90) if (track_stands(x, 25, 30)) prop_put(PROP_ARCH, x, 25, 0, 1);
    }
    ALONG(i, cx, 80, 48) if (track_stands(i * 48 + 24, 36, 8)) prop_put(PROP_AD_HAIKU + wrap_int(i, 4), i * 48 + 24, 35.8f, 1.4f, 1);
    prop_light = 0;
    tiers_from = s->arrival;
    stand_people(&(Stand){.rows = STAND_UPPER + 1, .empty = 13, .light = 1 + .3f * day.night, .seats = race_seats, .glad = race_glad}, cx);
    for (int i = 0; i < 2; i++) {      // they wait for him where he comes in
        const float x = i ? s->gate_out : s->gate;
        if (i && s->gate_out == NO_GATE) break;
        town_person(1, x - 26, 30, 0, 0);
        town_person(0, x - 40, 30, 1, 0);
        town_person(1, x + 66, 30, 2, 1);
    }
}
