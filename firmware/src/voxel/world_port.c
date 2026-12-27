// The end of his path: a quay with the open sea behind it, where he puts to sea, and
// another where he comes ashore. Both are his home right up to the water, with its
// light and its snow, and they are only there while nobody has seen anything else in
// their place (world_beside.c). The voyage itself: world_voyage.c.
//
// One large thing stands on each, a crane where he leaves and a light where he lands: it
// is what he sees from afar out there. In every age it is another one, and the quay is of
// other stuff.
#include "world_places.h"

struct Port port;

#define FRONT (-12)                    // the quay, from here
#define BACK 28                        // to there behind his lane,
#define LONG 44                        // and so far along it from the water
#define RAMP 12                        // up to it
#define WATER_BEFORE 38                // so far from its end the sea comes round it, between him and the glass
#define ON_LAND 46                     // so far from its end he has ground under his feet all the way up to the glass (CALL_LEFT, CALL)

static const struct Quay {
    uint8_t top[3], front[3];
    uint8_t planks;                    // laid across it, not slabs
} QUAYS[] = {
    [AGE_17TH] = {{158, 120, 80}, {92, 64, 42}, 1},
    [AGE_18TH] = {{176, 170, 158}, {122, 116, 108}, 0},
    [AGE_19TH] = {{152, 156, 166}, {98, 102, 114}, 0},
};
#define PORT_AGES (int)(sizeof(QUAYS) / sizeof(QUAYS[0]))
static const uint8_t CRANES[] = {PROP_CRANE_OLD, PROP_CRANE, PROP_CRANE_IRON}, LIGHTS[] = {PROP_LIGHT_OLD, PROP_LIGHT, PROP_LIGHT};

// The coast runs away to the left behind the quay: where he puts to sea that opens it to the
// horizon, and where he comes ashore the land comes up behind the water long before he is there.
float port_edge(float z) {
    if (z < FRONT) return -port.side * (WATER_BEFORE + 4 * sine(z / 40));
    if (z < BACK) return 0;
    return -.30f * (z - BACK) - 7 * sine((z - BACK) / 90) - 4 * sine((z - BACK) / 37);
}
// His lap is round, and the water is a line across it: so far beyond it is out at sea, all the rest is land.
#define AT_SEA 560
static float from_edge(float edge, float x) { return lap_delta(port.side * (edge - x) - (HOME_LAP / 2 - AT_SEA)) + (HOME_LAP / 2 - AT_SEA); }
float port_inland(float x, float z) { return from_edge(port.lap + port_edge(z), x); }
float port_h(float x) {
    if (!port.on) return 0;
    const float in = from_edge(port.lap, x);
    return in < 0 ? 0 : in < LONG ? QUAY_H : in < LONG + RAMP ? QUAY_H * (1 - (in - LONG) / RAMP) : 0;
}
int port_off(float x) { return port.on && port_inland(x, 0) < ON_LAND ? -port.side : 0; }
int port_ahead(float x) { return port.on && port.side > 0 && port_inland(x, 0) < 2 * ON_LAND + 30; }
void port_ground(float x, float z, int ix, int iz, Look* k) {
    const float in = port_inland(x, z), grain = rand01(ix, iz, 3) - .5f;
    if (in < -8 || in > 130) return;
    const struct Quay* q = &QUAYS[port.age];
    if (z >= FRONT && in < LONG + RAMP && z < (in < LONG ? BACK : 8)) {
        const int edge = in < LONG && (in < 4 || z < FRONT + 4), lies = q->planks ? ix : ix + iz;
        k->h = in < LONG ? QUAY_H : (float)(int)(port_h(x) + .6f);
        k->kind = K_PLAIN;
        top(k, q->top[0], q->top[1], q->top[2], (edge ? 1.10f : lies & 1 ? .92f : 1.0f) + grain * .10f);
        front(k, q->front[0], q->front[1], q->front[2]);
        return;
    }
    if (z >= 8) k->h *= ease((in - 20) * (1.0f / (PORT_REACHES - 20)));
    const float beach = 16 + 10 * rand01(ix, iz, 6);
    if (in < beach) {
        k->h = in < 6 ? 1 : 2;
        k->kind = K_PLAIN;
        top(k, 222, 204, 154, 1 + grain * .12f);
        front(k, 170, 146, 100);
    }
}

// ---- What stands there

#define THING_Z 22
#define CRANE_X (-17)                  // from the edge
#define LIGHT_X 22
// As large as it is drawn, or as there is room for it: the top of it is clear of the dark under the clock.
static float scale_of(int prop, float most) {
    const float dark = glass.quiet_from + .75f / glass.quiet_step, clear = CAMERA_H + (glass.horizon_home - dark) * (LANE_Z + THING_Z) / glass.focal;
    return fminf((fminf(clear, glass_ceiling(THING_Z, 0)) - QUAY_H) / PROPS[prop].h, most);
}
void port_props(float cx) {
    if (!port.on) return;
    const float x = on_this_lap(port.lap, cx);
    if (!in_sight(x - cx, 150)) return;
    if (port.side > 0) {
        prop_put_scaled(CRANES[port.age], x + CRANE_X, THING_Z, QUAY_H, 1, scale_of(PROP_CRANE, 1));
        return;
    }
    const float big = scale_of(PROP_LIGHT, 1.4f);
    prop_put_scaled(LIGHTS[port.age], x + LIGHT_X, THING_Z, QUAY_H, 1, big);
    if (port.age == AGE_17TH) prop_put_scaled(PROP_FIRE0 + (int)(pic.ms * .008f) % 3, x + LIGHT_X, THING_Z + .1f, QUAY_H + 27 * big, 1, .9f * big);
}
// Where its light is, on his lap, and how far behind his lane.
int port_light(float* x, float* z) {
    *x = port.lap + LIGHT_X;
    *z = THING_Z;
    return port.on && port.side < 0;
}

int port_opens(int side, int lap, int place, float at, int its) {
    if (port.on || beside.on || beside_in_picture(at - side * (HOME_LAP - AT_SEA), 0, side < 0)) return 0;           // so far from it land would turn into sea before his eyes
    const int age = floor_int(town.age);
    port = (struct Port){.on = 1, .side = side, .lap = (float)lap, .age = age < 0 ? 0 : age < PORT_AGES ? age : PORT_AGES - 1};
    if (!beside_put(place, at, its, port_edge)) port.on = 0;
    return port.on;
}
// Nothing of it is in the picture any more, and none of the quay.
void port_tick(void) {
    if (port.on && !beside.on) port.on = 0;
}
