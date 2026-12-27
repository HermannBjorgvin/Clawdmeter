// The weather over his home. There is a setting (vg_weather), and a target that
// follows from it: how much is to come down, and how much is to lie. Both are
// on their way there so slowly that one can watch it: twenty seconds until it
// snows in earnest, four minutes until all is white, five until it has thawed.
// Nothing but these two numbers is kept of the snow itself.
#include "world_shapes.h"
#include "world_weather.h"
#include <string.h>

int vg_weather;
struct Weather weather;

enum { FROSTING, SUBLIMATING, N_WORDS };
static struct {
    int straight;                      // the next target is there at once
    int hurry;                         // or within seconds
    int tried;                         // vg_snow has said how it is, until the setting is another one
    int setting;                       // vg_weather when it was last asked
    float fall, cover;                 // the target
    int festive;
    float aurora;                      // how strong they are to be at this moment
    uint32_t looked;                   // at the calendar, when
    float flakes_ms;                   // their clock began then
    int word;                          // still to be said, -1: none
    int said;                          // and the one that is up
    float said_ms;                     // from then on
    struct { uint8_t state; float flown; } butterflies[4];
    int his_is_flake;
    int thaws;
} sky;

// ---- What it is to be

#define WATCH_MIN 180                  // a day has eight watches
// When a front of this watch begins, in minutes from its start, and how long it lasts. 0: there is none.
static int front(uint32_t watch, int* begins) {
    const uint32_t q = hash3((int)(watch / 8), (int)(watch % 8), 97);
    *begins = (q >> 4) % 100;
    return q % 4 ? 0 : 25 + (int)((q >> 12) % 36);
}
// The month, 1 to 12, and the day of it (days since 1 January 1970).
static int month_of(uint32_t days, int* day_of_month) {
    const uint32_t z = days + 719468, doe = z % 146097, yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const uint32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    *day_of_month = (int)(doy - (153 * mp + 2) / 5) + 1;
    return (int)(mp < 10 ? mp + 3 : mp - 9);
}
static int is_winter(uint32_t days) {
    int d;
    const int m = month_of(days, &d);
    return m == 12 || m <= 2;
}
// Its own weather: about two fronts a day in winter, and what they leave lies
// for three hours. At Christmas it lies all day and never quite stops. It
// follows from the local time alone, so two boards have the same sky.
void vg_weather_at(uint32_t epoch, float* fall, float* cover) {
    *fall = *cover = 0;
    if (!epoch) return;
    const uint32_t minute = epoch / 60, watch = minute / WATCH_MIN;
    const int now = (int)(minute % WATCH_MIN);
    for (int before = 0; before < 2; before++) {
        int begins;
        const int lasts = is_winter((watch - before) / 8) ? front(watch - before, &begins) : 0, since = now + before * WATCH_MIN;
        if (!lasts || since < begins) continue;
        if (since < begins + lasts) *fall = 1;
        if (since < begins + lasts + 180) *cover = 1;
    }
    int d;
    if (month_of(epoch / 86400, &d) == 12 && d >= 24 && d <= 26) {
        *fall = fmaxf(*fall, .35f);
        *cover = 1;
    }
}
// Lights on the house from Advent to Epiphany.
static int is_festive(uint32_t days) {
    int d;
    const int m = month_of(days, &d);
    return m == 12 || (m == 1 && d <= 6);
}
// Northern lights, 0 to 1, if it is dark then and snow lies: they come in spells
// of 12 to 22 minutes that begin at any minute, swell for five and sink back,
// some fainter than others. Three nights in four have a few of them.
#define SPELL_S 4320                   // at most one in so many seconds
#define SPELLS 12896
float vg_aurora_at(uint32_t epoch) {
    const uint32_t evening = epoch + 43200, q = hash3((int)(evening / SPELL_S), 1, SPELLS);       // a night begins at noon
    if (!epoch || hash3((int)(evening / 86400), 0, SPELLS) % 4 == 0 || q & 1) return 0;
    const int lasts = 720 + (int)((q >> 4) % 601), since = (int)(evening % SPELL_S) - (int)((q >> 14) % (uint32_t)(SPELL_S - lasts));
    return since <= 0 || since >= lasts ? 0 : (.6f + .4f / 15 * (q >> 26 & 15)) * ease((since < lasts - since ? since : lasts - since) / 300.0f);
}
#define CLEARS_S 80                    // so long before that nothing falls any more
static int open_air(const Stage* s) { return PLACES[s->place].over.kind == OUTDOORS && !PLACES[s->place].open; }
static int dark_enough(float night) { return day.night > night && fmaxf(weather.cover, sky.straight ? sky.cover : 0) >= .5f; }
static void aim(void) {
    const uint32_t now = day_epoch();
    // The clock is another one, or there finally is one: what has happened in the meantime comes over the land in seconds.
    if ((now > sky.looked ? now - sky.looked : sky.looked - now) > 120) sky.hurry = 1;
    sky.looked = now;
    if (sky.setting != vg_weather) sky.tried = 0;
    sky.setting = vg_weather;
    sky.festive = now && (sky.tried || vg_weather) && is_festive(now / 86400);
    sky.aurora = now ? vg_aurora_at(now) : 0;
    if (sky.tried) return;
    sky.fall = sky.cover = 0;
    if (vg_weather == 2) sky.fall = sky.cover = 1;
    else if (vg_weather == 1) vg_weather_at(now, &sky.fall, &sky.cover);
    // It should lie already and nothing comes down any more: only somebody who has just changed the setting sees that.
    if (sky.fall <= 0 && weather.cover < sky.cover) sky.hurry = 1;
    // The northern lights come when the sky has cleared, and it begins again when they have gone.
    if (now && dark_enough(.9f) && (sky.straight || weather.cover >= sky.cover) && (sky.aurora > 0 || vg_aurora_at(now + CLEARS_S) > 0 || weather.aurora > 0)) sky.fall = 0;
}
void vg_snow(float cover, float fall) {
    sky.tried = cover >= 0;
    sky.setting = vg_weather;
    if (sky.tried) {
        sky.cover = clampf(cover, 0, 1);
        sky.fall = clampf(fall, 0, 1);
    }
    sky.straight = 1;
}
void vg_snow_now(float* cover, float* fall) {
    *cover = weather.cover;
    *fall = weather.fall;
}

// ---- And how it gets there

static void words_tick(float t) {
    if (sky.said >= 0 && t >= sky.said_ms + 4000) sky.said = -1;
    if (sky.word < 0 || sky.said >= 0) return;
    // With the next turn of the spinner, unless what he is doing, or what goes on around him, has a word of its own.
    const int turn = (int)(t / 4000);
    if (t - turn * 4000.0f >= TICK || ACT_WORD[player.act] != ANY_WORD || scenes_word() != ANY_WORD || vg_calling()) return;
    sky.said = sky.word;
    sky.said_ms = turn * 4000.0f;
    sky.word = -1;
}
// Where he goes he leaves prints. What falls on them fills them in again, but in
// earnest that takes two laps: he always comes upon his own, half filled.
#define FILLS 560                      // ticks for one of 255 steps
#define SETTLES 20                     // and for two of those from a fresh one to an old one
#define SETTLED 140
static inline void tread(uint8_t* c) { *c = *c > 255 - 12 ? 255 : *c + 12; }
static inline void sinks_in(uint8_t* c) { if (*c > SETTLED) *c -= *c - SETTLED > 2 ? 2 : 1; }
static void trail_tick(float t, unsigned n) {
    if (!weather.trodden || weather.cover <= 0) return;
    const Key* k = &KEYS[player.key];
    const int deep = floor_int(player_deep(t) / 4), here = n % FILLS == 0 && weather.fall > 0;
    for (int w = 0; w < N_HOUSES; w++) {
        const int climbs = stages[0].place == PLACE_HOME && fabsf(lap_delta(player_x(t) + stages[0].base - HOUSES[w].x)) < 10;
        for (int i = 1; i < HOUSE_AT / 4; i++) {
            uint8_t* const c = &weather.climbed[w][i];
            if (climbs && i == deep) tread(c);
            else if (n % SETTLES == 0) sinks_in(c);
            if (here && *c && rand01(i, (int)(n / FILLS), 74 + w) < weather.fall) (*c)--;
        }
    }
    if (!deep && stage_top()->place == PLACE_HOME && fabsf(player_distance(t) - LANE_Z) < 1 && !clawd_airborne(k->anim, k->frame)) {
        const int at = floor_int(lap_x(player_x(t)) / 4);
        for (int i = -1; i <= 0; i++) tread(&weather.trodden[lap_column(at + i)]);         // under him, never before him
    }
    if (weather.fall > 0 && n % FILLS == 0)
        for (int i = 0; i < HOME_LAP / 4; i++) if (weather.trodden[i] && rand01(i, (int)(n / FILLS), 73) < weather.fall) weather.trodden[i]--;
    // But their edges fall in at once, so those further behind him are paler, whatever the weather.
    if (n % SETTLES == 0 && stage_top()->place == PLACE_HOME) {
        const int at = floor_int(lap_x(player_x(t)) / 4);
        for (int i = 3; i < 40; i++) sinks_in(&weather.trodden[lap_column(at - i)]);
    }
}
// Left of his lane and right of it in turn, each a little hollow of its own: as
// a whole block they are tiles. What it is a hollow in says the block it is on.
#define PRINT_LONG 2.4f                // cells
#define PRINT_WIDE 1.5f
static void print(const Block* b, float x, float mid, float along, float across, float deep) {
    const float near = fmaxf(mid - across * .5f, ground_begins), far = mid + across * .5f, q0 = glass.focal / near, q1 = glass.focal / far, light = distance_light(mid);
    if (deep < .04f || far <= near) return;
    shape_trapezoid(screen_y(b->h, q1), screen_x(x - along * .35f, q1), screen_x(x + along * .35f, q1), screen_y(b->h, q0), screen_x(x - along * .5f, q0), screen_x(x + along * .5f, q0),
                    rgb565(b->r * light * (1 - .44f * deep), b->g * light * (1 - .38f * deep), b->b * light * (1 - .22f * deep)), SHAPE_FILL);
}
static void way_up_draw(int k, int row) {
    const Row* r = &rows[k];
    const Stage* s = &stages[0];
    if (s->place != PLACE_HOME || r->size != 4) return;
    for (int w = 0; w < N_HOUSES; w++) {
        if (!weather.climbed[w][row]) continue;
        const float x = on_this_lap(HOUSES[w].x, pic.cam_x + s->base) - s->base + (row & 1 ? 4.2f : -4.2f) + 2 * (rand01(row, w, 75) - .5f);
        const int i = floor_int(x / 4) - r->first;
        if (i < 0 || i >= r->count || is_gone(row_blocks[k][i].h) || row_blocks[k][i].kind >> 4 & 3) continue;
        print(&row_blocks[k][i], x, r->near_z + 2 + 1.6f * (rand01(row, w, 76) - .5f), PRINT_WIDE, PRINT_LONG, weather.climbed[w][row] * (1 / 255.0f) * snow_at(x + s->base, row * 4 + 2) * (.75f + .25f * rand01(row, w, 77)));
    }
}
void trail_draw(int k) {
    const Row* r = &rows[k];
    const int z = r->z - LANE_Z, left = z == 0;
    if (!weather.trodden || weather.cover <= 0) return;
    if (z >= 4 && z < HOUSE_AT) way_up_draw(k, z / 4);
    if (!left && z != -4) return;
    for (int i = 0; i < r->count; i++) {
        const Block* b = &row_blocks[k][i];
        const Stage* s = &stages[b->kind >> 4 & 3];
        const int ix = r->first + i + s->base / 4, col = lap_column(ix), kind = block_kind(b);
        if ((col & 1) != left || !weather.trodden[col] || s->place != PLACE_HOME || is_gone(b->h) || kind == K_WET || kind == K_PUDDLE) continue;
        const float x = (r->first + i) * 4 + 2 + 1.5f * (rand01(col, 0, 74) - .5f), mid = r->near_z + 2 + 1.6f * (rand01(col, 1, 74) - .5f);
        const float deep = weather.trodden[col] * (1 / 255.0f) * snow_at(ix * 4 + 2, z + 2) * (.75f + .25f * rand01(col, 2, 74));
        print(b, x, mid, PRINT_LONG, PRINT_WIDE, deep);
    }
}
void weather_memory(int have) {
    if (have) winter_ready();
    if (have && !weather.trodden) {
        weather.trodden = vg_alloc(HOME_LAP / 4, 0);
        if (weather.trodden) memset(weather.trodden, 0, HOME_LAP / 4);
        memset(weather.climbed, 0, sizeof(weather.climbed));
    } else if (!have && weather.trodden) {
        vg_release(weather.trodden);
        weather.trodden = 0;
    }
}
static int in_bloom(void) { return weather.fall <= 0 && weather.cover < .1f; }        // nothing blows out of a bare tree
void weather_tick(float t, unsigned n) {
    if ((n & 15) == 1 || sky.straight) aim();
    const int was_straight = sky.straight;
    // Snow has its own colour, and under a low sun it keeps more of that than the land does: its light has
    // part of the red taken out and of the blue put back. White, rose, violet, and never the sand of his path.
    const float low_sun = fmaxf(day.tint[0] - day.tint[2] - .06f, 0);
    weather.tint[0] = day.tint[0] - .42f * low_sun;
    weather.tint[1] = day.tint[1];
    weather.tint[2] = day.tint[2] + .50f * low_sun;
    if (weather.fall == sky.fall && weather.cover == sky.cover) sky.hurry = 0;
    const float dt = TICK * .001f * (sky.hurry ? 80 : 1), fell = weather.fall;
    const int bloomed = in_bloom();
    if (sky.straight) {
        sky.straight = sky.hurry = 0;
        weather.fall = sky.fall;
        weather.cover = sky.cover;
        weather.since_ms = -NEVER;
        sky.word = sky.said = -1;
        const int fair = weather.fall <= 0 && weather.cover <= 0;
        memset(sky.butterflies, 0, sizeof(sky.butterflies));
        for (int i = 0; i < 4; i++) sky.butterflies[i].state = fair ? 0 : 2;
        sky.his_is_flake = !fair;
        sky.thaws = 0;
        if (weather.trodden) memset(weather.trodden, 0, HOME_LAP / 4);
        memset(weather.climbed, 0, sizeof(weather.climbed));
    } else {
        weather.fall = toward(weather.fall, sky.fall, dt / 20);
        if (fell <= 0 && weather.fall > 0) ice_new();
        if (fell <= 0 && weather.fall > 0 && !sky.hurry) sky.word = FROSTING;
        if (sky.hurry) weather.cover = toward(weather.cover, sky.cover, dt / 240);
        if (weather.fall > 0 && weather.cover < sky.cover) weather.cover = fminf(weather.cover + weather.fall * dt / 240, sky.cover);
        if (weather.fall > 0) sky.thaws = 0;
        else if (weather.cover > sky.cover) {
            if (!sky.thaws && !sky.hurry) sky.word = SUBLIMATING;
            sky.thaws = 1;
            weather.cover = fmaxf(weather.cover - dt / 300, sky.cover);
        }
    }
    if (!was_straight && bloomed != in_bloom()) weather.since_ms = t;
    // One lamp after the other, from dusk on.
    const float lamps = sky.festive ? clampf((day.night - .3f) * 6, 0, 1) : 0;
    weather.lamps = was_straight ? lamps : toward(weather.lamps, lamps, TICK * .0004f);
    winter_lights = weather.lamps > 0;
    weather.advent = was_straight ? sky.festive : toward(weather.advent, sky.festive, TICK / 5000);
    const float aurora = weather.fall <= 0 && dark_enough(.97f) ? sky.aurora : 0;
    weather.aurora = was_straight ? aurora : toward(weather.aurora, vg_calling() ? 0 : aurora, TICK / (vg_calling() ? 2500.0f : 24000.0f));       // somebody is needed: down with it
    if (was_straight) winter_opened();
    trail_tick(t, n);
    weather.line = (int)(weather.cover * SNOW_ALL);
    ice_tick(was_straight);
    // It falls wherever he is under the open sky, but not above the clouds. Nothing falls while he is needed, from the moment he sets out until the words are gone,
    // however early he goes back to his walk; and on the way to the meters nothing hangs in the air.
    weather.air = toward(weather.air, open_air(stage_top()) && open_air(stage_over(t)) && !change.on && !vg_calling(), TICK / 600);
    for (int i = 0; i < 4; i++) if (sky.butterflies[i].state == 1) sky.butterflies[i].flown += 40 * TICK * .001f;
    words_tick(t);
}
void weather_opened(void) {
    sky.straight = 1;
    weather.air = 0;
}
void weather_reset(void) {
    weather_opened();
    ice_new();
    sky.looked = 0;
    sky.flakes_ms = 0;
    weather_tick(0, 1);                // a picture before the first tick would still have the weather of the world before
    weather_opened();
}
int weather_word(void) {
    static const char* const words[N_WORDS] = {"Frosting", "Sublimating"};
    static int16_t found[N_WORDS] = {-1, -1};
    if (sky.said < 0) return -1;
    int16_t* const i = &found[sky.said];
    while (*i < 0 || (*i < N_SPINNER_WORDS && strcmp(SPINNER_WORDS[*i], words[sky.said]))) ++*i;
    return *i < N_SPINNER_WORDS ? *i : -1;
}

// ---- What lies

static float hills_of_chance(float x, float z) {       // between 0 and 1, one every 20 cells along the lap and 14 deep
    x /= 20;
    z /= 14;
    const int i = floor_int(x), j = floor_int(z), a = wrap_int(i, HOME_LAP / 20), b = wrap_int(i + 1, HOME_LAP / 20);
    const float u = ease(x - i), w = ease(z - j);
    return (rand01(a, j, 23) * (1 - u) + rand01(b, j, 23) * u) * (1 - w) + (rand01(a, j + 1, 23) * (1 - u) + rand01(b, j + 1, 23) * u) * w;
}
// The pond freezes from its shore inwards, but for the lane in which the ducks
// swim to and fro (pond_at in world_scenes.c): they keep it open. The brook under
// his bridge runs too fast for it, and comes out from under the ice. What is still
// water is dark in winter.
#define ICE_FROM .10f                  // how much snow lies when the first of it freezes,
#define ICE_TAKES .75f                 // and how much more when the last does
static float ice_first(float x, float z) {     // 0: at the shore, 1: right by the ducks. Above: water
    const float dx = lap_delta(x - BRIDGE_X - 6), along = clampf(dx, -40, 40), to_shore = fmaxf(1 - pond(x, z), 0);
    if (z < 18 && fabsf(dx + 6 - 6 * sine(z / 90)) < 15) return 2;
    const float u = (z - 52 - .25f * along) / 11, v = (dx - along) / 13;
    const float off = u * u + v * v;
    return off < 1 ? 2 : to_shore / (to_shore + .30f * (off - 1) + .001f);
}
int pond_frozen(float x, float z) {
    const float in = ice_first(x, z);
    return in <= 1 && weather.cover > ICE_FROM + ICE_TAKES * in;
}
static int ice_order(float x, float z, int ix, int iz) {
    return 1 + (int)((ICE_FROM + ICE_TAKES * clampf(ice_first(x, z) + .16f * (rand01(ix, iz, 71) - .5f), 0, 1)) * 253);
}
int snow_order(float x, float z, int ix, int iz, const Look* k) {
    ix = lap_column(ix);
    if (k && k->h < -1) return ice_order(x, z, ix, iz);
    if (k && k->kind == K_PUDDLE && rand01(ix, iz, 75) < .9f) return 0;         // but for a flurry on it the ice is swept bare
    if (k && k->kind == K_LANE && (iz == 0 || iz == -1) && town_street(x) >= AGE_OF_LIGHT) return 0;       // the line of light keeps itself free
    // From the 19th century on somebody sweeps the street, all but a little along the far kerb.
    if (z < (iz == 1 ? 8 * (rand01(ix, iz, 73) > .62f) : 4) && town_street(x) >= AGE_19TH) return 0;
    const float fire = lap_delta(x - FIRE_X), near = fire * fire + (z - 18) * (z - 18);
    if (near < 390 && near < 330 + 60 * rand01(ix, iz, 72)) return 0;
    const float late = rand01(ix, iz, 71), patch = hills_of_chance(x, z);
    const float order = z >= 8 ? .46f * clampf((150 - z) / 150, 0, 1) + .40f * patch + .06f * late
                      : z < -8 && !(k && k->kind == K_LANE) ? .66f + .20f * patch + .06f * late : .80f + .16f * patch + .04f * late;
    return 1 + (int)(order * 253);
}
// Away from home somebody has swept where he plays, drives and walks.
int snow_there(int place, float z, int ix, int iz) {
    if (place == PLACE_CITY && z >= 12 && z < 16 && of_light(place)) return 0;
    const float late = rand01(ix, iz, 71), patch = hills_of_chance(ix * 4, z);
    float order = .15f + .50f * late;                      // roofs, woods, what is far behind
    if (place == PLACE_RACE) {
        if (z < 24 && (track_wide() || z > -24)) return 0;
        if (z < 40) order = .30f + .75f * patch;
    } else if (place == PLACE_PITCH) {
        if (z < 48) order = .62f + .62f * patch + .06f * late;
    } else if (place == PLACE_SERVERS) {
        if (z >= 16 && z < 308) return 0;      // that is up to them (servers_ground)
        if (z < 16) order = .10f + .5f * late;
    } else if (place == PLACE_COURT) {
        if (z < 44) order = .66f + .62f * patch + .06f * late;
    } else if (z < 12) order = .52f + .75f * patch + (fabsf(z) < 8 ? .18f : 0);
    else if (z >= 16 && z < 44) return 0;
    return order >= 1 ? 0 : 1 + (int)(order * 253);
}
// Water, or a leaf of the water lilies, becomes ice, and where the wind leaves it snow lies on that.
void pond_freezes(Block* b, int k, int ix, int iz) {
    ix = lap_column(ix);
    if (ice_first(ix * 4 + 2, iz * 4 + 2) > 1) {
        const int dark = 256 - (k * 96 >> 8);
        if (block_kind(b) != K_WET) b->r = b->r * (256 - k * 200 / 256) >> 8, b->g = b->g * (256 - k * 120 / 256) >> 8;      // the leaf of a water lily goes down
        b->r = b->r * dark >> 8;
        b->g = b->g * dark >> 8;
        b->b = b->b * dark >> 8;
        return;
    }
    const int streak = ((ix + 2 * iz) % 7 + 7) % 7, up = streak == 1 ? 44 : streak == 2 ? 18 : (int)(rand01(ix, iz, 74) * 10);
    const float lies = clampf((hills_of_chance(ix * 4, iz * 4) - .42f) * 8, 0, 1);
    const int white = (int)(lies * 256), wet = block_kind(b) == K_WET;
    // Until all of it is ice it looks as water does in this air (light_of_day in world_blocks.c).
    const int from[3] = {wet ? (b->r * 141 >> 8) + (int)(day.fog[0] * .55f) : b->r, wet ? (b->g * 159 >> 8) + (int)(day.fog[1] * .55f) : b->g, wet ? (b->b * 179 >> 8) + (int)(day.fog[2] * .55f) : b->b};
    b->r = snow_mix(from[0], snow_mix(138 + up, 222, white), k);
    b->g = snow_mix(from[1], snow_mix(186 + up * 3 / 4, 229, white), k);
    b->b = snow_mix(from[2], snow_mix(220 + up / 2, 243, white), k);
    b->side = snow_mix(b->side >> 11, 118 >> 3, k) << 11 | snow_mix(b->side >> 5 & 63, 158 >> 2, k) << 5 | snow_mix(b->side & 31, 196 >> 3, k);
    b->h += (-1.1f - b->h) * k * (1 / 256.0f);
    b->kind = (b->kind & ~15) | K_PLAIN;
}
float snow_at(float x, float z) {
    if (weather.line <= 0) return 0;
    const int ix = floor_int(x / 4), iz = floor_int(z / 4);
    return snow_lies(snow_order(ix * 4 + 2, iz * 4 + 2, ix, iz, 0)) * (1 / 256.0f);
}

const uint8_t SNOW_ON_PROP[sizeof(PROPS) / sizeof(PROPS[0])] = {
    [PROP_COTTAGE] = 8, [PROP_TENT] = 10,
    [PROP_GANTRY] = 1, [PROP_ARCH] = 1, [PROP_ROOF] = 2, [PROP_WHEEL0] = 1, [PROP_WHEEL1] = 1, [PROP_WHEEL2] = 1, [PROP_MAST] = 1,
    [PROP_LAMP] = 1, [PROP_HYDRANT] = 1, [PROP_MAILBOX] = 1, [PROP_SUBWAY] = 1, [PROP_TANK] = 2, [PROP_ISLE] = 1, [PROP_LIGHT] = 1, [PROP_CRANE] = 6, [PROP_CRANE_OLD] = 1, [PROP_CRANE_IRON] = 1, [PROP_LIGHT_OLD] = 1,
    [PROP_OAK] = 5, [PROP_LIME] = 4, [PROP_BIRCH] = 4, [PROP_PINE] = 6, [PROP_PINE2] = 5, [PROP_CHERRY] = 5, [PROP_CHERRY2] = 4, [PROP_MAPLE] = 5,
    [PROP_FAR1] = 3, [PROP_FAR2] = 4, [PROP_BUSH] = 3, [PROP_BUSH2] = 2, [PROP_ROCK] = 2, [PROP_SUNFLO] = 1,
    [PROP_SIGN] = 1, [PROP_POST] = 1, [PROP_FENCE] = 1, [PROP_LANTERN] = 1, [PROP_RAIL] = 1, [PROP_CROW] = 1, [PROP_HAY] = 2, [PROP_LOG] = 3,
    [PROP_MILL0] = 1, [PROP_MILL1] = 1, [PROP_MILL2] = 1, [PROP_MILL3] = 1,
    [PROP_SHEEP0R] = 1, [PROP_SHEEP0L] = 1, [PROP_SHEEP1R] = 1, [PROP_SHEEP1L] = 1,
    [PROP_OAKW] = 1, [PROP_LIMEW] = 1, [PROP_BIRCHW] = 1, [PROP_CHERRYW] = 1, [PROP_CHERRY2W] = 1, [PROP_MAPLEW] = 1,
    [PROP_DRY] = 1, [PROP_SUNFLOW] = 1, [PROP_REEDW] = 1, [PROP_CROWW] = 1, [PROP_HAT] = 1, [PROP_FIR] = 1, [PROP_STONE] = 1, [PROP_PARROT] = 1, [PROP_BENCH] = 1, [PROP_CAN] = 1, [PROP_HILL] = 1, [PROP_STONES] = 1, [PROP_BLOCK] = 1, [PROP_MELON] = 1, [PROP_FERN] = 1,
};
// The drawings are lit from above, and what is open to the light is open to the snow.
const uint8_t SNOW_WHERE_LIT[sizeof(PROPS) / sizeof(PROPS[0])] = {
    [PROP_PINE] = 130, [PROP_PINE2] = 130, [PROP_FIR] = 130, [PROP_FAR1] = 160, [PROP_FAR2] = 130, [PROP_BUSH] = 160, [PROP_BUSH2] = 160,
    [PROP_OAKW] = 1, [PROP_LIMEW] = 1, [PROP_BIRCHW] = 1, [PROP_CHERRYW] = 1, [PROP_CHERRY2W] = 1, [PROP_MAPLEW] = 1,       // snow_stays
};
static int in_time(const Run* r, int seed) { return weather.cover * 1.32f - .15f > rand01(r->from, r->row, seed); }
int snow_roof(int id, const Run* r) {
    const uint8_t* c = PROP_RGB[r->color];
    const int house = id == PROP_COTTAGE, row = r->row - (house ? 2 : 0);
    if (id >= PROP_OAKW && id <= PROP_MAPLEW) return snow_stays(id, r) && in_time(r, 81);        // the upper side of a bough
    if (SNOW_WHERE_LIT[id] && c[1] >= SNOW_WHERE_LIT[id] && c[1] > c[0]) return in_time(r, 81) ? 1 + ((r->from + r->row) % 3 == 0) : 0;
    if (house && r->row == 21) return in_time(r, 81);          // his window boxes
    if (row < 0 || row >= SNOW_ON_PROP[id]) return 0;
    if (house && c[2] <= c[0] + 30) return 0;                  // that is the chimney
    if (id == PROP_TENT && (c[1] <= c[0] + 20 || c[1] <= 100)) return 0;       // and that is not its canvas
    const float edge = SNOW_ON_PROP[id] * clampf(weather.cover * 1.5f - .25f, 0, 1) - row;     // ragged
    if (edge <= 0 || (edge < 1.5f && edge <= 1.5f * rand01(r->from / 3, id, 78))) return 0;
    return (r->from / 2 + r->row) & 3 ? 1 : 2;
}

// ---- What comes down
//
// Flakes at three distances, each drawn where it is, so whatever stands nearer
// hides them, and none in front of him. They belong to the land: it goes by
// behind him, and they go with it. None is kept. All of them come round again
// after FLAKES_S, and to the side after a whole part of his lap, so none of the
// clocks and places that go back now and then moves one.

#define FLAKES_S 1024
#define FALL 16.0f                     // cells a second
#define WIND 3.2f
static const struct { short z, count; float cells, light; } LAYERS[3] = {{230, 40, 1, .74f}, {140, 26, 1, .88f}, {99, 14, .8f, 1}};
static float flakes_clock(float t) { return (t - sky.flakes_ms) * .001f; }

static float disc[2][3];               // the sun and the moon: where, and how large. Below 0: not there
// They go by as the land does, and on as they were when another place has other numbers for the same spot.
static float land;
static void by_the_land(void) {
    static float was, more;
    const float here = pic.cam_x + stage_top()->base;
    if (fabsf(here - was) > 40) more += was - here;
    more = weather.air <= 0 ? 0 : more - HOME_LAP * floor_int(more / HOME_LAP);
    was = here;
    land = here + more;
}
void weather_prepare(void) {
    for (int k = 0; k < 2; k++) if (!probe_orb(k, disc[k])) disc[k][2] = -1;
    by_the_land();
}
// Pixels from the nearest text that is up at this moment, wherever that is, less
// a few that stay free. On the sun a flake is a speck of dirt, so that counts too.
#define CLEAR 4
static float melting(float x, float y) {
    float room = fmaxf(words_room(x, y) - CLEAR, 0);
    for (int k = 0; k < 2; k++) {
        const float dx = x - disc[k][0], dy = y - disc[k][1], r = disc[k][2];
        if (r > 0 && fabsf(dx) < r + 14 && fabsf(dy) < r + 14) room = fminf(room, fmaxf(sqrtf(dx * dx + dy * dy) - r - 1, 0));
    }
    return room;
}
static void layer_draw(int n) {
    const float z = LAYERS[n].z, zoom = glass.focal / z, half = (glass.right - glass.left) * .5f + 6, view = 2 * half / zoom;
    const int full = (int)fmaxf(LAYERS[n].cells * zoom + .5f, 1), parts = (int)(HOME_LAP / view), every = parts > 0 ? parts : 1;
    const float around = (float)HOME_LAP / every, high = CAMERA_H + (glass.horizon_home - glass.top) / zoom + 2, s = flakes_clock(pic.ms);
    const float wind = floor_int(WIND * FLAKES_S / around + .5f) * around / FLAKES_S;
    const float cam = land + wind * s, low = weather.cover > .5f ? 1.2f : .4f, here = weather.fall * weather.air * 1.1f;
    const int count = (int)(LAYERS[n].count * around / view + .5f);
    float rgb[3];
    for (int i = 0; i < 3; i++) rgb[i] = LAYERS[n].light * (.42f + .58f * weather.tint[i]);
    // By day the sky is dark high up, and a flake on it passes for a star: only few begin there, the others grow on their way down.
    const float few = .8f * (1 - day.night), black = glass.top + .25f * (glass.horizon_home - glass.top), glows = 2.2f / (glass.horizon_home - glass.top);
    const uint16_t color = rgb565(240 * rgb[0], 244 * rgb[1], 255 * rgb[2]);
    for (int i = 0; i < count; i++) {
        const float chance = rand01(i, n, 7);
        if (chance >= here) continue;
        const int rounds = (int)(FLAKES_S * FALL / (high * (.85f + .3f * rand01(i, n, 301))));
        float v = s * ((float)rounds / FLAKES_S) + rand01(i, n, 302);
        const int round = floor_int(v);
        v -= round;
        const float h = high * (1 - v);
        if (h < low) continue;                                 // it has landed
        float x = (rand01(i, wrap_int(round, rounds), 303 + n) * around - cam + 2.5f * sine(v * 1.6f + i * .3f)) / around;
        x = CENTER + ((x - floor_int(x)) * around - around * .5f) * zoom;
        if (x < glass.left - full || x > glass.right) continue;
        const float y = screen_y(h, zoom), there = (here * (1 - few * clampf(1 - (y - black) * glows, 0, 1)) - chance) * 10;      // smaller first, then gone
        if (there <= 0) continue;
        // They melt near the words. Never darker instead: against the glow that is dirt.
        const float room = fminf(melting(x + full * .5f, y + full * .5f), (y - glass.top + 40) * .5f - 12 * rand01(i, n, 304)) / 3;
        const int size = (int)fminf(fminf(room, full), there < 1 ? there * full + 1 : full);
        if (size <= 0) continue;
        const int px = floor_int(x) + (full - size) / 2, py = floor_int(y) + (full - size) / 2;
        shape_rect(px, py, px + size, py + size, color);
    }
}
void flakes_before(int k) {
    if (weather.fall <= 0 || weather.air <= 0) return;
    for (int n = 0; n < 3; n++)
        if (rows[k].far_z <= LAYERS[n].z && (k == row_count - 1 || rows[k + 1].far_z > LAYERS[n].z)) layer_draw(n);
}
void weather_younger(float by) {
    clock_back(&weather.since_ms, by);
    clock_back(&sky.said_ms, by);
    sky.flakes_ms -= by;
    while (sky.flakes_ms <= -1000.0f * FLAKES_S) sky.flakes_ms += 1000.0f * FLAKES_S;
}

// ---- What gives way

int weather_petal(float age) {
    const int before = pic.ms - age * 1000 < weather.since_ms;
    return in_bloom() ? !before : before;
}
enum { HERE, LEAVES, AWAY };
static int in_view(float from_middle) { return fabsf(from_middle) < 66 * glass.wide; }
int weather_butterfly(int i, float* x, float cx) {
    const int fair = weather.fall <= 0 && weather.cover <= 0, seen = in_view(*x + sky.butterflies[i].flown - cx);
    uint8_t* const state = &sky.butterflies[i].state;
    if (*state == HERE && !fair) *state = seen ? LEAVES : AWAY;
    else if (*state != HERE && !seen) {                        // they only come back where nobody sees it
        sky.butterflies[i].flown = 0;
        *state = fair && !in_view(*x - cx) ? HERE : AWAY;
    }
    *x += sky.butterflies[i].flown;
    return *state != AWAY;
}
int weather_his_butterfly(float from_middle) {
    if (!in_view(from_middle)) sky.his_is_flake = weather.fall > 0 || weather.cover > 0;
    return sky.his_is_flake;
}