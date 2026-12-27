// Is there a time that nobody turns back? Now and then all clocks of the world
// go back (world_younger), and every time it keeps has to go with them. Here it
// lives everything twice: once as it is, and once with its clocks far ahead,
// turned back just before each look. Nothing may differ then:
//
//   its memory    no number may still be ahead by what the clocks were, or be
//                 behind by it. That finds a forgotten time by its name, also
//                 when nothing on the glass shows it
//   its pictures
//   who is there  after they went back so far that what has been lies before 0,
//                 as it does on a board: nobody who had run off is there again
//
// And once they go back by themselves: the star must turn on, the word kept
// through a tap must go. Knows the inside of the renderer.
//
//   twin <width> <height> <corner, -1 round> [names: every time it found, and where it is kept]
#include <stdio.h>
#ifndef __linux__
// Where the memory of a program begins and what lies in it is known here only by
// the linker's __data_start and _end, nm and /proc.
int main(void) { puts("skipped: needs Linux"); return 0; }
#else
#include "world_change.h"
#include "world_weather.h"
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

void tool_meters(int w, int h, int round, const VgNow* n, const char* reset0, const char* reset1, const char* word, VgMeters* m);

// So far ahead. A whole number of CLOCKS_BACK, as it is on a board, and small
// enough that a float still has sixteenths of a ms there, as the acts do: up to
// 2^20 ms, which leaves 110 s for a scene.
#define AHEAD (6 * CLOCKS_BACK)
#define STEP 25.0f
#define LOOK 20                        // steps from one look into the memory to the next
#define DRAW 4                         // looks from one picture to the next
#define MOST_LOOKS 120
#define A_FEW 40                       // pixels: what goes round in fractions (the ducks on the pond) comes back a hair beside
// When he hurries, for a call, and in a change the steps are no sixteenths any
// more, and from then on the two are a fraction of a step apart. Then a pixel may
// stand one place beside, as all the trees do when the camera is a hair further,
// and so many may differ: his outline does, when he stands large at the glass.
#define HURRIED (int)(panel / 50)

typedef struct {
    const char* name;
    int act;                           // -1: he decides
    float start;
    int lap;
    float hour;
    int seconds;
    int snow;                          // 1 it lies and falls, 2 it begins and ends again
    float calls, calm;                 // seconds into it, 0: never
    float leaves, comes;               // to the meters, and from there
    int keeps;                         // a word through a tap
    int town, wear;                    // how far it is built, and how it looks
} Scene;
static const Scene SCENES[] = {
    {"the concert and the ducks", -1, 610, 0, 10, 62},
    {"the concert in snow", -1, 610, 0, 10, 40, 1},
    {"the bug", -1, 1690, 1, 10, 34},
    {"the robins", -1, 380, 0, 14, 24},
    {"the rabbit", -1, 1470, 0, 14, 24},
    {"it snows and thaws", -1, 64, 0, 14, 46, 2},
    {"a word kept", -1, 64, 0, 14, 12, .keeps = 1},
    {"a call", -1, 300, 0, 14, 22, .calls = 4, .calm = 12},
    {"a call in snow at night", -1, 900, 0, 22, 22, 1, 4, 12},
    {"to the meters and back", -1, 200, 0, 14, 26, .leaves = 5, .comes = 11},
    {"the monument", -1, 600, 0, 14, 22},
    {"a call at the concert", -1, 610, 0, 10, 40, .calls = 20, .calm = 27},
};
#define N_SCENES (int)(sizeof(SCENES) / sizeof(SCENES[0]))

// All there is in static memory: the renderer's own, and what little the tools have.
extern char __data_start[], _end[];
#define WORDS ((size_t)(_end - __data_start) / 4)

typedef struct { struct Butterfly butterfly; int animals; char word[44], doing[24]; } Seen;
static struct Shared {
    int bad, looks, pictures, worst;
    char worst_at[120];
    int names;
    unsigned at[400];                  // times found so far: which word of the memory
    uint8_t wrong[400];
    Seen seen[MOST_LOOKS];
} *shared;
static uint32_t* memory;               // of the first twin at every look, then its Show
static uint16_t* pictures;
static uint16_t *behind, *picture;
static size_t panel, words_a_look;
static VgMeters meters;

static void wrong(const char* scene, float t, const char* what) {
    if (shared->bad++ < 60) printf("%s, %.1f s: %s\n", scene, t, what);
}
// The name of a word of the memory, out of nm: "kept+40".
static void name_of(unsigned word, char* to, int bytes) {
    char line[256], name[200], best[200] = "?";
    if (word >= WORDS) { snprintf(to, bytes, "show+%d", (int)(word - WORDS) * 4); return; }
    snprintf(line, sizeof(line), "nm -n /proc/%d/exe 2>/dev/null", (int)getpid());
    const unsigned long address = (unsigned long)(__data_start + word * 4ul);
    unsigned long moved = 0, a, from = 0;
    for (int pass = 0; pass < 2; pass++) {     // first how far the program was moved
        FILE* f = popen(line, "r");
        char l[256], kind;
        while (f && fgets(l, sizeof(l), f)) {
            if (sscanf(l, "%lx %c %199s", &a, &kind, name) != 3) continue;
            if (!pass && !strcmp(name, "stage_count")) moved = (unsigned long)&stage_count - a;
            if (pass && a + moved <= address && strchr("bBdD", kind)) { from = a + moved; strcpy(best, name); }
        }
        if (f) pclose(f);
    }
    snprintf(to, bytes, "%s+%d", best, (int)(address - from));
}
static void found_time(unsigned word, int is_wrong, const char* scene, float t, float a, float b) {
    int i = 0;
    while (i < shared->names && shared->at[i] != word) i++;
    if (i == 400) return;
    if (i == shared->names) shared->names++, shared->at[i] = word, shared->wrong[i] = 0;
    if (!is_wrong || shared->wrong[i]) return;
    shared->wrong[i] = 1;
    char name[220], text[320];
    name_of(word, name, sizeof(name));
    snprintf(text, sizeof(text), "%s is a time that is %s: %.0f instead of %.0f. See world_younger", name, b > a ? "not turned back" : "turned back twice, or no time", b, a);
    wrong(scene, t, text);
}
static int ahead_by(uint32_t a, uint32_t b, float by) {      // as a float or as an int, in ms or in s
    float x, y;
    if (a == b) return 0;
    memcpy(&x, &a, 4);
    memcpy(&y, &b, 4);
    const float d = y - x, whole = (float)((int64_t)(int32_t)b - (int32_t)a);
    for (float k = by; k > by * .0005f; k *= .001f) if (fabsf(fabsf(d) - k) < k * .003f) return d > 0 ? 1 : -1;
    // Bits this small are no float.
    return abs((int32_t)a) < 100000000 && abs((int32_t)b) < 100000000 && fabsf(fabsf(whole) - by) < by * .003f ? whole > 0 ? 1 : -1 : 0;
}
static void remember(uint32_t* to) {
    memset(to + WORDS, 0, sizeof(Show));
    memcpy(to, __data_start, WORDS * 4);
    memset((char*)to + ((char*)place_age - __data_start), 0, sizeof(place_age));       // no time that is kept: worked out for every picture
    if (show) memcpy(to + WORDS, show, sizeof(Show));
}

static int animals(void) {             // those that run from him
    int n = 0;
    for (int i = 0; i < prop_count; i++) {
        const int id = props[i].id;
        n += id == PROP_ROBIN || id == PROP_RFLY0 || id == PROP_RFLY1 || id == PROP_BUNNY0 || id == PROP_BUNNY1 || id == PROP_BUNNY0L || id == PROP_BUNNY1L;
    }
    return n;
}
static void draw(void) {
    int a, b, c, d;
    vg_blocks_share();
    vg_prep();
    vg_shapes(0);
    vg_shapes(1);
    while (vg_dirty(&a, &b, &c, &d)) {}
}
static VgNow now_of(const Scene* s) {
    VgNow n;
    memset(&n, 0, sizeof(n));
    n.hour = s->hour;
    n.epoch = 1770000000u;
    n.fable = n.pace[0] = n.pace[1] = -1;
    n.used[0] = 42;
    n.used[1] = 67;
    n.level[0] = n.level[1] = 1;
    strcpy(n.clock, "14:30");
    return n;
}
// The sky is dithered: a row further up the same air is one step of a colour lighter or darker. The panel has its bytes the other way round.
static int alike(uint16_t a, uint16_t b) {
    if (a == b) return 1;
    a = a << 8 | a >> 8;
    b = b << 8 | b >> 8;
    return abs((a >> 11) - (b >> 11)) < 2 && abs((a >> 5 & 63) - (b >> 5 & 63)) < 3 && abs((a & 31) - (b & 31)) < 2;
}
static int next_to(const uint16_t* a, uint16_t colour, size_t k) {     // is it there, or one place next to it?
    const size_t w = glass.w;
    return alike(a[k], colour) || (k % w && alike(a[k - 1], colour)) || (k % w < w - 1 && alike(a[k + 1], colour)) || (k >= w && alike(a[k - w], colour)) || (k + w < panel && alike(a[k + w], colour));
}
static int at(float when, int step) { return when > 0 && step == (int)(when * 1000 / STEP); }

static int aside(void) {               // 1: in a copy of all this, which nobody needs afterwards
    fflush(stdout);
    const pid_t child = fork();
    if (child < 0) exit(3);
    if (child) waitpid(child, 0, 0);
    return !child;
}
// One of the twins. ahead 0: the first one, which only leaves behind what it was like.
static void live(const Scene* s, float ahead) {
    static uint32_t *before, *after;
    before = malloc(words_a_look * 4);
    after = malloc(words_a_look * 4);
    const VgNow n = now_of(s);
    vg_now(&n);
    vg_level = 0;
    vg_town = s->town;
    vg_wear = s->wear;
    if (ahead > 0) {                   // there was another world before this one. Nothing is left of it either
        vg_step(5);
        words_keep("Elucidating\xe2\x80\xa6", 700);
        for (int i = 0; i < 40; i++) vg_step(STEP);
    }
    vg_weather = s->snow == 1 ? 2 : 0;
    vg_start = s->start;
    vg_laps = s->lap;
    world_forget();
    vg_step(5);
    world_younger(-ahead);
    const int steps = s->seconds * 1000 / STEP;
    int hurried = 0;
    for (int i = 0, look = 0; i < steps && look < MOST_LOOKS; i++) {
        const float t = i * STEP * .001f;
        if (i == 20 && s->act >= 0) vg_play(s->act);
        if (i == 40 && s->keeps) words_keep("Elucidating\xe2\x80\xa6", 300);
        if (s->snow == 2 && at(4, i)) vg_weather = 2;
        if (s->snow == 2 && at(30, i)) vg_weather = 0;
        if (at(s->calls, i)) vg_call(120000);
        if (at(s->calm, i)) vg_calm();
        if (at(s->leaves, i) || at(s->comes, i)) {
            tool_meters(glass.w, glass.h, layout.round, &told, "Resets in 1h 36m", "Resets in 3d 18h", "\xe2\x9c\xbb Elucidating...", &meters);
            world_younger(ahead);      // the word of this moment goes along, and which one it is the clock says
            vg_change(&meters, at(s->leaves, i));
            world_younger(-ahead);
        }
        if (vg_changing() != 2) vg_step(STEP);         // at the meters it waits
        hurried |= hurry != 1 || change.on;
        if (at(s->comes - .1f, i) && s->comes > 0) vg_change_end();
        if (i % LOOK != LOOK - 1) continue;

        Seen* seen = &shared->seen[look];
        uint32_t* const his = memory + look * words_a_look;
        if (!ahead) remember(his);
        else {
            remember(before);
            world_younger(ahead);
            remember(after);
            for (unsigned k = 0; k < words_a_look; k++) {
                const int turned = ahead_by(his[k], after[k], ahead);
                if (!turned && !ahead_by(his[k], before[k], ahead)) continue;
                float a, b;
                memcpy(&a, &his[k], 4);
                memcpy(&b, &after[k], 4);
                found_time(k, turned, s->name, t, a, b);
            }
            shared->looks++;
        }
        const int moves = vg_changing() != 2;
        if (moves) vg_step(STEP);
        // The butterfly goes after a point that swings with the clock, a little behind it: it comes from elsewhere. The one thing that may.
        if (!ahead) seen->butterfly = butterfly; else butterfly = seen->butterfly;
        char word[44], doing[24];
        vg_spinner(word, sizeof(word));
        snprintf(doing, sizeof(doing), "%s%d", vg_name(player.act), player.seg);
        draw();
        if (look % DRAW == 0) {
            vg_rows(0, glass.h, picture, 0, glass.w);
            uint16_t* const mine = pictures + look / DRAW * panel;
            if (!ahead) memcpy(mine, picture, panel * 2);
            else {
                int differ = 0;
                for (size_t k = 0; k < panel; k++) differ += hurried ? !next_to(mine, picture[k], k) : mine[k] != picture[k];
                shared->pictures++;
                if (differ > shared->worst) shared->worst = differ, snprintf(shared->worst_at, sizeof(shared->worst_at), "%s, %.1f s", s->name, t);
                if (differ > (hurried ? HURRIED : A_FEW)) {
                    char text[80];
                    snprintf(text, sizeof(text), "another picture once the clocks have gone back, %d pixels", differ);
                    wrong(s->name, t, text);
                }
            }
        }
        if (!ahead) strcpy(seen->word, word), strcpy(seen->doing, doing);
        else if (strcmp(seen->word, word) || strcmp(seen->doing, doing)) {
            char text[200];
            snprintf(text, sizeof(text), "\"%s\" in %s instead of \"%s\" in %s", word, doing, seen->word, seen->doing);
            wrong(s->name, t, text);
        }
        // Now so far back that all but the last second was before 0. In a process of its own: that isn't a whole number of CLOCKS_BACK.
        if (moves && aside()) {
            if (ahead > 0 && pic.ms > 1000) world_younger(TICK * floorf(pic.ms / TICK) - 1000);
            vg_step(TICK);
            draw();
            if (!ahead) seen->animals = animals();
            else if (seen->animals != animals()) {
                char text[120];
                snprintf(text, sizeof(text), "%d of those that run from him are there, not %d, once that was before 0", animals(), seen->animals);
                wrong(s->name, t, text);
            }
            fflush(stdout);
            _exit(0);
        }
        world_younger(-ahead);
        look++;
    }
}
static void one_go(const Scene* s, float ahead) {
    fflush(stdout);
    const pid_t child = fork();
    if (child < 0) exit(3);
    if (!child) {
        live(s, ahead);
        fflush(stdout);
        _exit(0);
    }
    int how;
    waitpid(child, &how, 0);
    if (!WIFEXITED(how) || WEXITSTATUS(how)) wrong(s->name, 0, "it crashed");
}

// Their clock starts anew whenever the others go back, so that they fall on. The
// twins can't tell: theirs is the same in the end.
static int flakes(Shape* to) {
    shapes_reset();
    this_core = 0;
    for (int k = 0; k < row_count; k++) flakes_before(k);
    memcpy(to, shapes, shape_count[0] * sizeof(Shape));
    return shape_count[0];
}
static int other(const Shape* a, const Shape* b) {      // field by field: its last byte is nothing
    return a->y0 != b->y0 || a->y1 != b->y1 || a->xl != b->xl || a->xr != b->xr || a->dl != b->dl || a->dr != b->dr || a->c != b->c || a->kind != b->kind;
}
static void flakes_fall_on(void) {
    static Shape was[400], is[400];
    vg_weather = 2;
    world_forget();
    vg_step(5);
    world_younger(-AHEAD);
    for (int i = 0; i < 100; i++) vg_step(STEP);
    draw();
    const int n = flakes(was);
    world_younger(AHEAD);
    int jump = flakes(is) != n;
    for (int i = 0; i < n; i++) jump |= other(&was[i], &is[i]);
    if (!n || jump) printf("the snowflakes jump as the clocks go back\n"), shared->bad++;
    vg_weather = 0;
}

// By themselves, on one of his trips, a second after a tap.
static void by_themselves(void) {
    const Scene s = {"by themselves", .start = 64, .hour = 14};
    const VgNow n = now_of(&s);
    vg_now(&n);
    vg_level = 0;
    vg_start = 64;
    vg_reset();
    vg_step(5);
    world_younger(-4000000);
    for (int i = 0; i < 40; i++) vg_step(STEP);
    vg_play(ACT_TYPE);
    for (int i = 0; i < 400 && stage_top()->place == PLACE_HOME; i++) vg_step(STEP);
    for (int i = 0; i < 80; i++) vg_step(STEP);
    world_younger(-(5400000 - 1000 - pic.ms));     // in a second they have to
    words_keep("Elucidating\xe2\x80\xa6", 700);
    char word[44];
    float star = vg_spinner(word, sizeof(word)), last = pic.ms;
    int back = 0;
    for (int i = 0; i < 300; i++) {
        vg_step(20);
        const float is = vg_spinner(word, sizeof(word)), gone = fmodf(is - star + 1560, 1560), ms = pic.ms;
        if (ms < last) {
            back = i + 1;
            if (fabsf(gone - 20) > 3) printf("by themselves: the star jumps by %.0f ms as the clocks go back\n", gone - 20), shared->bad++;
            if (strcmp(word, "Elucidating\xe2\x80\xa6")) printf("by themselves: the word goes with the clocks, %s\n", word), shared->bad++;
        }
        star = is;
        last = ms;
    }
    if (!back) printf("by themselves: the clocks didn't go back\n"), shared->bad++;
    if (!strcmp(word, "Elucidating\xe2\x80\xa6")) printf("by themselves: the word kept through the tap is still there after 6 s\n"), shared->bad++;
}

int main(int count, char** args) {
    if (count < 4) return 2;
    const int w = atoi(args[1]), h = atoi(args[2]);
    if (!vg_glass(w, h, atoi(args[3]))) return 3;
    vg_wanders = 0;                    // how far it has wandered hangs on all that was before, and is no other picture
    panel = (size_t)w * h;
    behind = calloc(panel, 2);
    picture = calloc(panel, 2);
    if (!behind || !picture || !vg_init(behind)) return 1;
    words_a_look = WORDS + sizeof(Show) / 4;
    shared = mmap(0, sizeof(*shared), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    memory = mmap(0, words_a_look * 4 * MOST_LOOKS, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    pictures = mmap(0, panel * 2 * (MOST_LOOKS / DRAW), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (shared == MAP_FAILED || memory == MAP_FAILED || pictures == MAP_FAILED) return 1;
    int scenes = 0;
    for (int i = 0; i < N_SCENES + N_ACTS; i++) {
        Scene s = {.act = i - N_SCENES, .start = 64 + 290.0f * (i % 6), .hour = i & 1 ? 22 : 14, .seconds = 24, .snow = i % 3 == 0};
        if (i < N_SCENES) s = SCENES[i];
        else s.name = vg_name(s.act);
        static const int built[4] = {0, 100, 500, 900};
        s.town = i % TOWN_AGES * 1000 + built[i / TOWN_AGES % 4];
        s.wear = i % 5 == 4 ? 80 : 0;
        one_go(&s, 0);
        one_go(&s, AHEAD);
        scenes++;
    }
    flakes_fall_on();
    by_themselves();
    if (count > 4) for (int i = 0; i < shared->names; i++) {
        char name[220];
        name_of(shared->at[i], name, sizeof(name));
        printf("%s%s\n", name, shared->wrong[i] ? "  FORGOTTEN" : "");
    }
    printf("fine, %d scenes twice, %d times kept, %d looks at them, %d pictures, the most that differs %d pixels (%s)\n", scenes, shared->names, shared->looks, shared->pictures, shared->worst, shared->worst_at);
    return shared->bad > 0;
}
#endif
