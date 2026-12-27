// A board without the board: its own display.cpp and GFX driver and the
// firmware's voxel_panel.cpp on an emulated panel (wires.py says more).
//   wires-<board> <width> <height> <corner, -1 round> <turns, as 0123> <seed> [log] [plain]
// plain: nobody ever switches the world on.
#include "the_board.h"
#include "idf.h"
#include "panel.h"
#include "rgb.h"
#include "rotation_transition.h"
#include "hal/display_hal.h"
#include "voxel/voxel_panel.h"
#include "voxel/world.h"
#include <Arduino.h>
#include <string>
#include <unistd.h>
#include <vector>

extern "C" void tool_meters(int w, int h, int round, const VgNow* n, const char* reset0, const char* reset1, const char* word, VgMeters* m);

Panel panel;
static int problems, W, H, corner;     // the picture as it lies now
static std::string doing;
__attribute__((weak)) void voxel_panel_mend(void);         // --before: firmware from before there was one
static bool upset;                     // a transfer is missing: what the panel says to that doesn't count
void stuck(const char* why) { upset = false; problem("%s", why); exit(1); }
void problem(const char* form, ...) {
    if (upset) return;
    if (problems++ > 12) return;
    char s[200];
    va_list a;
    va_start(a, form);
    vsnprintf(s, sizeof(s), form, a);
    va_end(a);
    printf("%s: %s\n", doing.c_str(), s);
}

// ---- The rest of the firmware, as far as a display.cpp asks for it
static uint8_t lies;                   // the way somebody holds it
static int     upright_w, upright_h;
uint8_t display_rotation_quadrant(void) { return lies; }
uint8_t display_turn_of_quadrant(uint8_t q) { return q; }
void    display_geometry_apply_turn(uint8_t) {}
uint8_t idle_panel_brightness(void) { return 200; }

// ---- What is to be seen

typedef std::vector<uint16_t> Picture;
static std::vector<int> place[4];      // per turn: which pixel of the picture each cell of the panel's memory shows, -1 none
static Picture on_glass;

static void draw(int x, int y, int w, int h, const Picture& p) {               // as LVGL has it drawn: in stripes, the numbers low byte first
    std::vector<uint16_t> part(w * h);
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) on_glass[(y + j) * W + x + i] = part[j * w + i] = p[(y + j) * W + x + i];
    display_hal_draw_bitmap(x, y, w, h, part.data());
}
static void draw_all(const Picture& p) { for (int y = 0; y < H; y += 40) draw(0, y, W, min(40, H - y), p); }
static Picture noise(void) { Picture p(W * H); for (auto& v : p) v = rand(); return p; }
static void compare(void) {
    const std::vector<int>& at = place[rotation_transition_shown()];
    arrive();
    int bad = 0, x = 0, y = 0;
    for (size_t c = 0; c < at.size(); c++) if (at[c] >= 0 && panel.glass[c] != on_glass[at[c]] && !bad++) { x = at[c] % W; y = at[c] / W; }
    if (bad) problem("%d pixels are wrong, the first at %d %d", bad, x, y);
}
// The board's own driver tells: a picture that says at each pixel which it is.
static void learn(void) {
    Picture xs(W * H), ys(W * H);
    for (int i = 0; i < W * H; i++) { xs[i] = i % W; ys[i] = i / W; }
    const uint8_t t = rotation_transition_shown();
    panel.shown.clear();
    std::fill(panel.glass.begin(), panel.glass.end(), 0xffff);
    draw_all(xs);
    arrive();
    const Picture found = panel.glass;
    draw_all(ys);
    arrive();
    place[t].assign(found.size(), -1);
    panel.shown.assign(found.size(), 0);
    int n = 0;
    for (size_t c = 0; c < found.size(); c++) if (found[c] != 0xffff) { place[t][c] = panel.glass[c] * W + found[c]; panel.shown[c] = 1; n++; }
    if (n != W * H) problem("the board's own driver shows %d pixels of %d", n, W * H);
}
static void show(void) { for (size_t c = 0; c < panel.shown.size(); c++) panel.shown[c] = place[rotation_transition_shown()][c] >= 0; }
static void hold(int turn) {
    doing = "turned to " + std::to_string(turn);
    lies = turn;
    W = turn & 1 ? upright_h : upright_w;                  // a square one: the same
    H = turn & 1 ? upright_w : upright_h;
    for (int i = 0; i < 6; i++) { display_hal_tick(); delay(30); }
}

// ---- An RGB panel shows the frame buffer while it is written. Every refresh has
// to be one whole picture: the last or, as long as this one is on its way, one before.
static std::vector<Refresh> states;    // whole pictures, the newest last
static bool   strict;                  // no tear, but now and then one voxel_panel.cpp saw coming: painting that suddenly takes much longer
static int    excused;                 // for so many pictures more
static int    slipping;                // and refreshes, after interrupts were lost: ESP-IDF's own are wrong then
static long   detoured, detours_of, slipped;
static long   torn, owned_up, refreshes;       // refreshes that were half and half; pictures voxel_panel.cpp says came too late
static double waited;
static long   waiting_for;             // so many pictures
static double slower = 1;              // the painting is, than usual
static bool   measuring;               // for --time: all as it should be
template <class S> static auto too_late(const S& s, int) -> decltype(s.torn) { return s.torn; }
template <class S> static auto put_right(const S& s, int) -> decltype(s.slipped) { return s.slipped; }
template <class S> static uint32_t put_right(const S&, long) { return 0; }
template <class S> static uint32_t too_late(const S&, long) { return 0; }      // --before: firmware from before it counted them
static void rest(void) {               // everything before now has gone by
    if (!rgb()) return;
    delay(80);
    rgb_seen();
    voxel_panel_stats(true);
    states = {rgb_now()};
}
// A page of flash is erased: nobody gets through, nobody goes on.
static void lose(double ms) { rgb_hold(ms * 1000); delayMicroseconds(ms * 1000); slipping = 4 + ms / 23; }
// An odd number of them is gone, with nobody there to notice: every picture is ten rows too high, and stays so.
static void slip(void) {
    for (int n = 0; n < 100; n++) {
        lose(1.2 + rand() % 100 / 100.0);
        delay(100);
        rgb_seen();
        delay(100);
        const Refresh want = rgb_now();
        for (const Refresh& r : rgb_seen()) if (!memcmp(r.data(), &want[10 * panel.w], (want.size() - 10 * panel.w) * 2) && memcmp(r.data(), want.data(), 100 * panel.w * 2)) return;
    }
    problem("the picture never slips");
}
static void look_at_glass(void) {
    if (!rgb()) return;
    const VoxelStats s = voxel_panel_stats(true);
    owned_up += too_late(s, 0);
    slipped += put_right(s, 0);
    const long through_spare = rgb_detoured();
    if (measuring) { waited += s.wait_us; waiting_for++; detoured += through_spare; detours_of += rgb_changed(); }
    work_takes(slower * (0.92 + rand() % 17 / 100.0) * s.rows / 16);   // fewer lines at once, more strips
    if (strict && too_late(s, 0)) excused = 3; else if (excused) excused--;
    states.push_back(rgb_now());
    if (states.size() > 5) states.erase(states.begin());
    const std::vector<Refresh> seen = rgb_seen();
    const std::vector<bool> spoilt = rgb_spoilt();
    for (size_t k = 0; k < seen.size(); k++) {
        const Refresh& r = seen[k];
        refreshes++;
        bool whole = false;
        for (const Refresh& p : states) whole |= r == p;
        if (slipping && slipping-- && spoilt[k]) continue;
        if (whole) continue;
        torn++;
        if (!strict || excused) continue;
        const Refresh& p = states.back();
        size_t a = 0;
        while (a < r.size() - 1 && r[a] == p[a]) a++;
        problem("half a picture on the glass, wrong from row %d on", (int)a / panel.w);
    }
}

// ---- The world, as voxel.cpp uses it

static long pictures, most, all_pixels;
static double wire, longest;
static void picture(float dt, const char* what) {
    doing = std::string(what) + ", turn " + std::to_string(rotation_transition_shown()) + ", picture " + std::to_string(pictures);
    const long before = panel.pixels;
    wire_time();
    panel.world = true;
    voxel_panel_frame(dt);
    voxel_panel_copy(on_glass.data());                     // waits for the last strips
    panel.world = false;
    look_at_glass();
    compare();
    const long sent = panel.pixels - before;
    const double t = wire_time();
    pictures++;
    all_pixels += sent;
    wire += t;
    if (sent > most) { most = sent; longest = t; }
}
// A picture nobody waits for: its last strips are still on their way after it.
static void leave_one(void) { panel.world = true; voxel_panel_frame(33); panel.world = false; look_at_glass(); }
// No memory for the nth transfer of a picture: a strip is wrong then, but nothing
// waits for what never set out, and the next whole picture is right again.
static void miss_one(int n) {
    refuse(n / 2);
    if (n & 1) voxel_panel_background();                   // a piece of the background, else one of the world
    upset = true;
    leave_one();
    voxel_panel_copy(on_glass.data());
    upset = false;
    refuse(-1);
    voxel_panel_background();
    picture(33, "after a transfer was refused");
}
static VgMeters meters;
static int drivers;                    // whose_bus() while it is the driver's
static size_t before_world;            // so much PSRAM was taken
// What a board with an RGB panel has left before the world comes (wires.py), and all that is counted here is taken from it.
static size_t meters_take;             // of what is counted here, the board's own
static void leave(size_t memory) { leave_memory(board_has ? board_has + meters_take : memory); }
static void bring_up(size_t memory) {
    doing = "opening the world";
    leave(memory);
    if (!board_open(W, H, corner < 0 ? VG_ROUND : corner)) { problem("it doesn't open"); exit(1); }
    voxel_panel_background();
}
static void put_away(void) {
    doing = "putting the world away";
    voxel_panel_close();
    if (still_queued()) problem("%d transfers are still queued", still_queued());
    if (whose_bus() != drivers) problem("the driver hasn't got its bus back");
    if (rgb_listened()) problem("the panel's interrupt still calls the world");
}
// The nth thing the world asks for isn't there, or nothing from it on. Either it
// does without, or it gives everything back, the meters go on as they were, and
// the next try works. The first round has no next try: the device on the bus is
// there for good once it has been had.
static int gave_up, managed, enough;
static void out_of_memory(void) {
    leave(200 * 1024);
    voxel_panel_quit();
    const size_t before = fast_taken();
    if (tasks()) problem("switched off, and its task is still there");
    for (int round = 0; round < 3; round++) for (int n = 0, all = 1; n < all; n++) {
        const bool rest = round != 1;
        doing = "opening the world without the " + std::to_string(n) + (rest ? "th thing and all after it" : "th thing");
        run_out(n, rest);
        const bool open = board_open(W, H, corner < 0 ? VG_ROUND : corner);
        const bool asked = asked_for() > n, last = asked_for() == n + 1;
        run_out(-1, false);
        if (asked) all = n + 2;
        // An RGB panel's last thing is the second picture, and it does without.
        if (rest && open && asked && !(rgb() && last)) problem("it opens");
        if (open) {
            managed++;
            voxel_panel_background();
            picture(33, "with something missing");
            put_away();
            voxel_panel_quit();
        } else gave_up++;
        doing = "after it";
        if (fast_taken() != before) problem("%d bytes are still taken", (int)(fast_taken() - before));
        if (tasks()) problem("its task is still there");
        if (whose_bus() != drivers) problem("the driver hasn't got its bus back");
        draw_all(noise());
        compare();
        if (!round) continue;
        bring_up(200 * 1024);
        picture(33, "at the next try");
        put_away();
        voxel_panel_quit();
        draw_all(noise());
        compare();
    }
}
// What was enough to open the world is enough every other time, too: whatever stays
// behind the meters mustn't be asked for again.
static void once_more(void) {
    doing = "opening the world again";
    int no = 0, yes = 400 * 1024;
    while (yes - no > 512) {
        const int n = (no + yes) / 2;
        voxel_panel_quit();
        leave_memory(n + fast_taken());
        (board_open(W, H, corner < 0 ? VG_ROUND : corner) ? yes : no) = n;
    }
    for (int n = 0; n < 3; n++) {
        voxel_panel_quit();
        leave_memory(yes + fast_taken());
        if (!board_open(W, H, corner < 0 ? VG_ROUND : corner)) problem("%d bytes were enough, and now they aren't", yes);
        put_away();
        doing = "opening the world again";
        if (!board_open(W, H, corner < 0 ? VG_ROUND : corner)) problem("%d bytes were enough the first time", yes);
        put_away();
    }
    enough = yes;
    voxel_panel_quit();
}
static void numbers(void) {
    VgNow n = {};
    char reset[2][24];
    n.hour = rand() % 24;
    n.epoch = 1770000000u;
    snprintf(n.clock, sizeof(n.clock), "%d:%02d", rand() % 24, rand() % 60);
    for (int r = 0; r < 2; r++) { n.used[r] = rand() % 101; n.pace[r] = rand() % 101; n.level[r] = 1 + rand() % 3; snprintf(reset[r], sizeof(reset[r]), "Resets in %dh", rand() % 24); }
    n.fable = rand() % 101;
    snprintf(n.word, sizeof(n.word), "Elucidating");
    vg_now(&n);
    tool_meters(W, H, corner < 0, &n, reset[0], reset[1], n.word, &meters);
}

int main(int count, char** v) {
    W = upright_w = atoi(v[1]); H = upright_h = atoi(v[2]); corner = atoi(v[3]);
    const std::string turns = v[4];
    srand(atoi(v[5]));
    if (count > 6 && *v[6]) log_to(v[6]);
    const bool plain = count > 7;
    on_glass.resize(W * H);
    panel.carries_on = board_carries_on;
    if (board_ram[0]) { panel.w = board_ram[0]; panel.h = board_ram[1]; panel.turns = true; }
    panel.start();
    panel_on(board_cs, board_dc);

    doing = "starting";
    display_hal_init();
    display_hal_begin();
    drivers = whose_bus();
    for (char t : turns) { hold(t - '0'); learn(); }
    before_world = slow_memory();
    meters_take = fast_taken();

    if (rgb() && at_the_limit && !plain && (count <= 6 || !*v[6])) { doing = "strips at the first and last moment"; at_the_limit(); }

    // An RGB panel also: no memory for its spare, painting that takes far too long, a reading that stands still, and lost interrupts.
    enum { AS_IT_SHOULD, NO_SPARE = 3, SLOW, STILL, LOST };
    for (size_t i = 0; i < (rgb() ? 7 : turns.size() * 2); i++) {
        const int turn = turns[i % turns.size()] - '0';
        hold(turn);
        doing = "the meters";
        show();
        const Picture p = noise();
        draw_all(p);
        compare();
        const int last[4] = {W / 4 & ~1, H / 4 & ~1, W / 3 & ~1, min(40, H / 3) & ~1};     // the driver believes the panel still has this window
        draw(last[0], last[1], last[2], last[3], noise());
        compare();
        if (plain) { display_hal_set_brightness(100 + i); continue; }

        // From the meters into the world, a while in it, and back.
        if (!i && (count <= 6 || !*v[6])) { out_of_memory(); once_more(); draw_all(noise()); compare(); }
        const int trouble = rgb() && i >= NO_SPARE ? i : AS_IT_SHOULD;
        if (trouble == NO_SPARE) no_more_than(W * H * 2 - 1);
        slower = trouble == SLOW || trouble == NO_SPARE ? 3 : i == 1 ? 1.3 : i == 2 ? 0.7 : 1;
        torn = owned_up = 0;
        if (trouble == STILL) rgb_stands(true);
        if (trouble == LOST) slip();                       // on the meters already
        bring_up((i % 3 == 0 ? 400 : i % 3 == 1 ? 190 : 150) * 1024);
        no_more_than(~(size_t)0);
        numbers();
        draw(last[0], last[1], last[2], last[3], noise());     // lv_refr_now: the driver has the bus as well now
        compare();
        display_hal_set_brightness(90);
        rest();
        if (rgb() && i == 1) {                             // nobody has listened for long when the first picture is due
            put_away();
            bring_up(190 * 1024);
        }
        vg_change(&meters, 0);
        work_takes(slower * voxel_panel_stats(false).rows / 16);
        strict = !trouble || trouble == SLOW || trouble == LOST;
        slipped = 0;
        measuring = !i;
        const uint32_t set_out = micros();
        const long first = pictures;
        for (int n = 0; n < 200 && vg_changing(); n++) picture(90, "from the meters");
        if (vg_changing()) problem("it never gets there");
        for (int n = 0; n < (trouble == LOST ? 60 : 30); n++) {
            if (n % 10 == 3) vg_play(rand() % vg_acts());
            if (n % 10 == 5) numbers();
            if (n % 7 == 2) display_hal_set_brightness(100 + n);
            if (trouble == LOST && n % 2) lose(n % 4 == 1 ? 1 + rand() % 200 / 100.0 : 20 + rand() % 40);
            if (trouble == STILL && (n == 8 || n == 20)) rgb_stands(n == 20);      // comes to life, and stops on the way
            // Turned while it is on, but not every time: a turn has the driver
            // forget its window, and would hide it if nothing else did.
            if (n == 12 && turns.size() > 1 && i % 3 != 2) {
                const int other = turns[(i + 1 + i / turns.size()) % turns.size()] - '0';
                const bool another = (other ^ turn) & 1 && W != H;         // another picture: voxel.cpp gives the panel back
                leave_one();
                if (another) put_away();
                hold(other);
                show();
                if (another) bring_up(200 * 1024);
            }
            picture(n % 5 == 4 ? 1500 : 33, "in the world");
        }
        // The log is for comparing with firmware from before there was a way out of this.
        if ((count <= 6 || !*v[6]) && !rgb()) for (int n = 0; n < 16; n++) miss_one(n);
        numbers();
        vg_change(&meters, 1);
        for (int n = 0; n < 200 && vg_changing() == 1; n++) picture(90, "to the meters");
        vg_change_end();
        leave_one();                                       // as in the firmware: the last strips are on their way
        if (strict && owned_up > (pictures - first) / 30) problem("%ld of %ld pictures too late for the reading", owned_up, pictures - first);
        if (trouble == NO_SPARE && torn && !owned_up) problem("torn %ld times, and it says never", torn);
        if (trouble == LOST && slipped < 5) problem("%ld times put right, and it should be more", slipped);
        if (trouble == STILL && (micros() - set_out) / (pictures - first) > 80000) problem("it waits for a reading that stands still: %d ms a picture", (int)((micros() - set_out) / (pictures - first) / 1000));
        strict = false;
        if (trouble == STILL) rgb_stands(false);
        put_away();
        if (trouble == LOST && voxel_panel_mend) {
            // Leaving wrote to flash, and just then it slipped.
            slip();
            doing = "the meters after a slip";
            voxel_panel_mend();
            if (rgb_listened()) problem("the panel's interrupt still calls the world");
            rgb_seen();
            delay(60);
            for (const Refresh& r : rgb_seen()) if (r != rgb_now()) problem("still ten rows too high");
        }
        doing = "the meters again";
        // A driver that lent its bus knows that its window is gone. The others don't:
        // main.cpp has everything drawn anew after the world, from the top.
        if (!board_lends) draw_all(noise());
        draw(last[0], last[1], last[2], last[3], noise());
        arrive();
        const std::vector<int>& at = place[rotation_transition_shown()];
        int bad = 0;
        for (size_t c = 0; c < at.size(); c++) if (at[c] >= 0) {
            const int x = at[c] % W - last[0], y = at[c] / W - last[1];
            bad += x >= 0 && y >= 0 && x < last[2] && y < last[3] && panel.glass[c] != on_glass[at[c]];
        }
        if (bad) problem("%d pixels are wrong in what LVGL draws first", bad);
        draw_all(noise());
        compare();
        if (i % 2) {
            voxel_panel_quit();                            // the setting is off
            if (slow_memory() != before_world) problem("%d bytes of PSRAM are gone", (int)(slow_memory() - before_world));
        }
    }
    if (rgb()) wire = waited / waiting_for * pictures, longest = 100000.0 * detoured / max(1L, detours_of);
    if (gave_up < 5 || !managed) if (count <= 6) problem("nothing was missing: %d, %d", gave_up, managed);
    if (enough) printf("opens with %d bytes free\n", enough);
    if (pictures) printf("fine %ld %.0f %.2f %ld %.2f\n", pictures, (double)all_pixels / pictures, wire / pictures / 1000, most, longest / 1000);
    fflush(stdout);
    _exit(problems ? 1 : 0);                               // the other task still waits for work
}
