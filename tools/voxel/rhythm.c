// Is every lap at home another one? Lives through some by day and some hours of the
// night, while nobody works. Wrong: the same lap twice running, one drawing for so long that he
// looks stuck, a night without a long stay or with something loud in it; and, out of every moment
// in which he only stands and looks or is at his abacus, a call or the start of work that has
// to wait, or an abacus he puts away more than once. (How long a tap takes: waits.c.) Draws nothing. Knows the inside of the renderer.
//
//   rhythm <width> <height> <corner, -1 round> [seed, 1] [and say every lap]
#include "world_rhythm.h"
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#define STEP 20.0f
#define DAY_STILL 3500                 // ms he may stand in one drawing by day,
#define NIGHT_STILL 6000               // and by night
#define A_STAY 180e3                   // that long he is at least in one place late at night, at least once in half an hour
#define MOST_CALL 300                  // ms from a call until he is on his way to the glass,
#define MOST_CALL_ABACUS 1000          // when he has to put his abacus away first, awake or asleep
#define MOST_CALL_BENCH 1900           // when he has to jump down first
#define MOST_CALL_ASLEEP 900           // over his abacus, whatever he does in his sleep: he starts up and puts it away
#define MOST_WORK 600                  // and from the start of work until he does something else
#define MOST_WORK_BENCH 3000           // when he has only just begun to jump up
#define MOST_WORK_HOME 3000            // in his room, whatever he does there, until he is on his way out
#define LAPS 12

static struct Found { float call[3], work[2], abacus, home, work_asleep; int away; char at_home[24]; } *found;      // away: so often he put his abacus away, at most
static int bad;
static void wrong(const char* what, double much) { bad++; printf("wrong: %s, %.0f\n", what, much); }
static void* zeroed(unsigned n, int fast) { (void)fast; return calloc(1, n); }
static void at(float hour) {
    VgNow now = {.hour = hour, .used = {42, 60}, .fable = 31, .pace = {55, 48}, .level = {1, 2}, .clock = "9:00"};
    vg_now(&now);
}
static int looks(void) { return rhythm_looks(player.act); }
static int at_home(void) { return stage_count == 1 && stage_top()->place == PLACE_ROOM && player.act != ACT_ROAM; }
static int counts(void) { return player.act == ACT_FINDS || player.act == ACT_DOZES; }
enum { CALL, WORK, WORK_HOME };
// In a world of its own, so that this one goes on as if nothing had happened.
static void tries(int what) {
    fflush(stdout);
    const pid_t child = fork();
    if (child < 0) exit(3);
    if (child) { int how; waitpid(child, &how, 0); if (how) wrong("it crashed", how); return; }
    const int bench = player.act == ACT_SIT, began = player.act, asleep = began == ACT_DOZES, abacus = counts() && !asleep;
    int away = 0, key = player.key;
    float ms = 0;
    if (what == CALL) vg_call(4000); else vg_level = 1;
    while (ms < 20000 && (what == CALL ? ACTS[player.act].kind != KIND_GLASS : what == WORK ? looks() : at_home())) {
        world_run(STEP);
        ms += STEP;
        away += player.key != key && key >= ACTS[ACT_AWAY].loop && key < ACTS[ACT_AWAY].out && KEYS[key].flags & KEY_MAY_STOP;       // each of its ways ends with such a key
        key = player.key;
    }
    if (away > found->away) found->away = away;
    float* most = what == WORK_HOME ? &found->home : what == WORK ? &found->work[bench] : abacus ? &found->abacus : &found->call[asleep ? 2 : bench];
    if (what == WORK_HOME && ms > *most) snprintf(found->at_home, sizeof(found->at_home), "%s", vg_name(began));
    *most = fmaxf(*most, ms);
    if (what == WORK_HOME && asleep) found->work_asleep = fmaxf(found->work_asleep, ms);
    _exit(0);
}
// Asleep over his abacus he stirs, every now and then, and never the same way twice running.
#define LEAST_STIRS 17e3
#define MOST_STIRS 68e3                // the breath he is in comes to its end first, and the stir takes its time, too
static struct { int part, last, stirs, sleeps; float since, least, most; } asleep = {-1, -1, 0, 0, 0, 1e9f, 0};
static void sleeper(void) {
    if (player.act != ACT_DOZES || player.seg != SEG_LOOP) { asleep.part = -1; return; }
    const int at = player.key - ACTS[ACT_DOZES].loop;
    int part = 0;
    while (at >= SLEEP_PARTS[part + 1]) part++;
    asleep.sleeps += asleep.part < 0;
    if (asleep.part < 0) asleep.since = 0;
    asleep.since += STEP;
    if (part && !asleep.part) {
        if (part == asleep.last) wrong("he stirs the same way twice running", part);
        if (asleep.since < LEAST_STIRS) wrong("ms, and he stirs again", asleep.since);
        asleep.least = fminf(asleep.least, asleep.since);
        asleep.last = part;
        asleep.stirs++;
        asleep.since = 0;
    }
    asleep.most = fmaxf(asleep.most, asleep.since);
    asleep.part = part;
}
// On the bench: so long he only sits there and breathes.
#define MOST_BREATHES 15e3
static float breathes, most_breathes, shut;
static int stretches, robins;          // in this stay; and so often the robin was on him
static void sitter(void) {
    const int on = player.act == ACT_SIT && player.seg == SEG_LOOP, g = on ? player.key - ACTS[ACT_SIT].loop : -1;
    static int was = -1, sat;
    if (on && !sat) stretches = 0;
    sat = player.act == ACT_SIT && (sat || on);
    if (g == SEATED_STRETCHED && was != g && ++stretches > 1) wrong("in one stay he stretches so often", stretches);
    was = g;
    static int there;
    robins += robin_on_him() && !there;
    there = robin_on_him();
    shut = g == SEATED_SHUT || g == SEATED_SHUT_LOW ? shut + STEP : 0;
    breathes = on && (g == SEATED_SITS || g == SEATED_LOW || (shut > 0 && shut < 200)) ? breathes + STEP : 0;       // a blink is nothing yet
    most_breathes = fmaxf(most_breathes, breathes);
}
static void moment(int n) {
    if (looks() && n % 23 == 0) { tries(CALL); tries(WORK); }
    if (counts() && n % 23 == 3) tries(CALL);
    if (at_home() && n % 23 == 7) tries(WORK_HOME);
    if (player.act == ACT_DOZES && player.seg == SEG_LOOP && (asleep.part ? 1 : n % 11 == 0)) { tries(CALL); tries(WORK_HOME); }
}

int main(int count, char** v) {
    if (count < 4) return 2;
    const int corner = atoi(v[3]), say = count > 5;
    vg_seed = count > 4 ? atoi(v[4]) : 1;
    vg_alloc = zeroed;
    vg_release = free;
    if (!vg_glass(atoi(v[1]), atoi(v[2]), corner < 0 ? VG_ROUND : corner) || !vg_init(malloc(atoi(v[1]) * atoi(v[2]) * 2))) { puts("no world on this glass"); return 0; }
    found = mmap(0, sizeof(*found), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    memset(found, 0, sizeof(*found));
    vg_level = 0;
    vg_gap = 240000;
    char line[300] = "", before[300] = "", plan[120], first[120] = "";
    double shortest = 1e9, longest = 0, stay = 0, most_stay = 0, most_still = 0;
    // by day
    at(13);
    world_forget();
    int lap = -1, act = -1, key = -1, was_lap = 0, stops = 0, moments = 0;
    double t = 0, began = 0, still = 0;
    rhythm_say(first, sizeof(first));
    for (sscanf(first, "lap %d", &was_lap); lap < LAPS && t < 3600e3; t += STEP) {
        world_run(STEP);
        int now;
        rhythm_say(plan, sizeof(plan));
        sscanf(plan, "lap %d", &now);
        if (now != was_lap) {
            was_lap = now;
            if (lap >= 0) {
                if (!strcmp(line, before)) wrong("the same lap again, number", now);
                if (say) printf("%4.0f s %s\n", (t - began) / 1000, line);
                shortest = fmin(shortest, t - began);
                longest = fmax(longest, t - began);
            }
            strcpy(before, line);
            line[0] = 0;
            began = t;
            lap++;
        }
        if (player.act != act) {
            act = player.act;
            stops += looks();
            if (act != ACT_WALK && act != ACT_ROAM && strlen(line) < sizeof(line) - 30) sprintf(line + strlen(line), " %s", vg_name(act));
        }
        still = looks() && player.key == key ? still + STEP : 0;
        key = player.key;
        most_still = fmax(most_still, still);
        moment(moments++);
    }
    if (lap < LAPS) wrong("laps in an hour, only", lap);
    if (most_still > DAY_STILL) wrong("ms in one drawing by day", most_still);
    printf("%d laps of %.0f to %.0f s, he stops and looks %.1f times in each", lap, shortest / 1000, longest / 1000, (double)stops / lap);
    // and by night
    at(1);
    world_forget();
    vg_idle = 60e3;                    // somebody works late now and then, so he stays up. How he goes to bed: night.py
    double half = 0, still_night = 0;
    float where = 0;
    int place = -1, stays = 0;
    for (t = 0, act = key = -1, still = moments = 0; t < 7200e3; t += STEP) {
        if ((int)(t / STEP) % 3000 == 0) at(1 + t / 3600e3);
        world_run(STEP);
        const int is = stage_top()->place;
        // in his room he goes from one thing to the next
        if (is == place && (is != PLACE_HOME || fabsf(player.x - where) < 30)) stay += STEP; else { stays += stay > A_STAY; stay = 0; place = is; where = player.x; }
        most_stay = fmax(most_stay, stay);
        half = stay > A_STAY ? 0 : half + STEP;
        if (half > 1800e3) { wrong("no long stay, ms", half); half = 0; }
        if (player.act != act) {
            act = player.act;
            if (act == ACT_TUNE || act == ACT_CHASE || act == ACT_CRAB || act == ACT_REST || act == ACT_PRACTISE || act == ACT_JIG || (act == ACT_GREET && t > 600e3)) { printf(" %s ", vg_name(act)); wrong("not at this hour", t / 1000); }
        }
        still = looks() && player.key == key ? still + STEP : 0;
        key = player.key;
        still_night = fmax(still_night, still);
        sleeper();
        sitter();
        if (moments++ % 20 < 1) moment(moments / 20);
    }
    // Awake over his abacus: neither lap comes in the evening, so here he is put to it, and called and needed all the time he counts.
    at(20);
    vg_reset();
    for (t = 0; t < 600; t += STEP) world_run(STEP);
    vg_play(ACT_FINDS);
    int over = 0;
    for (t = 0; t < 60e3 && !(over && player.act != ACT_FINDS); t += STEP) {
        world_run(STEP);
        if (player.act == ACT_FINDS && over++ % 5 == 0) { tries(CALL); tries(WORK_HOME); }
    }
    if (over < 50) wrong("moments over his abacus, only", over);
    if (asleep.most > MOST_STIRS) wrong("ms asleep without a stir", asleep.most);
    if (most_breathes > MOST_BREATHES) wrong("ms on the bench and nothing but breath", most_breathes);
    if (still_night > NIGHT_STILL) wrong("ms in one drawing by night", still_night);
    if (found->call[0] > MOST_CALL) wrong("ms until a call reaches him", found->call[0]);
    if (found->call[1] > MOST_CALL_BENCH) wrong("ms until a call reaches him on the bench", found->call[1]);
    if (found->abacus > MOST_CALL_ABACUS) wrong("ms until a call reaches him over his abacus", found->abacus);
    if (found->away > 1) wrong("times he puts his abacus away", found->away);
    if (found->call[2] > MOST_CALL_ASLEEP) wrong("ms until a call wakes him", found->call[2]);
    if (found->work[0] > MOST_WORK) wrong("ms until work reaches him", found->work[0]);
    if (found->work[1] > MOST_WORK_BENCH) wrong("ms until work reaches him on the bench", found->work[1]);
    if (found->home > MOST_WORK_HOME) { printf(" %s ", found->at_home); wrong("ms until work gets him going at home", found->home); }
    printf("; by night %d stays in two hours, the longest %.0f s. In one drawing for %.1f and %.1f s. A call takes up to %.0f ms, from the bench %.0f, over his abacus %.0f; work %.0f and %.0f, at home %.0f (%s)\n",
        stays, most_stay / 1000, most_still / 1000, still_night / 1000, found->call[0], found->call[1], found->abacus, found->work[0], found->work[1], found->home, found->at_home);
    printf("    asleep %d times, he stirs %d times, %.0f to %.0f s apart, a call wakes him in %.0f ms, work gets him out in %.0f. On the bench he only breathes for up to %.0f s, and the robin came %d times\n",
        asleep.sleeps, asleep.stirs, asleep.stirs ? asleep.least / 1000 : 0, asleep.most / 1000, found->call[2], found->work_asleep, most_breathes / 1000, robins);
    return bad > 0;
}
