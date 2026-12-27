// How long does a tap take, whatever Clawd is doing? Out of every act at every
// moment of it to the meters, and back into the world however busy it is there,
// with an alert, a cheer, or a change of mind in the middle. And is he in the
// middle of the picture once he is there? And is the land the same land all the
// way, also where the world's x is about to start again? And never the place he
// has left, when he is called back? Knows the inside of the
// renderer.
//
//   waits <width> <height> <corner, -1 round> [try it every so many ms, 170] [and say which took longer than that]
#include "world_change.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

void tool_meters(int w, int h, int round, const VgNow* n, const char* reset0, const char* reset1, const char* word, VgMeters* m);
void tool_him(const char* how, int w, int h, VgMeters* m);

#define STEP 30.0f
#define MOST 3000                      // ms, from the last thing that was asked of it
#define MOST_TURNED 4500               // he has to walk back first, on 320 x 172 the furthest; no tap does that, only the setting
#define MOST_ON_THE_WAY 6000           // the same when he had only just set out for a place or for home
#define MOST_LAND 30
#define MOST_LARGER 1.16f              // of his size from one picture to the next, at a door
#define MOST_HE_GOES 4                 // cells on a round glass from one picture to the next: at a run it is 1.5
#define BESIDE_THE_DOOR 3              // cells he may be from the middle of a doorway while he is in it
#define ASIDE 13.0f                    // cells he may be from the camera: on his fastest ride it is a little less
#define ASIDE_MONUMENT 22.0f           // but opposite the monument it goes 20 ahead of him, for its name, on a soft spring
#define ASIDE_DUCKS 17.0f              // and with the ducks behind him it stays 15 back, so that they are in the picture
#define ASIDE_VOYAGE 17.0f             // and it looks 15 ahead to his boat, and to the quay he makes for (voyage_leads)
#define DUCKS_GO 2000.0f               // ms: so long it takes to come back to him when they are in the water (scenes_lead)

static VgMeters meters;
static float ducks_ms = -1e9f;         // when they were last behind him
static float every = 170, say_over = 1e9f;
static char doing[160];
// The world goes on in one process, and at every moment another one tries a tap.
static struct Found { int bad, changes; float longest[2]; char at[2][160]; } *found;
static int try_it(void) {
    fflush(stdout);
    const pid_t child = fork();
    if (child < 0) exit(3);
    if (!child) {
        alarm(60);                     // it may never come to an end
        return 1;
    }
    int how;
    waitpid(child, &how, 0);
    if (!WIFEXITED(how) || WEXITSTATUS(how)) { found->bad++; printf("%s: it crashed\n", doing); }
    return 0;
}
static void tried(void) { fflush(stdout); _exit(0); }

static void* zeroed(unsigned n, int fast) { (void)fast; return calloc(1, n); }
static void wrong(const char* what, float much) {
    if (found->bad++ < 40) printf("%s: %s, %.0f\n", doing, what, much);
}
static void he(const char* how) {
    tool_meters(glass.w, glass.h, layout.round, &told, "Resets in 1h 36m", "Resets in 3d 18h", "* Elucidating...", &meters);
    if (how) tool_him(how, glass.w, glass.h, &meters);
}
static void step(float ms) {
    vg_step(ms);
    if (scenes_busy()) ducks_ms = pic.ms;
}
// How far the land goes under the picture from one to the next, where that is the same place and both of them have it.
static float land_goes(void) {
    static float was, arrival;
    static int place = -1, there;
    const Stage* s = stage_top();
    const float is = pic.cam_x + s->base, d = s->place == PLACE_HOME ? lap_delta(is - was) : is - was;
    const int same = s->place == place && s->arrival == arrival && change.world && there;
    there = change.world;
    place = s->place;
    arrival = s->arrival;
    was = is;
    return same ? fabsf(d) : 0;
}
// How much larger or smaller he is than in the picture before.
static float he_grows(void) {
    static float was;
    static int there;
    const int is = change.world && change.him >= 0;
    const float g = there && is ? fmaxf(pic.zoom / was, was / pic.zoom) : 1;
    was = pic.zoom;
    there = is;
    return g;
}
// And how far he goes on the glass, where he is the same all the way.
static float he_goes(void) {
    static float was;
    static int there;
    const int is = layout.round && change.world;
    const float x = change.him ? change.him_x : player_x(pic.ms) - pic.cam_x, d = there && is ? fabsf(x - was) : 0;
    was = x;
    there = is;
    return d;
}
// On a glass with corners he goes out of the picture and comes in again, and what he comes into is his home: none of the
// place he was in rises again, only to turn into it.
static int place_rises(void) {
    static float was;
    const float u = vg_change_at();
    int away = 0;
    for (int i = 0; i < stage_count; i++) away |= stages[i].place != PLACE_HOME;
    const int rises = !layout.round && change.world && change.him < 0 && away && !voyage_sails() && u > was + .01f;
    was = u;
    return rises;
}
static int at_a_door;
static float again = 300;              // when he is turned round for the second time, after the first
// To the end of the change. What comes in between begins the wait anew.
enum { NOTHING_ELSE, CALLED, CALLED_AND_CALM, CHEERED, TOLD_TO_PLAY, TURNED, TURNED_TWICE, N_ELSE };
static const char* const ELSE[] = {"", ", called", ", called and answered", ", a cheer", ", another act", ", turned round", ", turned round twice"};
static void cross(int back, int what, float when) {
    const int to = !back;
    float since = 0, t = 0;
    int turns = 0;
    const int on_the_way = !player_settled() || at_a_door;
    if (!vg_change(&meters, back)) { wrong("no change", 0); return; }
    float land = 0, grows = 1, goes = 0;
    int rises = 0;
    he_grows();
    he_goes();
    place_rises();
    for (; vg_changing() == 1 && since < 30000; t += STEP, since += STEP) {
        if (t >= when && t < when + STEP) {
            if (what == CALLED || what == CALLED_AND_CALM) { told.plain = 1; vg_call(120000); }        // the line at the foot says it (voxel.cpp)
            if (what == CHEERED) vg_cheer();
            if (what == TOLD_TO_PLAY) vg_leave();
            if (what == TURNED || what == TURNED_TWICE) vg_change_turn(!vg_change_to_world()), since = 0, turns++;
        }
        if (what == CALLED_AND_CALM && t >= when + 400 && t < when + 400 + STEP) { told.plain = 0; vg_calm(); }
        if (what == TURNED_TWICE && turns == 1 && t >= when + again) vg_change_turn(!vg_change_to_world()), since = 0, turns++;
        step(STEP);
        const float d = land_goes();
        if (t > 0) land = fmaxf(land, d);
        grows = fmaxf(grows, he_grows());
        goes = fmaxf(goes, he_goes());
        rises += place_rises();
    }
    if (rises) wrong("pictures in which a place rises that he has left", rises);
    if (goes > MOST_HE_GOES) wrong(back ? "to the meters, cells he goes at once" : "to the world, cells he goes at once", goes);
    if (at_a_door && grows > MOST_LARGER) wrong(back ? "to the meters, in % his size at once" : "to the world, in % his size at once", 100 * grows);
    if (land > MOST_LAND) wrong(back ? "to the meters, cells the land goes at once" : "to the world, cells the land goes at once", land);
    found->changes++;
    if (since > found->longest[to]) {
        found->longest[to] = since;
        snprintf(found->at[to], sizeof(found->at[to]), "%s%s", doing, ELSE[what]);
    }
    const float most = !turns ? MOST : on_the_way ? MOST_ON_THE_WAY : MOST_TURNED;
    if (since > most || since > say_over) {
        char all[260];
        snprintf(all, sizeof(all), "%s%s at %.0f, u %.2f, %s part %d", back ? "to the meters" : "to the world", ELSE[what], when, vg_change_at(), vg_name(player.act), player.seg);
        if (since > most) wrong(all, since); else printf("%s: %s, %.0f\n", doing, all, since);
    }
    told.plain = 0;
}
// In the world: the camera is with him, now and from now on.
static void with_him(float ms) {
    float cam = pic.cam_x, most = 0, jump = 0, more = 0, beside = 0;       // more: than he may be there
    for (float t = 0; t < ms; t += STEP) {
        step(STEP);
        most = fmaxf(most, fabsf(pic.x - pic.cam_x));
        more = fmaxf(more, fabsf(pic.x - pic.cam_x) - (stage_count && stage_top()->place == PLACE_HOME && fabsf(lap_delta(lap_x(player.x) - REST_X)) < 200 ? ASIDE_MONUMENT : voyage_sails() ? ASIDE_VOYAGE : pic.ms - ducks_ms < DUCKS_GO ? ASIDE_DUCKS : ASIDE));
        const float deep = player_deep(pic.ms);
        if (way_in.on && deep > HOUSE_AT - 6 && deep < HOUSE_AT + 40) beside = fmaxf(beside, fabsf(pic.x - way_in.x));
        if (fabsf(pic.cam_x - cam) < 200) jump = fmaxf(jump, fabsf(pic.cam_x - cam));       // all of it is moved now and then
        cam = pic.cam_x;
    }
    if (more > 0) wrong("cells he is beside the camera", most);
    if (jump > 9) wrong("cells the camera goes at once", jump);
    if (beside > BESIDE_THE_DOOR) wrong("cells he is beside the door", beside);
}
static void lives(float ms) {
    for (; ms > STEP; ms -= STEP) world_run(STEP);
    step(ms);
}
#define THERE_AND_BACK 4000            // steps: it is half a lap to his boat, and then he is out for a while
static int started(int act) {          // he does it, from the beginning
    vg_reset();
    lives(600);
    if (act == ACT_WALK) return 1;
    if (act == ACT_CALL_HERE) {        // in a room
        vg_play(ACT_IDEA);
        for (int i = 0; i < 1500 && !(player.act == ACT_IDEA && indoors()); i++) world_run(STEP);
    }
    if (act == ACT_HAIL) {             // out at sea
        vg_play(ACT_SAIL);
        for (int i = 0; i < THERE_AND_BACK && player.act != ACT_SAIL; i++) world_run(STEP);
        lives(3000);
    }
    if (act == ACT_CALL || act == ACT_CALL_LEFT || act == ACT_CALL_HERE || act == ACT_HAIL) vg_call(120000);
    else vg_play(act);
    const int sea = act == ACT_ABOARD || act == ACT_SAIL || act == ACT_ASHORE;
    for (int i = 0; i < (sea ? THERE_AND_BACK : 1500) && player.act != act && !(act == ACT_CALL_LEFT && calling()); i++) world_run(STEP);
    if ((sea || act == ACT_HAIL) && player.act != act) { snprintf(doing, sizeof(doing), "%s", vg_name(act)); wrong("he never did it", 0); }
    step(STEP);
    return player.act == act;
}

// The world's x starts again at 4096 cells (tick in world.c), as soon as he has
// settled. So on his way to a place and home again he can be beyond that when the
// tap comes. Here he always is.
static void past_the_lap(void) {
    int tries = 0;
    for (int act = 0; act < N_ACTS; act++) {
        if (ACTS[act].kind != KIND_TRIP) continue;
        vg_reset();
        lives(600);
        vg_play(act);
        float next = 0;
        for (float at = 0; at < 40000; at += STEP) {
            if (player_settled()) player_shift(-floorf(4096 - player_x(world_now())));
            step(STEP);
            if (player_settled() || player_x(world_now()) <= 4096 || at < next) continue;
            next = at + 200;
            tries++;
            for (int when = 0; when < 1500; when += 300) {         // 0: nobody changes his mind
                snprintf(doing, sizeof(doing), "%s, after %.1f s, past where x starts again", vg_name(act), at / 1000);
                if (!try_it()) continue;
                he(0);
                cross(1, when ? TURNED : NOTHING_ELSE, when);
                const int world = !vg_changing();
                vg_change_end();
                if (world) with_him(2000);
                tried();
            }
        }
    }
    snprintf(doing, sizeof(doing), "past where x starts again");
    if (tries < 10) wrong("he was hardly ever there", tries);
}

// He is needed there and it is answered, at once or later, and maybe he is told what to do then. He comes back
// to his lane, on his own feet, and whatever he does next he does there.
static void called_there(void) {
    static const float ANSWERED[] = {30, 330, 900, 1800, 3000};
    for (int n = 0; n < 2 * (int)(sizeof(ANSWERED) / sizeof(ANSWERED[0])); n++) {
        const float after = ANSWERED[n / 2];
        if (!try_it()) continue;
        told.plain = 1;
        vg_call(120000);
        float deep = player_deep(world_now()), jump = 0;
        int off = 0, home = stage_count == 1 && stage_top()->place == PLACE_HOME;
        for (float t = 0; t < 16000; t += STEP) {
            if (t >= after && t < after + STEP) {
                told.plain = 0;
                vg_calm();
                if (n & 1) vg_play(ACT_CAMP);
            }
            world_run(STEP);
            const float is = player_deep(world_now());
            const int walks = calling() || player.act == ACT_ROAM || player.act == ACT_ABOARD || player.act == ACT_SAIL || player.act == ACT_ASHORE;
            if (stage_top()->place == PLACE_HOME && !walks) off += is > 0;
            const int was_home = home;         // in at a door and out of it his lane is another one from there on
            home = stage_count == 1 && stage_top()->place == PLACE_HOME;
            if (home && was_home) jump = fmaxf(jump, fabsf(is - deep));
            deep = is;
        }
        char what[90];
        snprintf(what, sizeof(what), "called and answered after %.0f%s: times he is behind his lane", after, n & 1 ? ", another act" : "");
        if (off) wrong(what, off);
        snprintf(what, sizeof(what), "called and answered after %.0f%s: cells he goes in or out at once", after, n & 1 ? ", another act" : "");
        if (jump > 4) wrong(what, jump);
        tried();
    }
}
// He sets out for that place, a little before he is there, in the first age he goes to it by himself.
static void sets_out_for(const Address* a) {
    vg_town = a->from * 1000 + 600;
    vg_reset();
    lives(300);
    player_home(a->x - 28);
    vg_play(a->act);
}
// All of him, with the door shut: where he walks now is from one thing in there to the next.
static int in_a_room(void) { return stage_count == 1 && room_of(stage_top()->place); }
// Behind every door.
static void needed_on_the_way(void) {
    const int town_was = vg_town;
    for (int i = 0; i < N_ADDRESSES; i++) {
        const Address* a = &ADDRESSES[i];
        if (!a->house) continue;
        sets_out_for(a);
        int way = 0, n = 0;
        for (float at = 0; at < 60000 && way < 4; at += every * .5f, lives(every * .5f)) {
            const int roams = player.act == ACT_ROAM;
            if ((roams && !in_a_room()) != (way & 1)) way++;
            if (way == 2) vg_leave();
            if (way < 1 || way > 3 || !roams) continue;
            snprintf(doing, sizeof(doing), "%s, %s, %.0f deep", vg_name(a->act), way == 1 ? "in" : way == 2 ? "there" : "out", player_deep(world_now()));
            called_there();
            n++;
        }
        snprintf(doing, sizeof(doing), "%s", vg_name(a->act));
        if (way < 4 || n < 10) wrong("he wasn't there and back again, moments", n);
    }
    vg_town = town_was;
}
// And on his voyage, until his path goes on: on both quays, in his boat and out at sea.
static void needed_at_sea(void) {
    const int town_was = vg_town;
    for (int i = 0; i < N_ADDRESSES; i++) {
        if (ADDRESSES[i].act != ACT_SAIL) continue;
        sets_out_for(&ADDRESSES[i]);
        int been = 0, n = 0, sea = 0;
        for (float at = 0; at < 90000 && !(been && player.act == ACT_WALK); at += every * .5f, lives(every * .5f)) {
            const int sails = player.act == ACT_SAIL;
            been |= sails;
            if (player.act == ACT_WALK || (sails && sea++ % 4)) continue;
            snprintf(doing, sizeof(doing), "%s, after %.1f s", vg_name(player.act), at / 1000);
            called_there();
            n++;
        }
        snprintf(doing, sizeof(doing), "SAIL");
        if (!been || player.act != ACT_WALK || n < 20) wrong("he wasn't out at sea and back again, moments", n);
    }
    vg_town = town_was;
}
// On his way through a door, in and out: out of the world, and what is asked of him then.
static void through_the_doors(void) {
    const int town_was = vg_town;
    for (int i = 0; i < N_ADDRESSES; i++) {
        const Address* a = &ADDRESSES[i];
        if (!a->house) continue;
        sets_out_for(a);
        int way = 0, n = 0;
        for (float at = 0; at < 60000 && way < 4; at += every * .5f, lives(every * .5f)) {       // way: out of doors, on his way in, in there, on his way out
            const int roams = player.act == ACT_ROAM && !in_a_room();
            if (roams != (way & 1)) way++;
            if (way == 2) vg_leave();
            if (!roams || way > 3) continue;
            for (int what = 0; what < N_ELSE; what++) {
                snprintf(doing, sizeof(doing), "%s, %s, %.0f deep", vg_name(a->act), way == 1 ? "in" : "out", player_deep(world_now()));
                if (!try_it()) continue;
                he(0);
                at_a_door = 1;
                again = 300 + n % 3 * 450;
                cross(1, what, 60 + n * 130 % 1400);
                const int world = !vg_changing();
                vg_change_end();
                if (world) with_him(5000);         // he is through it by then
                tried();
            }
            n++;
        }
        snprintf(doing, sizeof(doing), "%s", vg_name(a->act));
        if (way < 4 || n < 40) wrong("he wasn't through its door and out again, moments", n);
    }
    vg_town = town_was;
}

int main(int count, char** v) {
    if (count < 4) return 2;
    const int w = atoi(v[1]), h = atoi(v[2]), corner = atoi(v[3]);
    if (count > 4) every = atof(v[4]);
    if (count > 5) say_over = atof(v[5]);
    uint16_t* ground = malloc(w * h * 2);
    vg_alloc = zeroed;
    vg_release = free;
    if (!vg_glass(w, h, corner < 0 ? VG_ROUND : corner) || !vg_init(ground)) { puts("no world on this glass"); return 0; }
    told.hour = 13;
    told.epoch = 1770000000u;
    told.used[0] = 62; told.used[1] = 48; told.fable = 20;
    told.pace[0] = told.pace[1] = 50;
    told.level[0] = told.level[1] = 1;
    snprintf(told.clock, sizeof(told.clock), "10:24 AM");
    snprintf(told.word, sizeof(told.word), "Elucidating");
    vg_now(&told);
    found = mmap(0, sizeof(*found), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);

    // Out of every act, at every moment of it.
    vg_level = 0;
    vg_gap = 1e6f;
    for (int act = 0; act < N_ACTS; act++) for (float at = 0; at < 30000; at += every) {
        if (at > 0) lives(every);
        else if (!started(act)) break;
        if (act != ACT_WALK && player.act != act) break;                 // it is over
        const int what = (int)(at / every) % 3 ? NOTHING_ELSE : (int)(at / every) / 3 % N_ELSE;
        snprintf(doing, sizeof(doing), "%s, %.1f s into it", vg_name(act), at / 1000);
        if (!try_it()) continue;
        he(0);
        vg_calm();
        cross(1, what, 60 + (int)at % 1100);
        const int world = !vg_changing();
        vg_change_end();
        if (world) with_him(2000);
        tried();
    }
    // Out of the scenes at home (world_scenes.c): the concert and the ducks behind him, dry and in snow, and the bug.
    const float start = vg_start;
    static const struct { const char* name; int x, laps, snow; float from, to; } SCENES[] = {
        {"the concert", ZONE_ORCHARD * ZONE_W - 50, 0, 0, 9000, 42000}, {"the concert in snow", ZONE_ORCHARD * ZONE_W - 50, 0, 1, 9000, 42000}, {"the bug", HOME_LAP - 70, 1, 0, 5000, 26000}, {"the ice", ICE_X - ICE_HALF - 80, 0, 1, 1000, 12000}};
    for (int i = 0; i < (int)(sizeof(SCENES) / sizeof(SCENES[0])); i++) {
        told.hour = 10;
        vg_now(&told);
        vg_start = SCENES[i].x;
        vg_laps = SCENES[i].laps;
        vg_snow(SCENES[i].snow, SCENES[i].snow);
        vg_reset();
        lives(SCENES[i].from);
        for (float at = SCENES[i].from; at < SCENES[i].to; at += every, lives(every)) {
            const int n = (int)((at - SCENES[i].from) / every), what = n % 3 ? NOTHING_ELSE : n / 3 % N_ELSE;
            snprintf(doing, sizeof(doing), "%s, %.1f s into it", SCENES[i].name, at / 1000);
            if (!try_it()) continue;
            he(0);
            cross(1, what, 60 + (int)at % 1100);
            const int world = !vg_changing();
            vg_change_end();
            if (world) with_him(2000);
            tried();
        }
    }
    told.hour = 13;
    vg_now(&told);
    vg_start = start;
    vg_laps = 0;
    vg_snow(-1, -1);

    past_the_lap();
    through_the_doors();
    needed_on_the_way();
    needed_at_sea();

    // And in, however busy it is.
    static const char* const as[2][7] = {{"", "looks", "jumps", "walks", "back", "large", ""}, {"", "walks", "laptop", "sailing scene", "jumping happy", "skateboard", "cloud"}};
    for (int level = 0; level < 3; level++) for (int gap = 0; gap < 2; gap++) for (int how = 0; how < 7; how++) for (int what = 0; what < N_ELSE; what++)
        for (float when = 0; when < (what ? 3000 : 1); when += every * 1.7f) {
            snprintf(doing, sizeof(doing), "in, level %d%s, \"%s\"", level, gap ? "" : ", a trip is due", as[layout.round][how]);
            if (!try_it()) continue;
            vg_level = level;
            vg_gap = gap ? 1e6f : 0;
            vg_reset();
            lives(how * 1700);
            he(as[layout.round][how]);
            cross(0, what, when);
            const int world = !vg_changing();
            vg_change_end();
            if (world) with_him(2500);
            tried();
        }
    printf("%d x %d: %d changes, the longest to the world %.1f s (%s), to the meters %.1f s (%s), %d wrong\n", w, h, found->changes, found->longest[1] / 1000, found->at[1], found->longest[0] / 1000, found->at[0], found->bad);
    return found->bad != 0;
}
