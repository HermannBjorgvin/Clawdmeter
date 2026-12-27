// New York: its ground, what stands on it, and what drives by. The fronts of
// its houses are in world_fronts.c.
#include "world_places.h"

// Pavement, kerb, road, house fronts, and behind them the park. The skyline is
// the far town's.
void city_ground(const Stage* s, float x, float z, int ix, int iz, Look* k) {
    // What is near counts from the corner, so that it lies as on his lap.
    const int near_ix = floor_int(from_gate(s, x) / 4);
    if (z < 56) ix = near_ix;
    const float grain = grain_at(ix, iz);
    k->h = 0;
    const int light = of_light(PLACE_CITY);
    if (light && z >= 12 && z < 16) {          // the kerb is a line of light
        top(k, 120, 240, 255, 1);
        front(k, 40, 150, 200);
        return;
    }
    if (light && z >= 16 && z < 44) {     // the road is dark glass
        k->h = -1.5f;
        top(k, 26, 40, 62, 1 + grain * .10f);
        front(k, 16, 26, 44);
        if (iz == 7 && wrap_int(ix, 8) < 4) top(k, 120, 240, 255, 1);
        return;
    }
    if (light && z >= 60) { meadow(k, ix, iz); return; }       // seen through the houses
    if (z < 12) {
        const int joint = wrap_int(ix, 6) == 0 || wrap_int(iz, 5) == 0;
        top(k, 168, 164, 156, (joint ? .84f : 1) * (1 + grain * .06f));
        front(k, 110, 108, 104);
        if (z < -8 && z >= -16 && wrap_int(ix, 40) > 34) top(k, 64, 64, 68, (ix & 1) ? 1 : .6f);     // a grating
        return;
    }
    if (z < 16) {
        top(k, 196, 194, 186, 1);
        front(k, 130, 128, 122);
        return;
    }
    if (z < 44) {
        k->h = -1.5f;
        top(k, 64, 66, 74, 1 + grain * .10f);
        front(k, 40, 40, 46);
        if (iz == 7 && wrap_int(ix, 8) < 4) top(k, 236, 200, 84, 1);
        return;
    }
    if (z < 56) {
        top(k, 132, 130, 126, 1 + grain * .05f);
        front(k, 120, 118, 112);
        return;
    }
    if (z < 88) {
        const uint32_t house = city_house(floor_int(ix / 9.f));
        if (!house) {                  // a side street
            k->h = z < 60 ? 0 : -1.5f;
            top(k, 54, 56, 64, 1);
            front(k, 40, 40, 46);
            return;
        }
        static const Rgb bricks[5] = {{158, 76, 58}, {122, 86, 68}, {186, 168, 142}, {104, 112, 128}, {172, 112, 78}};
        const uint8_t* c = bricks[(house >> 9) % 5];
        k->h = k->full = city_roof(house);
        top(k, c[0] * .8f, c[1] * .8f, c[2] * .8f, 1);
        front(k, c[0], c[1], c[2]);
        k->kind = K_HOUSE;
        return;
    }
    if (z >= 104) { woods(k, x, z, ix, iz); return; }
    top(k, 40, 42, 48, 1);
    front(k, 30, 30, 36);
}

// Comes round again every so many cells, but only ever out of sight.
void city_props(const Stage* s, float cx, float t) {
    const float arrival = s->arrival;
    static const uint8_t street[8] = {PROP_HYDRANT, PROP_MAILBOX, PROP_LAMP, PROP_HYDRANT, PROP_LAMP, PROP_MAILBOX, PROP_HYDRANT, PROP_LAMP};
    prop_light = of_light(PLACE_CITY);
    ALONG(i, cx, 70, 64) {
        prop_put(PROP_LAMP, i * 64 + 20, 13, 0, 1);
        prop_put(street[i & 7], i * 64 + 46, 13, 0, 1);
    }
    prop_light = 0;
    ALONG(i, cx, 60, 112) town_person(0, i * 112 + 84, 10, i, i & 1);           // the crew has the day off
    prop_light = of_light(PLACE_CITY);
    ALONG(i, cx, 80, 36) {                     // on the roofs
        const uint32_t house = city_house(i);
        if (house && city_roof(house) < 28) prop_put(PROP_TANK, i * 36 + 18, 62, city_roof(house), .8f);
    }
    for (int i = 0; i < 3; i++) prop_put(PROP_TAXI0 + flap(), around(arrival - 150 - i * 190 + t * (78 + 13 * i), cx, 620), 24, -1.5f, 1);
    prop_put(PROP_RAT0 + flap(), arrival + 150 - t * 9, 9, 0, 1);      // one rat, one pizza, once across: he doesn't come back
    prop_light = 0;
}
