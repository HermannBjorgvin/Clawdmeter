// Where people come to watch him: the stand, which the race track has too, the basketball
// court and the football pitch. Those two lie on his lap, all of them (Address.on_lap): he
// comes to them, plays and walks on, and nothing rises for it.
#include "world_places.h"
#include "world_weather.h"

// ---- The stand: steps of stone, and small ones on them

const struct StandRow STAND_ROWS[STAND_UPPER + 1] = {{50, 6, 12, .78f, .90f}, {62, 11, 13, .76f, .80f}, {74, 16, 14, .74f, .70f}, {98, 27, 15, .72f, .60f}};
static inline int is_stairs(int ix) { return wrap_int(ix, 34) >= 32; }

// From STAND_AT on. Between the steps of one of light there is grass.
void stand_ground(float z, int ix, int iz, int light, Look* k) {
    const int stairs = is_stairs(ix);
    if (stairs && light) { meadow(k, ix, iz); return; }
    k->h = stairs ? 5 + (int)((z - 44) / 4) * 1.6f : STAND_ROWS[z < 56 ? 0 : z < 68 ? 1 : 2].h;
    top(k, 112, 114, 126, stairs ? 1.12f : 1 + grain_at(ix, iz) * .06f);
    front(k, 70, 72, 86);
}
// None of them has a hat: nobody builds here. Whom it gladdens jumps, and else hardly anybody stirs. They are darker than
// he is, the further up the more, or one would look at them.
void stand_people(const Stand* s, float cx) {
    const float t = pic.ms * .001f;
    for (int row = 0; row < s->rows; row++) {
        const struct StandRow* r = &STAND_ROWS[row];
        const float half = (glass.right - glass.left) * .5f * (r->z + LANE_Z) / glass.focal + 7;
        ALONG(i, cx - s->x, half, r->seat) {
            const uint32_t who = hash3(i, row, 90);
            const float x = i * r->seat + (who >> 8 & 3) - 1.5f;
            if ((int)(who % 100) < s->empty || !s->seats(x, row) || is_stairs(floor_int((x - 4) / 4)) || is_stairs(floor_int((x + 4) / 4))) continue;
            const float own = (who >> 12 & 63) * (1 / 63.0f), rest = t * .13f + own * 7, glad = own > .25f ? clampf(s->glad(x), 0, 1) : 0;
            const float hop = glad > 0 ? 2.6f * glad * fabsf(sine(t * (4.6f + own) + own * 9)) : rest - floor_int(rest) > .95f ? 1.6f * sine((rest - floor_int(rest) - .95f) * 62.8f) : 0;
            prop_dye[0] = prop_dye[1] = prop_dye[2] = r->light * (.92f + .16f * own) * s->light;
            town_fan((glad > .3f && who >> 20 & 1) || (who >> 21 & 7) == 0, x + s->x, r->z + own * .5f, r->h + fmaxf(hop, 0), r->large * (.92f + .16f * (who >> 24 & 15) * (1 / 15.0f)), who >> 5 & 1);
        }
    }
    prop_dye[0] = prop_dye[1] = prop_dye[2] = 1;
}

// ---- On his lap

// A few sit there anyway. The others come when he will play, and find their seats and go home while nobody sees it. By night they have the lights on.
enum { WAIT = 1, SEEN };                // they have seen him play
static int8_t full[N_ADDRESSES];
void arenas_reset(void) { for (int i = 0; i < N_ADDRESSES; i++) full[i] = -1; }
void arenas_tick(float t) {
    for (int i = 0; i < N_ADDRESSES; i++) {
        const Address* a = &ADDRESSES[i];
        if (a->on_lap && (full[i] < 0 || nobody_sees(a->x + 20))) full[i] = trip_awaits(i, t);
        if (full[i] == WAIT && player.act == a->act) full[i] = SEEN;
    }
}
// All of it, not only the ground before the goal: from 1950 on.
static int arena_there(const Address* a) { return a->on_lap && gate_comes(a) >= 1 && town_street(a->x) >= AGE_20TH; }
int arena_full(const Address* a) { return arena_there(a) && full[a - ADDRESSES] > 0; }
int arena_waits(const Address* a) { return arena_full(a) && full[a - ADDRESSES] == WAIT; }
static const Address* seen;            // whose stand it is just now
static int its_seats(float x, int row) { return (void)row, x > seen->laid.left + 5 && x < seen->laid.right - 5; }
// A wave goes round while he plays, and there is a cheer now and then.
static float its_wave(float x) {
    if (player.act != seen->act || change.on) return 0;
    const float t = pic.ms * (1 / 3400.0f), at = seen->laid.left - 30 + (seen->laid.right - seen->laid.left + 60) * (t - floor_int(t));
    return 1.5f - fabsf(x - at) * (1 / 15.0f);
}
void arena_people(const Address* a, float x, float cx) {
    seen = a;
    if (arena_there(a)) stand_people(&(Stand){.x = x, .rows = 3, .empty = arena_full(a) ? 13 : 72, .light = 1 - .22f * day.night, .seats = its_seats, .glad = its_wave}, cx);
}
// The edge of it that is his: before the stand there are boards. 0: it is further to the front.
static int behind_it(float x, float z, int ix, int iz, Look* k) {
    if (z < STAND_AT) return 0;
    k->kind = K_PLAIN;
    if (z >= STAND_AT + 4) {
        stand_ground(z, ix, iz, of_light(PLACE_COURT), k);
        return 1;
    }
    k->h = 5;
    top(k, 220, 222, 228, 1);
    front(k, 24, 30, 44);
    if (town_there() == AGE_20TH) {    // painted ones at first, one beside the other
        static const Rgb paint[4] = {{190, 74, 58}, {236, 226, 200}, {62, 96, 132}, {226, 172, 74}};
        const uint8_t* c = paint[floor_int(x / 28) & 3];
        front(k, c[0], c[1], c[2]);
    } else k->kind = K_LED;
    return 1;
}
void whiten(Look* k, float white) {
    float c[3] = {224, 230, 242};
    for (int i = 0; i < 3; i++) c[i] *= 1 + (weather.tint[i] / fmaxf(day.tint[i], .05f) - 1) * (1 - day.night);
    toward_color(k, c[0], c[1], c[2], white);
}

// ---- Basketball: boards laid across his street, and a hoop

// x: from where he plays.
void court_ground(const Stage* s, float x, float z, int ix, int iz, Look* k) {
    (void)s;
    if (behind_it(x, z, ix, iz, k)) return;
    const int plank = ((ix / 3) + (iz & 1) * 2) & 1, u = wrap_int(ix + 16, 30);
    const int line = iz == -3 || iz == 9 || (u == 0 && iz > -3 && iz < 9);
    const float grain = grain_at(ix, iz);
    k->h = 0;
    top(k, plank ? 164 : 148, plank ? 118 : 105, plank ? 80 : 70, 1 + grain * .10f);          // browner than he is, or one wouldn't see him on it
    front(k, 104, 72, 48);
    if (u > 18 && iz > 1 && iz < 8) top(k, 112, 54, 50, 1 + grain * .07f);
    if (line) top(k, 240, 236, 226, 1);
}

// ---- Football

// It lies across his street, before the goal on the green. In the 19th century that is all there is, but for chalk and a
// stand of wood. Then the stand comes, and in the end its lines are light.
void pitch_ground(const Stage* s, float x, float z, int ix, int iz, Look* k) {
    (void)s;
    const int age = town_street(KICK_X), line = iz == -3 || iz == 9 || (iz > -3 && iz < 9 && ix == (GOAL_X - KICK_X) / 4);
    const float grain = grain_at(ix, iz);
    if (age < AGE_20TH) {
        k->h = 0;
        top(k, 100, 156, 70, 1 + grain * .15f);
        front(k, 122, 86, 56);
        if (line && rand01(ix, iz, 4) > .22f) top(k, 226, 228, 214, .96f + grain * .08f);          // chalk, and some of it is on boots
        return;
    }
    if (behind_it(x, z, ix, iz, k)) return;
    const int dark = floor_int(x / 16) & 1;
    k->h = 0;
    top(k, dark ? 86 : 104, dark ? 142 : 160, dark ? 64 : 76, 1 + grain * .10f);
    front(k, 110, 82, 56);
    if (line) {
        if (age >= AGE_OF_LIGHT) top(k, 150, 255, 236, 1.1f);
        else top(k, 236, 240, 232, 1);
    }
}
