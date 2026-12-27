// Counts the instructions of every step of a picture (cost.py turns them into
// milliseconds of a board). Uses nothing but world.h, and Linux's counters.
//
//   cost <w> <h> <corner> <rows of a strip> <hour> home       once around home
//   cost <w> <h> <corner> <rows of a strip> <hour> acts       every act, its first seconds
//   cost <w> <h> <corner> <rows of a strip> <hour> busy       flat out; "straight": from one place to the next, not over home
//                                                          and after that the weather (vg_weather)
//   cost <w> <h> <corner> <rows of a strip> <hour> house      into his house and out again; "club": the builders'
//   cost <w> <h> <corner> <rows of a strip> <hour> voyage     from his path to his boat, out to sea and home again
//   cost <w> <h> <corner> <rows of a strip> <hour> track      up to the race track, his laps, and home again
//   cost <w> <h> <corner> <rows of a strip> <hour> court      up to the basketball court, his game, and on; and pitch, the same for football
//   cost <w> <h> <corner> <rows of a strip> <hour> change     from the meters to the world and back
//
// One line per measured picture: the act, where he is, then thousands of
// instructions: the step, blocks, prep, far shapes, near shapes; how many pixels
// a strip has, the first row, how many rows it has, and every strip, below 0 if the panel had it already.
#include "world.h"
#include <linux/perf_event.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <unistd.h>

extern int vg_weather __attribute__((weak));   // not there in a version from before it
extern int vg_keep_up(int most) __attribute__((weak));
extern int vg_town __attribute__((weak)), vg_wear __attribute__((weak));

static int counter;
static double before;
static double count(void) { long long v = 0; return read(counter, &v, sizeof(v)) == sizeof(v) ? (double)v : 0; }
static void lap(void) { const double now = count(); printf(" %.2f", (now - before) / 1000); before = count(); }

void tool_meters(int w, int h, int round, const VgNow* n, const char* reset0, const char* reset1, const char* word, VgMeters* m);

static int strip_rows;
static uint16_t* strip;
static int pieces, piece_pixels;       // of the last picture: what changed around the world

extern void vg_strips(int top, int lines) __attribute__((weak));       // --against: a renderer from before it wanted to know
extern void vg_sending(int everything) __attribute__((weak));          // and from before it knew what the panel has
extern int vg_strip_due(int strip, const uint16_t* pixels, int n) __attribute__((weak));
static void strips(int y, int h, int high, int x, int w, int all, int say) {
    int a, b, c, d;
    if (vg_sending) vg_sending(all);
    for (pieces = piece_pixels = 0; vg_dirty(&a, &b, &c, &d); pieces++) piece_pixels += c * d;
    if (!say && !vg_strip_due) return;
    for (int i = 0; i * high < h; i++) {
        const int row = y + i * high, n = row + high > y + h ? y + h - row : high;
        before = count();
        vg_rows(row, row + n, strip, x, w);
        const double painted = (count() - before) / 1000;
        const int due = !vg_strip_due || vg_strip_due(i, strip, n * w);
        if (say) printf(" %.2f", due ? painted : -painted);
    }
}
static void picture(float ms, const char* what, int measured) {
    static int had[3], was_change;
    int x, y, w, h;
    before = count();
    const double a = before;
    vg_step(ms);
    const double b = count();
    const int change = vg_window(&x, &y, &w, &h), all = was_change && !change;
    const int rows = strip_rows * VG_MAX_W / w & ~1, high = rows > 16 ? 16 : rows;      // as voxel_panel.cpp cuts it
    if (vg_strips && (had[0] != y || had[1] != h || had[2] != w)) vg_strips(y, high);
    was_change = change;
    had[0] = y; had[1] = h; had[2] = w;
    if (!measured) {
        vg_blocks_share(); vg_prep(); vg_shapes(0); vg_shapes(1);
        strips(y, h, high, x, w, all, 0);
        return;
    }
    printf("%s %.2f", what, (b - a) / 1000);
    before = count();
    vg_blocks_share(); lap();
    vg_prep(); lap();
    vg_shapes(0); lap();
    vg_shapes(1); lap();
    printf(" %d %d %d", w * high, y, high);
    strips(y, h, high, x, w, all, 1);
    printf("\n");
}

// vg_where: the number of the place and where it lies, "1+56@7550 4-68@50"; his home is 1.
static int home_in(const char* where) {
    for (const char* s = where; s; s = strchr(s, ' ')) if (atoi(s += *s == ' ') == 1) return 1;
    return 0;
}

int main(int argc, char** argv) {
    if (argc < 7) return 2;
    struct perf_event_attr p = {.type = PERF_TYPE_HARDWARE, .size = sizeof(p), .config = PERF_COUNT_HW_INSTRUCTIONS, .exclude_kernel = 1, .exclude_hv = 1};
    counter = (int)syscall(SYS_perf_event_open, &p, 0, -1, -1, 0);
    if (counter < 0) { perror("no instruction counter (kernel.perf_event_paranoid above 2?)"); return 3; }
    const int w = atoi(argv[1]), h = atoi(argv[2]);
    if (!vg_glass(w, h, atoi(argv[3]))) return 4;
    strip_rows = atoi(argv[4]);
    strip = malloc((size_t)VG_MAX_W * 16 * 2);
    vg_init(calloc((size_t)w * h, 2));
    // The evening of 25 December: with --hour 22 --weather 2 there are northern lights.
    VgNow now = {.hour = (float)atof(argv[5]), .epoch = 1798236000u, .used = {42, 33}, .fable = 20, .pace = {55, 45}, .level = {1, 1},
                 .clock = "14:30"};
    if (argc > 7 && &vg_weather) vg_weather = atoi(argv[7]);
    vg_now(&now);
    if (getenv("TOWN") && &vg_town) sscanf(getenv("TOWN"), "%d,%d", &vg_town, &vg_wear);        // TOWN=2400,0
    const float ms = 33;
    char what[32];
    if (!strcmp(argv[6], "change")) {                        // the first time there is nothing in the background yet
        static VgMeters m;
        const int round = atoi(argv[3]) < 0;
        now.hour = 10.4f;
        for (int i = 0; i < 3; i++) {
            const int measured = i != 1;
            const char* const names[2] = {i ? "in" : "first", i ? "back" : ""};
            now.used[0] += 9 * i;                            // they have changed while the meters were up
            vg_now(&now);
            if (i && &vg_keep_up) while (vg_keep_up(2)) {}
            tool_meters(w, h, round, &now, "Resets in 2h 10m", "Resets in 3d 4h", "\xe2\x9c\xbd Elucidating\xe2\x80\xa6", &m);
            for (int back = 0; back < 2; back++) {
                const int told = measured && names[back][0];
                before = count();
                if (!vg_change(&m, back)) return 1;
                if (told) printf("%s_begins %.2f\n", names[back], (count() - before) / 1000);
                for (int n = 0; vg_changing() == 1 || !n; n++) {
                    picture(ms, names[back], told);
                    if (told) printf("%s_pieces %d %d\n", names[back], pieces, piece_pixels);
                }
                vg_change_end();
                if (!back) for (int n = 0; n < 60; n++) picture(ms, "", 0);
            }
        }
    } else if (!strcmp(argv[6], "home")) {
        vg_level = 0;
        for (int i = 0; i < 4600; i++) {                     // a lap takes two minutes and a half
            snprintf(what, sizeof(what), "%s home", vg_name(vg_act()));
            picture(ms, what, i > 60 && i % 7 == 0);
        }
    } else if (!strcmp(argv[6], "house") || !strcmp(argv[6], "room") || !strcmp(argv[6], "club")) {
        const int club = argv[6][0] == 'c', room = argv[6][0] == 'r';
        const char* const does = club ? "DANCE" : room ? "IDEA" : "SLEUTH";
        char where[96];
        int out = 0;
        vg_start = room ? 84 : 1132;
        vg_level = 0;                                        // or he may be on his way somewhere already
        vg_reset();
        for (int i = 0; i < 10; i++) picture(ms, "", 0);
        for (int act = 0; act < vg_acts(); act++) if (!strcmp(vg_name(act), does)) { vg_play(act); break; }
        for (int i = 0; i < 1300; i++) {
            const int walks = !strcmp(vg_name(vg_act()), "ROAM");
            if (!strcmp(vg_name(vg_act()), does)) out = 1;
            vg_where(where, sizeof(where));
            const int inside = atoi(where) == (room ? 11 : club ? -1 : 10);      // PLACE_ROOM, PLACE_OFFICE (acts.py)
            snprintf(what, sizeof(what), "%s,-%s x", club ? "the-club" : room ? "his-room" : "the-case", inside ? vg_name(vg_act()) : out ? "out" : "in");
            picture(ms, what, walks || inside);
        }
    } else if (!strcmp(argv[6], "voyage")) {
        char where[96];
        vg_start = 480;                                      // from there on his path ends at the port
        vg_level = 0;
        vg_reset();
        for (int i = 0; i < 10; i++) picture(ms, "", 0);
        for (int act = 0; act < vg_acts(); act++) if (!strcmp(vg_name(act), "SAIL")) { vg_play(act); break; }
        for (int i = 0; i < 2250; i++) {
            vg_where(where, sizeof(where));
            snprintf(what, sizeof(what), "voyage,-%s%s x", vg_name(vg_act()), strchr(where, ' ') && home_in(where) ? ",-coast" : "");
            picture(ms, what, i % 2 == 0);
        }
    } else if (!strcmp(argv[6], "track")) {
        char where[96];
        int been = 0;
        vg_start = 1360;                                     // so far from it that nobody sees it yet
        vg_level = 0;
        vg_reset();
        for (int i = 0; i < 10; i++) picture(ms, "", 0);
        for (int act = 0; act < vg_acts(); act++) if (!strcmp(vg_name(act), "RACE")) { vg_play(act); break; }
        for (int i = 0; i < 1500; i++) {
            vg_where(where, sizeof(where));
            const int drives = !strcmp(vg_name(vg_act()), "RACE"), there = where[0] == '2';         // PLACE_RACE (acts.py)
            been |= drives;
            snprintf(what, sizeof(what), "track,-%s x", drives ? "he-drives" : there ? been ? "walks-off" : "walks-up" : i < 400 ? "plain-walk" : "in-sight");
            picture(ms, what, i % 2 == 0);
        }
    } else if (!strcmp(argv[6], "court") || !strcmp(argv[6], "pitch")) {      // up to one that lies on his lap, the game, and on from it
        const int court = argv[6][0] == 'c';
        const char* game = court ? "BALL" : "KICK";
        vg_start = court ? 1045 : 1755;                      // so far from it that nobody sees it yet
        vg_level = 0;
        vg_reset();
        for (int i = 0; i < 10; i++) picture(ms, "", 0);
        for (int act = 0; act < vg_acts(); act++) if (!strcmp(vg_name(act), game)) { vg_play(act); break; }
        for (int i = 0, been = 0; i < 900; i++) {
            const int plays = !strcmp(vg_name(vg_act()), game);
            been |= plays;
            snprintf(what, sizeof(what), "%s,-%s x", argv[6], plays ? "he-plays" : been ? "walks-on" : i < 240 ? "plain-walk" : "in-sight");
            picture(ms, what, i % 2 == 0);
        }
    } else if (!strcmp(argv[6], "busy")) {                 // six minutes flat out, as a board has them
        char where[96];
        vg_level = 2;
        vg_gap = 45000;
        for (int i = 0; i < 11000; i++) {
            vg_where(where, sizeof(where));
            snprintf(what, sizeof(what), "%s %s", vg_name(vg_act()), strchr(where, ' ') && !home_in(where) ? "straight" : "busy");
            picture(ms, what, i > 60 && i % 7 == 0);
        }
    } else {
        for (int act = 0; act < vg_acts(); act++) {
            vg_reset();
            vg_level = 2;
            for (int i = 0; i < 30; i++) picture(ms, "", 0);
            vg_play(act);
            for (int i = 0; i < 420; i++) {
                snprintf(what, sizeof(what), "%s act%d", vg_name(vg_act()), act);
                picture(ms, what, i % 5 == 0 && vg_act() == act);
            }
        }
    }
    return 0;
}
