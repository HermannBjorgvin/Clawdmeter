// Nothing of a room is seen beside the door one looks through (world_door.c, Prop.through).
// Every room there is, in every age it has: he goes in and comes out again, by day, at
// night and in snow, and with a tap to the meters on the way. Knows the inside of the renderer.
//
//   doors <w> <h> <corner, -1 round> [all]          all: each room of each age in all three, and more pictures of each way
//
// While there is a house in front of the room each picture is drawn again with nothing in
// there, and with another room. Beside the door it has to be the same as one of the two: the
// land by the door ends at a hole in the one and at a floor in the other. And as good as
// nothing may be other than without a room, but on the way to the meters, where the land
// round it is on the move. That finds whatever comes to be drawn some
// other way as well, as the guests of the club were.
//
// And nothing of the ground may be left unpainted, from the first picture with the door open to the last.
//
// On stdout a line for each thing it has to say, as matrix.c.
#include "world_places.h"
#include "world_change.h"
#include "world_shapes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FRAME (1000 / 30.0f)
#define FEW 3                          // pixels: as many may be others, where a line of the ground is rounded
#define EDGES ((glass.w + glass.h) / 15)         // and so many than without a room: there the land beside the door ends at a hole

void tool_meters(int w, int h, int round, const VgNow* n, const char* reset0, const char* reset1, const char* word, VgMeters* m);
void tool_him(const char* how, int w, int h, VgMeters* m);

static VgMeters meters;
static uint16_t *background_, *with, *without, *other;
static int problems, looked, ways;
static const struct { const char* name; float hour, snow; } OUTSIDE[3] = {{"day", 13, 0}, {"night", 21, 0}, {"snow at night", 19, 1}};

// -DFIND_HOLES (world_paint.c): what nobody painted has a colour that nothing has.
#define PINK 0xf8f8
uint16_t unpainted;

static void* zeroed(unsigned n, int fast) { (void)fast; return calloc(1, n); }
static void picture(uint16_t* p) {
    world_picture();
    vg_blocks_share();
    vg_prep();
    vg_shapes(0);
    vg_shapes(1);
    for (int y = 0; y < glass.h; y += 16) vg_rows(y, y + 16 < glass.h ? y + 16 : glass.h, p + y * glass.w, 0, glass.w);
}
static void forget(void) { memset(remembered, 0, MAX_REMEMBERED * sizeof(Remembered)); }         // the ground of the other one
// How many pixels of the ground nobody paints, and where. Just under the horizon some places end in the dark.
static int holes(int* x, int* y) {
    unpainted = PINK;
    picture(with);
    unpainted = 0;
    int n = 0;
    for (int py = (int)pic.horizon + 10 * layout.pixels[0]; py < glass.bottom; py++) {
        int left, right;
        if (layout.round) left = CENTER - half_width(py), right = CENTER + half_width(py);
        else glass_visible(py, py + 1, 1, &left, &right);
        for (int px = left; px < right; px++)
            if (with[(py + glass.dy) * glass.w + px + glass.dx] == PINK && !n++) *x = px + glass.dx, *y = py + glass.dy;
    }
    return n;
}
// How many pixels beside the opening are of the room, and where. -1: there is no house before it.
static int beside_it(int* x, int* y) {
    Stage* s = &stages[stage_count - 1];
    const int place = s->place;
    forget();
    picture(with);
    if (!way_in.on || way_in.z < 5) return -1;
    const float q = glass.focal / way_in.z;
    const int left = floor_int(screen_x(way_in.x + way_in.left, q) + glass.dx) - 1, right = floor_int(screen_x(way_in.x + way_in.right, q) + glass.dx) + 2;
    const int top = floor_int(screen_y(way_in.foot + way_in.top, q) + glass.dy) - 1, foot = change.on ? glass.h : floor_int(screen_y(0, q) + glass.dy) + 2;       // tapped away the ground before it goes down first
    // On the way to the meters he is before the house, in the light of the room he comes from.
    const float side = change.on ? 3 * him->q + fabsf(him->back_x) : 0, him_left = him->left - side + glass.dx, him_right = him->left + 56 * him->q + side + glass.dx, him_top = him->top - side - him->back_y + glass.dy, him_foot = him->ground + side + glass.dy;
    s->place = PLACE_NONE;
    forget();
    picture(without);
    s->place = place == PLACE_ROOM ? PLACE_CLUB : PLACE_ROOM;
    forget();
    picture(other);
    forget();
    s->place = place;
    int n = 0, edges = 0;
    for (int i = 0; i < glass.w * glass.h; i++) {
        const int px = i % glass.w, py = i / glass.w;
        if (with[i] == without[i] || (px >= left && px < right && py >= top && py < foot)) continue;
        if (change.on && px > him_left && px < him_right && py > him_top && py < him_foot) continue;
        if (!edges++) *x = px, *y = py;
        if (with[i] != other[i] && !n++) *x = px, *y = py;
    }
    return !change.on && edges > EDGES ? edges : n > FEW ? n : 0;
}
// To look at: DOORS_TO is a folder for them, as the panel is sent them.
static void keep(const Address* a, int age, int out, int way) {
    const char* to = getenv("DOORS_TO");
    char name[300];
    for (int k = 0; to && k < 2; k++) {
        snprintf(name, sizeof(name), "%s/%s-%d-%d-%d-%d.565", to, ACT_NAMES[a->act], age, out, way, k);
        FILE* f = fopen(name, "wb");
        if (f) { fwrite(k ? without : with, 2, glass.w * glass.h, f); fclose(f); }
    }
}
static void sets_out(const Address* a, int age, int out) {
    VgNow n = {.hour = OUTSIDE[out].hour, .clock = "9:00", .used = {42, 67}, .fable = 31, .pace = {55, 48}, .level = {1, 2}, .epoch = 1798156800};
    vg_town = age * 1000 + 500;
    vg_start = a->x - 40;
    vg_weather = OUTSIDE[out].snow > 0 ? 2 : 0;
    vg_snow(OUTSIDE[out].snow, .7f * OUTSIDE[out].snow);
    vg_now(&n);
    vg_reset();
    for (int i = 0; i < 20; i++) world_run(FRAME);
    vg_play(a->act);
}
// To the meters, while he is so far from the door, and back to him.
static void tapped(const Address* a, int age, int out, int leaving, float from) {
    sets_out(a, age, out);
    int came = 0, worst = 0, seen = 0, x = 0, y = 0, back = 0;
    for (int i = 0; i < 6000; i++) {
        world_run(FRAME);
        came |= stage_top()->place == a->place && !stage_top()->door;
        if (came != leaving || !stage_top()->door) continue;
        world_picture();
        if (way_in.on && (leaving ? way_in.z > from : way_in.z < from)) break;
    }
    for (; back < 2; back++) {
        tool_meters(glass.w, glass.h, layout.round, &told, "Resets in 1h 36m", "Resets in 3d 18h", "* Elucidating...", &meters);
        if (back) tool_him("walks", glass.w, glass.h, &meters);
        if (!vg_change(&meters, !back)) return;
        for (int i = 0; i < 3000 && vg_changing() == 1; i++) {
            vg_step(FRAME);
            if (!change.on || !change.world || !stage_top()->door || i % 3) continue;
            int px = 0, py = 0;
            const int others = beside_it(&px, &py);
            if (others < 0) continue;
            seen++, looked++;
            if (others <= worst) continue;
            worst = others, x = px, y = py;
            keep(a, age, out, 2 + leaving);
        }
        vg_change_end();
    }
    ways += seen > 0;
    if (!worst) return;
    problems++;
    printf("problem\tdoors\t%s %s, tapped\tin age %d, %s, %d pixels of the room are beside its door, one at %d, %d\n", ACT_NAMES[a->act], leaving ? "out" : "in", age, OUTSIDE[out].name, worst, x, y);
}
static void there_and_back(const Address* a, int age, int out, int every) {
    sets_out(a, age, out);
    int came = 0, seen[2] = {0, 0}, worst[2] = {0, 0}, x[2], y[2], hole = 0, hole_x = 0, hole_y = 0;
    float at[2], hole_z = 0;
    for (int i = 0; i < 6000; i++) {
        world_run(FRAME);
        came |= stage_top()->place == a->place && !stage_top()->door;
        if (came && stage_top()->place == PLACE_HOME) break;
        if (stage_top()->place != a->place || !stage_top()->door) continue;
        int px = 0, py = 0;
        const int bare = i % (every / 3) ? 0 : holes(&px, &py);
        if (bare > hole) {
            hole = bare, hole_x = px, hole_y = py, hole_z = way_in.z;
            keep(a, age, out, 4);
        }
        if (i % every) continue;
        const int others = beside_it(&px, &py);
        if (others < 0) continue;
        seen[came]++;
        looked++;
        if (others <= worst[came]) continue;
        keep(a, age, out, came);
        worst[came] = others, x[came] = px, y[came] = py, at[came] = way_in.z;
    }
    if (hole) {
        problems++;
        printf("problem\tdoors\t%s\tin age %d, %s, %d pixels are painted by nobody, the first at %d, %d, the door %.0f cells away\n", ACT_NAMES[a->act], age, OUTSIDE[out].name, hole, hole_x, hole_y, hole_z);
    }
    for (int i = 0; i < 2; i++) {
        ways += seen[i] > 0;
        if (!seen[i]) {
            problems++;
            printf("problem\tdoors\t%s %s\tin age %d, %s, he never %s\n", ACT_NAMES[a->act], i ? "out" : "in", age, OUTSIDE[out].name, i ? "came out" : "went in");
        } else if (worst[i]) {
            problems++;
            printf("problem\tdoors\t%s %s\tin age %d, %s, %d pixels of the room are beside its door, one at %d, %d, the door %.0f cells away\n", ACT_NAMES[a->act], i ? "out" : "in", age,
                   OUTSIDE[out].name, worst[i], x[i], y[i], at[i]);
        }
    }
}

int main(int count, char** v) {
    if (count < 4) return 2;
    const int w = atoi(v[1]), h = atoi(v[2]), corner = atoi(v[3]), all = count > 4;
    vg_alloc = zeroed;
    vg_release = free;
    background_ = calloc(w * h, 2);
    with = calloc(w * h, 2);
    without = calloc(w * h, 2);
    other = calloc(w * h, 2);
    if (!vg_glass(w, h, corner < 0 ? VG_ROUND : corner) || !vg_init(background_)) { puts("note\tdoors\t\tno world on this glass"); return 0; }
    vg_wanders = 0;
    vg_gap = 240000;
    for (int i = 0; i < N_ADDRESSES; i++) {
        const Address* a = &ADDRESSES[i];
        for (int age = a->from; a->house && age <= a->to; age++)
            for (int out = 0; out < 3; out++) if (all || out == (age + i) % 3) {
                there_and_back(a, age, out, all ? 3 : 6);
                for (int leaving = 0; leaving < 2; leaving++) tapped(a, age, out, leaving, age & 1 ? 60 : 125);
            }
    }
    if (!problems) printf("note\tdoors\t\tnothing beside them, %d pictures of %d ways through one\n", looked, ways);
    return 0;
}
