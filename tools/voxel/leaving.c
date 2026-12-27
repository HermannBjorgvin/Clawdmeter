// Does every place leave as the rule says (above stage_over() in world_internal.h)? From home
// to every place and back, from every place straight on to every other one, and
// an alert in every place, by day and at night. Knows the inside of the renderer.
//
//   leaving <w> <h> <corner>
//
// In every picture in which the ground turns:
// - The sun, the moon and the sky stay as they are if the next place has the same,
//   and otherwise go from the one to the other: never back and forth, no jump.
//   The same for the northern lights, and into a room they set with the moon.
// - No other sky while something of the old place is still up.
// - Between two places of his town (Stage.spreads) the horizon stays, and that
//   moment begins for each thing when the ground gets to it.
// - Nothing of it is up after a moment: no wall, no tower, no cloud, no sign out in
//   the sea, no post under his cloud. What was a wall is not a black stump then,
//   and the dark behind a room is not left under a sky that is lit. No light on the
//   ground from a lamp that is gone.
// - Through a door (world_door.c) it is another matter: there the room stands behind
//   the house, and all of the one is there until the other is all he sees.
// - When he flies off the land falls from its far end, all of it while he looks, and
//   no band across the glass is drawn over the land below.
//
// - Called in a room he stays in it (indoors() in world_map.c): no other place comes, not for one picture, until he
//   has been at the glass and is back. Then he goes on in there, or leaves by the door.
//
// On stdout a line for each thing it has to say, as matrix.c.
#include "world_places.h"
#include "world_shapes.h"
#include "world_weather.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FRAME (1000 / 30.0f)
#define GOES_IN 450                    // ms: by then nothing stands any more. A number of its own, so that nobody makes it longer by the way
#define LOW 6                          // cells: nothing that stands

static int problems, changes, pictures;
static char trip[60];
// Each kind once for each trip.
static uint32_t said;
static void say(int kind, const char* what, float ms, const char* text) {
    if (said >> kind & 1) return;
    said |= 1u << kind;
    problems++;
    printf("problem\t%s\t%s\t%s, %.0f ms after the ground began to turn\n", what, trip, text, ms);
}
enum { CALLED_OUT, NEVER_CAME, FLINCHES, BACK_AND_FORTH, JUMPS, OTHER_SKY, STANDS, THING, CLOUD, STUMP, DARK, NEAR_FIRST, FALLS_LONG, BAND, AURORA, LINE, LIGHTS };

static struct { float t0, sky, air, rgb[3]; int sky_way, air_way; } was;
static void sky_now(float* rgb) { for (int i = 0; i < 3; i++) rgb[i] = day.fog[i] * day.air; }
static float farthest(const float* a, const float* b) { return fmaxf(fabsf(a[0] - b[0]), fmaxf(fabsf(a[1] - b[1]), fabsf(a[2] - b[2]))); }
static int turns(float now, float before, int* way) {
    const int to = now > before + .001f ? 1 : now < before - .001f ? -1 : 0;
    const int wrong = to && *way && to != *way;
    if (to) *way = to;
    return wrong;
}

// He is called in a room, and answered at the glass. The room is all there is meanwhile.
static void called_in(int act) {
    const int place = act_place(act);
    int came = 0;
    vg_call(1500);
    for (float ms = 0; ms < 20000; ms += FRAME) {
        vg_step(FRAME);
        pictures++;
        came |= player.act == ACT_CALL_HERE && player_distance(pic.ms) < 40;
        if (stage_top()->place != place || stage_top()->door) {        // the one he came from may still be going down behind it, or he is in the hall
            if (came && !vg_calling()) return;           // he leaves by the door
            say(CALLED_OUT, "called in a room", ms, came ? "another place comes, and he is still at the glass" : "another place comes, and he isn't at the glass yet");
            return;
        }
        if (came && !vg_calling()) return;
    }
    say(NEVER_CAME, "called in a room", 0, "he never came to the glass, or never went back from it");
}

// So many ms ago the ground got to x, z of the world, or began to turn at all.
static float since_there(float x, float z) {
    const Stage* s = stage_top();
    const float dx = x - s->from_x, dz = z - s->from_z;
    return pic.ms - s->t0 - (s->spreads ? sqrtf(dx * dx + dz * dz) / s->speed * 1000 : 0);
}
// How many things are there of the places he has left.
static int old_things(int* which) {
    int n = 0;
    for (prop_stage = 0; prop_stage < stage_count - 1; prop_stage++) {
        const Stage* s = &stages[prop_stage];
        prop_count = 0;
        if (PLACES[s->place].props) PLACES[s->place].props(s, pic.cam_x + s->base, (pic.ms - s->t0) * .001f);
        for (int i = 0; i < prop_count; i++) if (props[i].grown > .02f && (!stage_top()->spreads || since_there(props[i].x, props[i].z) > GOES_IN)) { n++; *which = props[i].id; }
    }
    places_props();
    return n;
}
static int across(void) {
    int n = 0;
    for (int i = 0; i < shape_count[0]; i++) n += shapes[i].kind == SHAPE_FILL && shapes[i].xl <= glass.left * 32 && shapes[i].xr >= glass.right * 32;
    return n;
}

// How much of the picture the northern lights cover: what is drawn with them and not without.
static float covered(void) {
    double area = 0;
    shapes_reset();
    this_core = 0;
    sky_draw();
    for (int i = 0; i < shape_count[0]; i++) if (shapes[i].kind == SHAPE_FILL) area += (double)(shapes[i].xr - shapes[i].xl) / 32 * (shapes[i].y1 - shapes[i].y0);
    shapes_reset();
    return (float)area;
}
static float aurora_now(void) {
    const float much = weather.aurora;
    if (much <= 0) return 0;
    const float with = covered();
    weather.aurora = 0;
    const float without = covered();
    weather.aurora = much;
    return with - without;
}
// And the coloured lights of Advent on the ground of his home, at most.
static float lights_now(void) {
    float most = 0;
    if (winter_lights) for (float x = DOOR_X - 24; x < DOOR_X + 84; x += 4) for (float z = 4; z < 56; z += 4) {
        float rgb[3] = {0, 0, 0}, white[3] = {0, 0, 0};
        lamp_light(x, z, rgb);
        lamp_light_white(x, z, white);
        most = fmaxf(most, farthest(rgb, white));
    }
    return most;
}

static void check(void) {
    char text[120];
    static float aurora_was, aurora_first;
    const float aurora = aurora_now();
    const Stage* s = stage_top();
    const int top = stage_count - 1;
    const float ms = pic.ms - s->t0;
    float rgb[3];
    sky_now(rgb);
    if (!top) { memcpy(was.rgb, rgb, sizeof(rgb)); was.sky = day.sky; was.air = day.air; was.t0 = 0; aurora_was = aurora_first = aurora; return; }
    static float from[3];
    static int first;                  // it was the only place before this one
    if (s->t0 != was.t0) {
        was.t0 = s->t0;
        was.sky_way = was.air_way = 0;
        memcpy(from, was.rgb, sizeof(from));
        first = top == 1;
        changes++;
    }
    pictures++;
    if (way_in.on) {                   // he goes through a door: both places stand, one behind the other, and as long as there is anything to see beside the front of the house it is the sky of the first
        if (way_in.z > 60 && (day.sky < .999f || day.air < .999f || farthest(rgb, was.rgb) > 24)) {
            snprintf(text, sizeof(text), "sky %.2f, air %.2f, a jump of %.0f: and the house he goes into or comes out of still stands under it", day.sky, day.air, farthest(rgb, was.rgb));
            say(FLINCHES, "the sky flinches", ms, text);
        }
        was.sky = day.sky;
        was.air = day.air;
        was.sky_way = was.air_way = 0;
        memcpy(was.rgb, rgb, sizeof(rgb));
        aurora_was = aurora_first;
        return;
    }
    const int here = PLACES[s->place].over.kind, there = PLACES[stages[top - 1].place].over.kind;

    // ---- The sky
    if (first && here == OUTDOORS && there == OUTDOORS && (day.sky < .999f || day.air < .999f)) {
        snprintf(text, sizeof(text), "the sun, the moon or the sky are at %.0f %%, and it is the same sky in both places", 100 * fminf(day.sky, day.air));
        say(FLINCHES, "the sky flinches", ms, text);
    }
    if (turns(day.sky, was.sky, &was.sky_way) | turns(day.air, was.air, &was.air_way)) say(BACK_AND_FORTH, "the sky flinches", ms, "its light goes one way and then the other");
    if (farthest(rgb, was.rgb) > 24) {
        snprintf(text, sizeof(text), "its colour jumps by %.0f in one picture", farthest(rgb, was.rgb));
        say(JUMPS, "the sky jumps", ms, text);
    }
    if (first && aurora_first > 0 && !vg_calling()) {
        if (here == OUTDOORS && there == OUTDOORS ? fabsf(aurora - aurora_first) > .15f * aurora_first : fabsf(aurora - aurora_was) > .36f * aurora_first) {        // it sets as fast as the moon
            snprintf(text, sizeof(text), "the northern lights cover %.0f %% of what they did, %.0f %% in the picture before", 100 * aurora / aurora_first, 100 * aurora_was / aurora_first);
            say(AURORA, "the sky flinches", ms, text);
        }
        float moon[3];
        if (aurora > .01f * aurora_first && !probe_orb(1, moon)) say(LINE, "a line in the sky", ms, "the moon has set, and the northern lights are still there");
    }
    aurora_was = aurora;
    was.sky = day.sky;
    was.air = day.air;
    memcpy(was.rgb, rgb, sizeof(rgb));

    // ---- What stood there
    int tall = 0, clouds = 0, stumps = 0, dark = 0, which = 0;
    float high = 0, standing = 0, falling = FAR_Z;       // how far the land reaches that stands, and where the nearest is that falls
    int fell = 0, falls = 0;
    const int flies = s->place == PLACE_SKY && stages[top - 1].place != PLACE_SKY;
    for (int k = 0; k < row_count; k++) for (int i = 0; i < rows[k].count; i++) {
        const Block* b = &row_blocks[k][i];
        if (is_gone(b->h) || b->kind >> 4 >= top) continue;
        const int kind = block_kind(b);
        if (kind == K_CLOUD) { clouds++; continue; }
        if ((b->h > LOW || kind == K_TOWER || kind == K_RACK) && kind != K_DECK && s->spreads && since_there((rows[k].first + i + .5f) * rows[k].size, rows[k].z + rows[k].size * .5f) <= GOES_IN) continue;
        if (b->h > LOW && kind != K_DECK) { tall++; high = fmaxf(high, b->h); }
        else if ((kind == K_TOWER || kind == K_RACK) && b->h > 0 && !light_block(b)) stumps++;      // one of light has no dark in it
        if (kind <= K_BANK && !(b->r | b->g | b->b)) dark++;
        if (!flies || first == 0) continue;
        if (b->h > -2) standing = fmaxf(standing, rows[k].far_z);
        if (b->h < -30) { falling = fminf(falling, rows[k].near_z); fell++; }
        falls++;
    }
    const int things = old_things(&which);
    if (first && farthest(rgb, from) > 3 && (tall || things) && ms < GOES_IN) say(OTHER_SKY, "another sky", ms, "the sky is the next place's already, and what stood in the old one is still up");
    if (ms > GOES_IN && tall) {
        snprintf(text, sizeof(text), "%d blocks of the old place still stand, up to %.0f cells high", tall, high);
        say(STANDS, "it still stands", ms, text);
    }
    if (ms > GOES_IN && things) {
        snprintf(text, sizeof(text), "%d things of the old place still stand%s", things, which == PROP_SIGN ? ", his address too" : which == PROP_MAILBOX ? ", a mailbox too" : "");
        say(THING, "it still stands", ms, text);
    }
    if (ms > GOES_IN && !s->spreads && first && stages[0].place == PLACE_HOME && lights_now() > .02f) say(LIGHTS, "it still stands", ms, "the coloured lights of Advent are still on the ground, and what carries them is gone");
    if (ms > GOES_IN && clouds) say(CLOUD, "it still stands", ms, "clouds hang over the next place");
    if (ms > GOES_IN && stumps) say(STUMP, "a black stump", ms, "a front that is down is drawn as if it stood, without the air before it");
    if (first && day.air > .6f && PLACES[stages[0].place].over.kind == ROOM && here != ROOM && dark) say(DARK, "the dark stays", ms, "the dark behind the room lies under a sky that is lit");

    // ---- Off into the sky
    if (!flies || !first) return;
    if (fell && standing > falling + 9) say(NEAR_FIRST, "the land falls", ms, "from him outwards: what falls is in front of what still stands");
    if (falls && ms > 1450) say(FALLS_LONG, "the land falls", ms, "and is still there");
    shapes_reset();
    vg_shapes(0);
    const int all = across();
    shapes_reset();
    this_core = 0;
    sky_draw();
    clouds_land();
    if (all > across() + 1) say(BAND, "a band", ms, "across the whole glass, over the land below");       // one may be a block right before the camera
    shapes_reset();
}

#define AURORA_NIGHT 1798236000u        // 25 December 2026, 22:00: northern lights, if there is snow
static void go(int act, int to, float hour, float x) {
    VgNow n;
    memset(&n, 0, sizeof(n));
    n.hour = hour;
    n.used[0] = n.used[1] = 50;
    if (vg_weather) n.epoch = AURORA_NIGHT;
    vg_now(&n);
    vg_start = x;
    vg_reset();
    said = 0;
    snprintf(trip, sizeof(trip), "%s%s%s at %.0f%s", ACT_NAMES[act], to ? " to " : "", !to ? "" : to < 0 ? "an alert" : ACT_NAMES[to], hour, vg_weather ? " under northern lights" : "");
    int state = 0;
    float in_ms = 0;
    for (float ms = 0; ms < (act == ACT_RACE ? 240000 : act == ACT_SAIL || to == ACT_SAIL ? 150000 : 75000); ms += FRAME) {        // a visit at home is over after 54 s at most, and then he has to be outside for 9. To his boat he walks half a lap, and there; to the race track a whole one, and off it again the ground never turns
        vg_step(FRAME);
        if (!state && ms > 300) { vg_play(act); state = 1; }
        const float there = PLACES[act_place(act)].inside ? 1200 : 2600;        // in a room he does some things for only so long
        if (stage_top()->place != act_place(act) || (to < 0 && stage_top()->door)) in_ms = pic.ms;           // for a call he has to be in the room, not in the hall
        if (state == 1 && stage_top()->place == act_place(act) && (!to || (pic.ms - stage_top()->t0 > there && (to > 0 || !indoors() || pic.ms - in_ms > there)))) {
            if (to > 0) vg_play(to);
            if (to < 0 && indoors()) {
                called_in(act);
                vg_leave();            // and then out by the door
            } else if (to < 0) vg_call(1500);
            state = 2;
        }
        if (state == 2 && stage_top()->place != act_place(act)) state = 3;
        if (state == 3 && stage_count == 1 && (to <= 0 || stage_top()->place == act_place(to) || pic.ms - stage_top()->t0 > 9000)) return;
        if (track_walks() && stage_count > 1) say(30, "the track turns", ms, "nothing rises or goes down while he is there (world_track.c)");
        if (stage_count > 1) { vg_blocks_share(); vg_prep(); }
        check();
    }
    say(31, "no end", 0, "he never came back");
}

// The places on his lap: sent there from anywhere, and needed on the way or not, he plays, and the ground stays as it is.
static void on_his_lap(int act, float hour, float x, float call_ms) {
    VgNow n;
    memset(&n, 0, sizeof(n));
    n.hour = hour;
    n.used[0] = n.used[1] = 50;
    vg_now(&n);
    vg_start = x;
    vg_reset();
    said = 0;
    snprintf(trip, sizeof(trip), "%s from %.0f at %.0f%s", ACT_NAMES[act], x, hour, call_ms > 0 ? " and an alert" : "");
    int sent = 0, called = call_ms <= 0, played = 0;
    for (float ms = 0; ms < 200000; ms += FRAME) {
        vg_step(FRAME);
        if (!sent && ms > 300) { vg_play(act); sent = 1; }
        if (!called && ms > call_ms) { vg_call(1500); called = 1; }
        if (stage_count > 1 && !indoors()) { say(30, "his lap turns", ms, "nothing rises or goes down for what lies on it (world_arenas.c)"); return; }
        if (sent && player.act == act) played = 1;
        else if (played && player.act == ACT_WALK) return;
        check();
    }
    say(31, "no end", 0, "he never played there, or never walked on");
}

int main(int count, char** args) {
    if (count < 4 || !vg_glass(atoi(args[1]), atoi(args[2]), atoi(args[3]))) return 2;
    uint16_t* const bg = malloc((size_t)glass.w * glass.h * 2);
    if (!bg || !vg_init(bg)) return 1;
    vg_level = 0;
    vg_pace = 2;
    if (count > 6) {                   // one of them: act, what then, the hour
        vg_town = 4000;
        go(atoi(args[4]), atoi(args[5]), atof(args[6]), 64);
        printf("%d problems\n", problems);
        return 0;
    }
    for (int i = 0; i < N_ADDRESSES; i++) {
        const Address* a = &ADDRESSES[i];
        for (int age = a->from; a->on_lap && age <= a->to; age++) {
            vg_town = age * 1000 + (age < TOWN_AGES - 1 ? 900 : 0);
            for (int far = 40; far < 1000; far += 420) { on_his_lap(a->act, far & 32 ? 10.5f : 22, a->x - far + HOME_LAP * (a->x < far), 0); on_his_lap(a->act, 10.5f, a->x - 230 + HOME_LAP * (a->x < 230), 1000 * (3 + far / 80)); }
        }
    }
    vg_town = 4000;
    for (int act = 1; act < N_ACTS; act++) {
        if (ACTS[act].kind != KIND_TRIP || act_place(act) == PLACE_HOME) continue;
        for (int x = 0; x < 3; x++) for (int night = 0; night < 2; night++) go(act, 0, night ? 22 : 10.5f, 64 + 330 * x);
        go(act, -1, 10.5f, 64);
        vg_weather = 2;
        for (int x = 0; x < 3; x++) go(act, 0, 22, 64 + 330 * x);
        go(act, -1, 22, 64);
        vg_weather = 0;
        for (int to = 1; to < N_ACTS; to++) if (to != act && ACTS[to].kind == KIND_TRIP && act_place(to) != PLACE_HOME) go(act, to, 10.5f, 64);
    }
    vg_town = 5000;                    // they are of light there
    for (int act = 1; act < N_ACTS; act++) {
        if (ACTS[act].kind != KIND_TRIP || !of_light(act_place(act))) continue;
        go(act, 0, 10.5f, 64);
        go(act, -1, 22, 394);
        vg_weather = 2;
        go(act, 0, 14, 64);
        vg_weather = 0;
    }
    // Through every door, in the ages that have them: right before them, and turned back or sent on in the middle.
    for (int age = 0; age < TOWN_AGES; age++) for (int i = 0; i < N_ADDRESSES; i++) {
        const House* h = ADDRESSES[i].house;
        if (!h || age < h->since) continue;
        const int act = ADDRESSES[i].act;
        vg_town = age * 1000 + 600;
        for (int k = 0; k < 4; k++) {
            vg_weather = k == 2 ? 2 : 0;
            go(act, k == 1 ? -1 : k == 3 ? age % 2 ? ACT_SAIL : ACT_BALL : 0, k & 1 ? 10.5f : 22, h->x - 24);
        }
    }
    vg_weather = 0;
    if (!problems) printf("note\tleaving\t\tfine: the ground turned %d times, %d pictures\n", changes, pictures);
    return 0;
}
