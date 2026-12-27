// A server farm, in the fields by the mill: where the rows of sunflowers were
// stand rows of racks, all the way to the wood. Every few keystrokes another one
// comes up.
#include "world_places.h"
#include "world_weather.h"

#define FARM_FROM 16                   // on this side of it is his path, as ever,
#define FARM_TO 308                    // and behind it the wood
void servers_ground(const Stage* s, float x, float z, int ix, int iz, Look* k) {
    if (z < FARM_FROM || z >= FARM_TO) { home_ground(s, x, z, ix, iz, k); return; }
    const float dx = x - s->gate, a = fabsf(dx), since = (pic.ms - s->t0) * .001f;
    const int column = a < 16 ? -1 : (int)((a - 16) / 24), line = z < 20 ? -1 : (int)((z - 20) / 24), left = dx < 0;
    const float grain = grain_at(floor_int(dx / 4), iz);
    // Mown, in stripes between the rows. The snow lies there, and not beside what is warm.
    const float mown = iz / 3 & 1 ? .92f : 1.04f, u = a < 16 ? a : a - 16 - column * 24;
    k->h = 0;
    top(k, 116, 150, 66, mown * (1 + grain * .16f));
    front(k, 122, 86, 56);
    const float white = s->t0 <= -NEVER ? 0 : clampf((weather.cover * 1.3f - .1f - .3f * rand01(ix, iz, 9)) * 4, 0, 1);         // on his lap it has melted round them
    if (white > 0) whiten(k, white);
    if (column >= 0 && line >= 0 && line < 12 && u < 8 && z - 20 - line * 24 < 8) {
        const int id = column * 2 + left, first = id == 0 && line < 2;           // these stand on his lap
        const float from = .55f + .11f * (line * 2.4f + id * 1.3f) + .2f * rand01(id, line, 60), t = since - from;
        float up = first ? 1 : overshoot(t / .5f);
        int n = 0;
        if (!first) {
            if (t <= 0) return;
            const float period = 5 + 6 * rand01(id, line, 62);
            n = floor_int(t / period);
            const float w = t - n * period;
            if (n > 0) up = w < .22f ? 1 - .9f * ease(w / .22f) : .1f + .9f * overshoot((w - .22f) / .5f);         // now and then one restarts
        }
        k->full = 13 + (hash3(id, line, 61 + n) % 3) * 2;
        k->h = -2 + (k->full + 2) * up;
        top(k, 217, 119, 87, .92f);
        front(k, 34, 37, 46);
        k->kind = K_RACK;
        return;
    }
    // What he types runs off between them.
    const int lane = a < 16 ? (a >= 8 && a < 12) : (u >= 12 && u < 20);
    if (!lane) return;
    float p = (z - since * (58 + 20 * rand01(column, left, 64))) / 72 + rand01(column + 3, left + (a < 16), 63);
    p -= floor_int(p);
    top(k, 60, 68, 84, 1);
    front(k, 40, 44, 54);
    if (p < .17f) {
        if ((column + left) & 1) top(k, 96, 206, 140, 1); else top(k, 232, 150, 88, 1);
        k->glow = .15f;
    }
}
void servers_props(const Stage* s, float cx, float t) {
    (void)cx, (void)t;
    town_person(1, s->gate - 31, 34, 0, 0);
    town_person(0, s->gate + 36, 34, 1, 1);
}
