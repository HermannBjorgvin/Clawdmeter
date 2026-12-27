// The day over his home: its light, who else is about, and how much of the
// limits is used. The computer says so (vg_now). As long as nobody does, the
// world makes up days of its own, four minutes long.
#include "world_internal.h"
#include "world_sun.h"
#include "world_weather.h"
#include <stdio.h>
#include <string.h>

#define OWN_DAY_MS 240000.0f

struct Day day;
struct Butterfly butterfly;
float robins_ms, bunny_ms;
VgNow told;
int is_told;
struct Lamp lamps[MAX_LAMPS];
int lamp_count;
int vg_level = -1;

static float fog[3], blue[3], clear;   // of the hour
static float told_hour;                // the clock walks there by the shortest way,
static float season, to_season;        // and the season to that of the date (world_sun.h)
static struct {
    float session, week, fable;        // percent used
    float session_h;                   // hours since the window began
    float week_from;                   // how far the week was at 6:00 of the first day
} made;

// ---- The light

uint32_t day_epoch(void) { return !is_told ? vg_epoch + day.days * 86400 + (uint32_t)(day.hour * 3600) : told.epoch; }
static float season_told(void) { return sun_season(is_told ? told.epoch : 0); }
float sun_now(void) { return sun_hour(hour_of_day(), season); }

// L_CLEAR: how much of the sky is a blue day, and L_BLUE its colour high up (day.clear, day.blue). Without it that is the glow over the land.
enum { L_HOUR, L_TINT, L_FOG = 4, L_NIGHT = 7, L_CLEAR, L_BLUE };
#define N_LIGHTS 14
static const float LIGHTS[N_LIGHTS][12] = {
    {0, .36f, .44f, .74f, 9, 14, 36, 1, 0, 9, 14, 36},
    {4.6f, .36f, .44f, .74f, 9, 14, 36, 1, 0, 9, 14, 36},
    {5.8f, .74f, .62f, .74f, 132, 74, 84, .55f, 0, 56, 84, 150},
    {7.0f, 1.02f, .90f, .80f, 142, 108, 84, 0, 0, 56, 96, 168},
    {8.0f, 1.04f, .98f, .92f, 218, 190, 172, 0, .70f, 74, 122, 188},
    {9.2f, 1.02f, 1.02f, .97f, 140, 192, 226, 0, 1, 58, 128, 206},
    {15.5f, 1.02f, 1.02f, .97f, 140, 192, 226, 0, 1, 58, 128, 206},
    {16.6f, 1.08f, 1.0f, .86f, 250, 214, 152, 0, 1, 70, 132, 200},
    {17.6f, 1.10f, .94f, .74f, 255, 186, 96, 0, .95f, 64, 112, 190},
    {18.8f, 1.07f, .84f, .67f, 248, 150, 76, .02f, .85f, 58, 86, 164},       // the sun is still over the roofs: no brown yet
    {19.2f, 1.06f, .76f, .62f, 176, 84, 44, .05f, 0, 46, 70, 150},
    {20.3f, .66f, .50f, .68f, 96, 44, 74, .55f, 0, 30, 44, 110},
    {21.5f, .38f, .46f, .76f, 14, 18, 46, 1, 0, 9, 14, 36},
    {24, .36f, .44f, .74f, 9, 14, 36, 1, 0, 9, 14, 36},
};
static float light_at(float hour, int what) {
    int i = 0;
    while (i < N_LIGHTS - 2 && hour >= LIGHTS[i + 1][L_HOUR]) i++;
    const float u = ease((hour - LIGHTS[i][L_HOUR]) / (LIGHTS[i + 1][L_HOUR] - LIGHTS[i][L_HOUR]));
    return LIGHTS[i][what] + (LIGHTS[i + 1][what] - LIGHTS[i][what]) * u;
}

static struct { float much, rgb[3]; } hall;            // 1: the air is that of a hall (Place.over)
// What the light of the hour does to something z cells behind him, where it is
// not his home. Near him less, or he and what he is in would stand out.
void day_light(float z, float* rgb) {
    const float far = .15f + .85f * clampf((z - 20) / 200, 0, 1);
    for (int i = 0; i < 3; i++) rgb[i] = 1 + (day.tint[i] - 1) * far;
}

// home, while it comes or goes: a lamp has as much light as there is of what carries it.
static void lamp_add(const Stage* home, float x, float z, float reach, float power, const float* rgb) {
    if (over_the_line((int)(home - stages), x - home->base, z)) return;
    if (stage_count > 1) power *= stage_grown((int)(home - stages), x - home->base, z + LANE_Z);
    if (power <= 0 || lamp_count == MAX_LAMPS) return;
    lamps[lamp_count].x = x;
    lamps[lamp_count].z = z;
    lamps[lamp_count].rgb = rgb;
    lamps[lamp_count].inv_r2 = 1 / (reach * reach);
    lamps[lamp_count++].power = power;
}
static const float warm[3] = {1.18f, .80f, .40f};
void day_lamps(float ms) {
    const Stage* home = stage_of(PLACE_HOME);
    lamp_count = 0;
    if (!home || day.night <= .02f) return;
    // The change looks from further off where he is than he would.
    const float wide = change.on ? glass.wide * 1.45f : glass.wide, cx = (change.on ? pic.cam_x : follow.cam_x) + home->base, reach = 70 * wide;
    for (int i = floor_int((cx - reach) / LANTERN_STEP) - 1; i * LANTERN_STEP < cx + reach && lamp_count < 5; i++)
        if (fabsf(lantern_x(i) - cx) < reach) {
            const float* rgb = warm;
            const float on = town_lamp_on(i, &rgb);
            lamp_add(home, lantern_x(i) + 2, 9, 36, .92f * on * day.night, rgb);
        }
    float x = on_this_lap(DOOR_X, cx);
    if (fabsf(x - cx) < 120 * wide) lamp_add(home, x, 40, 46, .80f * day.night * (1 - .5f * ease(night.lights_out) - .5f * ease(night.dark)) * clampf(town.care * 4 - .8f, .35f, 1), warm);         // one window stays lit
    x = on_this_lap(MONUMENT_X, cx);   // the gold on it
    if (fabsf(x - cx) < 100 * wide) lamp_add(home, x + 4, 12, 30, .30f * day.night, warm);
    x = on_this_lap(FIRE_X, cx);
    if (fabsf(x - cx) < 130 * wide) lamp_add(home, x, 16, 62, (1.15f + .10f * sine(ms / 310) + .07f * sine(ms / 173)) * day.night, warm);
    static const float flood[3] = {.95f, .92f, .86f};
    for (int i = 0; i < N_ADDRESSES; i++) {                  // where they wait for him the lights are on
        const Address* a = &ADDRESSES[i];
        x = on_this_lap(a->x, cx) + (a->laid.left + a->laid.right) / 2;
        if (fabsf(x - cx) < 190 * wide && arena_full(a)) lamp_add(home, x, 46, 78, (1.05f - .50f * weather.cover) * day.night, flood);
    }
}

// ---- The computer says

void vg_now(const VgNow* n) {
    if (!is_told && n->hour < 0) day.hour = told_hour = 10;
    told = *n;
    is_told = 1;
    if (n->hour >= 0) {
        told_hour = 24 * floor_int(day.hour / 24) + n->hour;
        if (told_hour - day.hour > 12) told_hour -= 24;
        if (day.hour - told_hour > 12) told_hour += 24;
    }
}
static float hours_to_told(void) {
    if (told.hour < 0) return 0;
    const float d = told_hour - day.hour;
    return fabsf(d) < .0006f ? d : clampf(d * .003f, -.014f / sun_haste(season), .014f / sun_haste(season));       // the sun is never faster than that
}

// ---- Nobody says anything: a day of our own

static float own_hours(void) { return day.days * 24 + day.hour - 6; }         // since 6:00 of the first day
static float own_week(void) { return made.week_from + own_hours() / 1.68f; }
static int own_level(float used, float even) { return used >= 100 ? 3 : used > even + 1 ? 2 : 1; }
static int own_percent(float used) { return used > 0 && used < 1 ? 1 : (int)used; }
static void own_numbers(void) {
    const float hour = hour_of_day(), week = own_week();
    const int now = (int)(hour * 12);          // in steps of five minutes
    snprintf(told.clock, sizeof(told.clock), "%d:%02d", now / 12, now % 12 * 5);
    told.none = told.stale = 0;
    told.word[0] = told.name = 0;
    told.epoch = 0;
    told.used[0] = own_percent(made.session);
    told.used[1] = own_percent(made.week);
    told.fable = (int)made.fable;
    told.pace[0] = made.session_h * 20;
    told.pace[1] = week;
    told.level[0] = own_level(made.session, made.session_h * 20);
    told.level[1] = own_level(made.week, week);
}
// A morning's work, lunch, a hard afternoon, the evening off.
static int own_busy(float hour) {
    if (made.session >= 100) return 0;
    if (hour >= 9 && hour < 12) return 1;
    if (hour >= 13 && hour < 15.5f) return 2;
    return hour >= 15.5f && hour < 17.5f;
}
static void own_day(float hour, float dh, unsigned n) {
    static const float rates[3] = {3, 16, 36};     // percent an hour
    if ((n & 31) == 1) own_numbers();
    day.busy = vg_level >= 0 ? vg_level : own_busy(hour);
    const float before = made.session;
    made.session += rates[day.busy] * dh;
    if (made.session > 100) made.session = 100;
    made.week += (made.session - before) * .10f;
    made.fable += (made.session - before) * .12f;
    if (made.week > 100) made.week = 100;
    if (made.fable > 100) made.fable = 100;
    made.session_h += dh;
    if (made.session_h >= 5) {
        made.session_h -= 5;
        made.session = 0;
        cheer_pending = 1;
    }
    if (own_week() >= 100) {
        made.week_from -= 100;
        made.week = made.fable = 0;
    }
    // Twice a day somebody has to say yes to something.
    if (vg_level < 0 && ((hour - dh < 10.8f && hour >= 10.8f) || (hour - dh < 19.0f && hour >= 19.0f))) vg_call(4500);
}

// ---- Who else is about

// A butterfly that likes him.
static void butterfly_tick(float t, float x) {
    float to_x, to_y, most = 1000;
    if (player.act == ACT_CHASE) {
        // Over his head, but never behind the header. Where there is no room
        // between the two, beside him.
        const int up = clawd_airborne(KEYS[player.key].anim, KEYS[player.key].frame);
        const float high = glass_ceiling(BUTTERFLY_Z, 1) - PROPS[PROP_BFLYA0].h, room = fminf(high, 28) - 2;
        const int beside = room < 20;
        to_x = x + (beside ? 21 + 3 * sine(t / 1900) : 7 * sine(t / 1900));
        to_y = fminf(up ? 26 : 22, room) + 2 * sine(t / 700);
        most = glass_ceiling(BUTTERFLY_Z, 0) - PROPS[PROP_BFLYA0].h;
        to_y = fminf(to_y, most);
    } else {
        to_x = ZONE_MEADOW * ZONE_W + 150 + 16 * sine(t / 6100);
        to_y = 11 + 4 * sine(t / 2300);
    }
    const float dx = lap_delta(to_x - butterfly.x);
    if (fabsf(dx) > 150) {
        butterfly.x = to_x;
        butterfly.y = to_y;
    } else {
        butterfly.x += clampf(dx * 2.2f, -20, 20) * TICK * .001f;
        butterfly.y += clampf((to_y - butterfly.y) * (butterfly.y > most ? 24 : 4), -140, 46) * TICK * .001f;
    }
}
// Robins and a rabbit that don't wait for him. They are back when he is far.
static void fright_tick(float* fright_ms, float t, float distance, float dares) {
    if (*fright_ms >= NEVER && distance < dares) *fright_ms = t;
    if (distance > 200) *fright_ms = NEVER;
}

void day_tick(float t, unsigned n) {
    const float dh = is_told ? hours_to_told() : TICK / OWN_DAY_MS * 24;
    day.hour += dh;
    // After a year of hours a float can't tell ten minutes any more, and the sun
    // would be that late. In ten days it can tell seconds.
    if (day.hour >= 240) {
        day.hour -= 240;
        told_hour -= 240;
        day.days += 10;
    }
    const float hour = hour_of_day(), other = to_season - season;
    season = fabsf(other) < .0005f ? to_season : season + clampf(other * .003f, -.003f, .003f);
    if ((n & 15) == 1) {
        to_season = season_told();
        const float sun = sun_now();
        for (int i = 0; i < 3; i++) {
            day.tint[i] = light_at(sun, L_TINT + i);
            fog[i] = light_at(sun, L_FOG + i);
            blue[i] = light_at(sun, L_BLUE + i);
        }
        clear = light_at(sun, L_CLEAR);
        day.night = light_at(sun, L_NIGHT);
    }
    static const float brighter[3] = {44, 60, 82}, cloudy[2][3] = {{124, 142, 162}, {74, 92, 116}};
    const Stage* over = stage_over(t);
    const Over* o = &PLACES[over->place].over;
    day.high = toward(day.high, over->place == PLACE_SKY, TICK / 650);
    for (int i = 0; i < 3; i++) {
        // While it snows a day is grey: white flakes before a white sky nobody would see.
        const float grey = .85f * weather.fall * (1 - day.high) * clear, low = fog[i] + (cloudy[0][i] - fog[i]) * grey, up = blue[i] + (cloudy[1][i] - blue[i]) * grey;
        const float outside = fminf(low + brighter[i] * day.high * (1 - .8f * day.night) * (1 - .75f * clear), 255);
        day.fog[i] = outside + (hall.rgb[i] - outside) * hall.much;
        day.blue[i] = up + (hall.rgb[i] - up) * hall.much;
    }
    day.clear = clear * (1 - hall.much);
    if (is_told) day.busy = vg_level < 0 ? 0 : vg_level;
    else own_day(hour, dh, n);

    const Stage* s = stage_top();
    const int there = t > s->t0 + 250, home = s->place == PLACE_HOME && there;
    if (day.air <= 0) hall.much = o->kind == HALL;
    if (o->kind == HALL) {             // straight from one hall into another its light changes as slowly as any
        const float rgb[3] = {o->r, o->g, o->b}, most = hall.much > 0 && day.air > 0 ? 60 * TICK / 650 : 255;
        for (int i = 0; i < 3; i++) hall.rgb[i] = toward(hall.rgb[i], rgb[i], most);
    }
    if (door_hides()) {                // behind the front of a house nobody sees it change
        const int kind = PLACES[door_leads()].over.kind;
        day.sky = kind == OUTDOORS;
        day.air = kind != ROOM;
    } else {
        day.sky = toward(day.sky, o->kind == OUTDOORS, TICK / 650);
        day.air = toward(day.air, o->kind != ROOM, TICK / 650);
    }
    if (o->kind != ROOM) hall.much = toward(hall.much, o->kind == HALL, TICK / 650);
    const float x = lap_x(player_x(t));
    day.path_h = s->place == PLACE_HOME ? under_him(x, player_deep(t)) : 0;
    butterfly_tick(t, x);
    if (home) {
        fright_tick(&robins_ms, t, fabsf(lap_delta(x - (ZONE_HILLS * ZONE_W + 18))), 24);
        if (scenes_friends()) bunny_ms = NEVER;
        else fright_tick(&bunny_ms, t, fabsf(lap_delta(x - (ZONE_WOOD * ZONE_W - 4))), 8);
    }
}

void day_reset(void) {
    made.session = 9;
    made.week = 33;
    made.fable = 40;
    made.week_from = 45;
    made.session_h = 2.6f;
    day.sky = day.air = 1;
    day.high = hall.much = 0;
    robins_ms = bunny_ms = NEVER;
    butterfly.x = ZONE_MEADOW * ZONE_W + 150;
    butterfly.y = 12;
    day.days = 0;
    if (is_told) day.hour = told.hour >= 0 ? told.hour : 10;
    else {
        day.hour = 5.6f;
        own_numbers();
    }
    told_hour = day.hour;
    season = to_season = season_told();
}
void day_younger(float by) {
    clock_back(&robins_ms, by);
    clock_back(&bunny_ms, by);
}
