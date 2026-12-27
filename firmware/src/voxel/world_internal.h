#pragma once
#include "world.h"
#include "world_data.h"
#include "world_dial.h"
#include "world_math.h"
#include "world_town.h"
#include "world_town_data.h"
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#include "sdkconfig.h"
// Any other chip than an S3 has no world (voxel.cpp), only its painters for the
// meters of a round panel. They do without his drawings and without the fast
// memory: there is hardly any left.
#if CONFIG_IDF_TARGET_ESP32S3
#define PAINTERS_ONLY 0
#else
#define PAINTERS_ONLY 1
#undef IRAM_ATTR
#define IRAM_ATTR
#endif
#else
#define PAINTERS_ONLY 0
#define IRAM_ATTR
#endif

// What the files of the renderer share. Everybody else uses world.h.
//
// Lengths are in cells: one cell is one of Clawd's own pixels. x runs to the
// right, h up and z away from the camera, which looks straight ahead: whatever
// is z cells away is drawn glass.focal / z pixels a cell ("zoom"). The ground
// is a grid of blocks, 4 cells wide near by, 8 and 16 further out. Every place
// has its own x (Stage.base more than the world's) and its own z, 0 on the
// lane Clawd walks, which is LANE_Z from the camera.
// Times are in ms on the world's own clock (world.c).
//
// One picture, in the order of world.h:
//   vg_begin         world.c     moves the clock, the player (world_player.c) and
//                                the day (world_day.c) on, and lays out the rows
//   vg_blocks_share  world_blocks.c   how high and what colour every block is,
//                                     from its place (PLACES in world_places.c; each
//                                     has a file: world_home.c, world_city.c ...)
//   vg_prep          world_draw.c     props (world_places.c), Clawd (world_clawd.c,
//                                     world_body.c) and the letters (world_words.c; what he has to
//                                     say when somebody is needed: world_call.c) find
//                                     their spot
//   vg_shapes        world_draw.c     all of it as flat shapes, far to near
//   vg_rows          world_paint.c    shapes to pixels
//   vg_strip_due     world_sent.c     what of them the panel doesn't have yet

#define TICK 5.0f                      // the world moves on in steps of so many ms, whatever the frame rate
#define CAMERA_H 19.8f                 // how high the camera is
#define LANE_Z 88
#define FAR_Z 416.0f                   // nothing further out than this
#define NEVER 1e9f                     // a time that hasn't come yet; -NEVER: long ago

// ---- What goes where on the glass (world_layouts.c)

// A line of lettering: its font, its middle, so many pixels to the right of
// the middle of the window, and the line it stands on. {0}: not on this glass.
typedef struct { uint8_t face; int16_t dx, y; } Line;

// Everything that depends on the panel. In pixels of the panel, from its top
// left corner. There is one for every size; world_layouts.c says how to make
// another.
typedef struct {
    const char* name;
    int16_t w, h;                      // the panel it is made for
    uint8_t round;

    struct { int16_t left, top, right, bottom; } window;   // what the world is seen through, up to, not including, right and bottom
    int16_t hole;                      // round: the radius of the window instead

    // The camera. pixels: of one of Clawd's own pixels, so how large he is: on
    // his walk, where he waits for you, and when he stands at the glass. The
    // horizon is a row, for the walk and at the glass. He stands
    // CAMERA_H * pixels below it.
    uint8_t pixels[3];
    float horizon[2];
    struct { uint8_t pixels; int16_t horizon; } half;      // the first of each where the world is drawn at half the size and doubled (C6), both even; 0: nowhere

    // At the top of the sky, always in this font: the clock, clock_ampm the one
    // with AM or PM where that has a place of its own (y 0: it hasn't).
    // Nothing is under it. How full the bars are they say themselves.
    Line clock, clock_ampm, fps;
    Line say[2];                       // round: what the meters say when somebody is needed, over two lines. Here he only begs
    uint8_t say_small;                 // its font when that is too wide
    int16_t say_close[2];              // and the lines then
    int16_t quiet_from, quiet_rows;    // behind the clock the picture is darker: above that row, and over so many under it less and less
    struct { int16_t dx, half, top, bottom; } starless[2];     // no stars there

    // The spinner word. word_top 0: over the world. Otherwise it has the rows
    // from there to the end of the panel to itself, on black.
    Line word;
    int16_t word_top;
    uint8_t no_star;                   // no room for the star beside it

    // The two bars, 0 the session and 1 the week; the only one there is has the
    // first place, next to the world. Rings: from which radius to which. Straight ones run from edge to edge: their first row, and how
    // many there are.
    int16_t rings[2][2];
    uint8_t open, clock_half;          // both rings begin and end so many degrees from the top, and the clock stands in that opening, AM and PM small beside the figures, in this font. 0: closed
    int16_t bar_y[2], bar_h;

    // The sky. The sun and the moon are 13 x 13 of their own pixels. Each has
    // a lane, orb_dx from the middle, the sun on the left and the moon on the
    // right. orb_top: the row of its middle when it is all the way up.
    uint8_t orb_pixel, orb_one;        // orb_one: there is only the left lane, and they take turns
    int16_t orb_dx, orb_top;
    uint8_t stars;                     // how many
    int16_t star_rows;                 // in so many rows from the top
    int16_t glow_rows;                 // so far up from the horizon the glow over the land reaches, and it is softer; 0: not that far (world_sky.c)
} Layout;
extern Layout layout;                  // the one in use, moved to where it belongs if the panel is larger
int layout_choose(int w, int h, int round);    // 0: there is none that small

// ---- The glass (world_glass.c)

// The picture is drawn around this pixel, the middle of the window. Pixel x, y
// of the picture is x + glass.dx, y + glass.dy on the panel. Rows and columns
// of the layout are the panel's: on_picture_x, on_picture_y.
#define CENTER 233

typedef struct {
    int w, h;                          // the panel
    int corner;                        // the radius of its corners, or VG_ROUND
    int dx, dy;
    int ox, oy;                        // so far all of it is from where it belongs just now (world_wander.c)
    int hole;                          // radius of the round window
    int top, bottom, left, right;      // the window, on the picture
    int gap;                           // round: above that row it is what is between the ends of the rings
    float focal;
    float horizon_home, horizon_call;
    float way_near, way_far, near_z, waiting_z;    // his distances on this panel (glass_z)
    int same_distances;                // as on the round panel the acts were made for
    float sky_scale;                   // the sky, against the one of that panel
    float behind_clock;                // so much of its light the picture has there: a clock in a smaller font needs a darker one
    float quiet_from, quiet_step;      // layout.quiet_from on the picture, and 1 / layout.quiet_rows
    float wide;                        // how much wider the view is than theirs, at least 1: scenery has to begin further out
    int coarse_z[2];                   // from here on blocks are 8, and 16 cells wide
} Glass;
extern Glass glass;
static inline int on_picture_y(int row) { return row - glass.dy; }
// Where the clock stands so many blocks above the horizon nothing of the land
// comes near it, the smoke of his chimney included. On a lower glass there is
// none.
#define HEADER_CLEAR 14
static inline int header_clear(void) { return glass.horizon_home - on_picture_y(layout.clock.y + 6) >= HEADER_CLEAR * layout.pixels[0]; }
// How far on this panel, when the acts say so far.
float glass_z(float z);
// How high something may fly at home, so far behind him, and stay clear of the
// clock, and of the sun and the moon where they leave no room between them (away:
// of the clock alone). In cells, to its top.
float glass_ceiling(float z, int away);
#define HALL_LONG 64                   // so much further from it he is at the front door
int walls_high(float z, int least);     // a wall there goes up to the top of the picture, behind the clock
#define CURTAIN_H 47                   // the one of the club: over it are bare bricks
// What can be seen of rows y0 to y1 of the picture, between which columns:
// inside the window, or all of the glass.
void glass_visible(int y0, int y1, int window, int* left, int* right);
void glass_reach(int bottom, int seen);
void glass_at_rest(void);
#define ROUND_FAR 3                    // it wanders so far at most on a round glass: the outer ring has four pixels to the edge
void glass_moves(int ox, int oy);
int wander_on(float ms);               // 1: the background is on its way, paint nothing there
int wander_on_its_way(void);
void wander_through(void);             // all of what is left of that, at once
int wander_back(float dt);             // it went a pixel
void wander_home(void);
void wander_reset(void);
void wander_forget(void);
void glass_opens(float open);          // the rings are: in radians from the top
extern uint16_t* background;           // the whole panel: the bars, and black
extern uint8_t* half_widths;           // VG_MAX_H + 1. This, rim_first, row_blocks, strip_of_row and him are read all the time: one piece of fast memory (vg_init)
// Round: how much of the pixels on the rim lies inside, of 32, from the
// outside in; a row at a time, from the middle row on.
#define MAX_RIM 1000
#define MAX_GAP 118                    // rows between the ends of the rings that are wider than the round window
#define RIM_ROWS (VG_MAX_W / 2 + 1 + MAX_GAP + 1)
extern uint16_t* rim_first;            // RIM_ROWS: from the middle outwards, and then those of the gap from the top
extern uint8_t* rim_cover;
// Half the width of the window on this row.
static inline int half_width(int y) { return half_widths[y + glass.dy]; }

// ---- The picture being drawn (world.c)

typedef struct {
    float ms;
    float x, z;                        // where Clawd is
    float cam_x, cam_z, cam_h;         // cam_z: how far it has gone after him into the picture, cam_h: CAMERA_H, or lower under the top of a door (world_door.c)
    float zoom;                        // of Clawd
    float nearness;                    // the same whatever the panel: 5 at home, 12 at the glass
    float horizon;                     // its y
    int bottom;                        // the ground ends there
    float dim_tall;                    // how much darker it is behind the clock, 0..1
    float sky;                         // how much of the glow in the air there is
    float lift;                        // how high he is carried: by the water or his cloud
    float afloat;                      // 0 on the ground, 1 on the water
    float on_cloud;
    float turn;                        // -1 his left side shows, 1 his right
    int anim, frame, mirrored, act;
} Picture;
extern Picture pic;

void world_forget(void);               // the next picture starts from the beginning
// All clocks go back now and then (world.c). One that never ran, NEVER or
// -NEVER, stays. A time may be below 0 afterwards, so that says nothing.
void world_younger(float by);
// By a whole number of these: the spinner has a new word every 4000 ms and its
// star goes round in 1560, and neither may jump.
#define CLOCKS_BACK 156000.0f
// So often has something gone round that takes so many ms. A whole number of them
// goes into CLOCKS_BACK, so it takes a little more or less than that.
static inline float turns_at(float now, float ms) { return now * (floorf(CLOCKS_BACK / ms + .5f) / CLOCKS_BACK); }
static inline float turns_of(float ms) { return turns_at(pic.ms, ms); }
static inline void clock_back(float* t, float by) {
    if (fabsf(*t) < NEVER / 2) *t -= by;
}

static inline float screen_x(float x, float zoom) { return CENTER + (x - pic.cam_x) * zoom; }
static inline float screen_y(float h, float zoom) { return pic.horizon + (pic.cam_h - h) * zoom; }
// The picture goes up to the top behind the clock, and all of it is darker there, the sky, a roof and a wall alike: so the
// clock stays easy to read by day. All its light it has from quiet_rows under quiet_from on.
static inline float haze(float y) {
    const float v = clampf((y - glass.quiet_from) * glass.quiet_step, 0, 1);
    return 1 - (1 - glass.behind_clock) * (1 - v) * pic.dim_tall;
}
// How bright something is so far away: the far end of the world is dark.
static inline float distance_light(float z) {
    const float u = clampf((FAR_Z - z) / 270, 0, 1);
    return u * (.35f + .65f * u);
}

// ---- The change between the meters and the world (world_change.c)

// How the land comes up, in a ring around him: 1 / how fast that spreads, in
// cells a second; 1 / the seconds for a block; how much later than its
// neighbour it may be; how much of a step in z counts. So far around him they
// are less uneven. It comes from under the glass, or tiled: out of the floor of
// the meters. For so much of its way a block is still flat, and its colour runs
// over its place in the tile.
struct ChangeWave { float per_cell, per_block, uneven, depth, calm, tiled; };
// What it does to a picture of the world. All of it is still while on is 0.
extern struct Change {
    int on;
    int world;                         // there is a picture of the world in this one; if not only its parts (world_parts.h)
    int whole;                         // the panel is painted from edge to edge, without the background
    int window[4];                     // then what of it, left, top, right, bottom: all that is there or was in the last picture
    int own_words;                     // the world writes its header itself, else it is parts
    uint16_t bg;                       // of the panel, while whole
    uint32_t clock[2];                 // round: the colours of the clock and of its AM or PM on their way, 0xRRGGBB
    struct ChangeWave wave;
    float wave_s;                      // the land comes up in a ring around wave_x: so many seconds ago it began
    float wave_x;
    float rise;                        // pixels the sky still has to come up
    float orb;                         // and the sun, or the moon: how much of its way from under the glass, 1: not here yet
    float high;                        // and how much of its light the sky has there at the top of the glass
    float glow, stars, dim;            // 0 to 1: how much there is of the glow in the air, of the stars, and of the dark behind the header
    struct { const VgDial* dial; uint32_t c; float k; } floor;                 // the one of the meters, behind the land; k: how much of it there is
    int held;                          // the camera is at cam_x
    float cam_x;
    float hurry;                       // above 0: so many times faster he comes to the end of what he is doing
    int him;                           // 0: as he lives there, 1: as below, -1: he isn't there
    float him_x, him_up, him_turn;     // in cells; up: over what he stands on
    float him_z;                       // his distance (player_distance), 0: on the lane
    int him_anim, him_frame, him_mirrored;
    int him_key;                       // at his abacus: which key that drawing is of
    float solid;                       // 1: he is one cell thick, 0: as flat as on the meters
    const uint16_t* him_colors;        // his front, 0: CLAWD_565
    float sinks;                       // what is tall goes first, for so many seconds now, 0: it doesn't
    float ground;                      // how much of the height of the path under him there is
    float thud_s, thud_x;              // he has landed there so long ago, below 0: he hasn't
} change;
int change_step(float dt);             // instead of vg_begin
void change_catch_up(void);            // after a jump to its end
// A block that is still under the ground.
#define GONE (-900.0f)
#define NOTHING_THERE (GONE - 1)       // what a place says where it has no block
static inline int is_gone(float h) { return h <= GONE; }
// How far a block, or what stands there, has come up: 0 to 1 and beyond.
static inline float change_risen(float x, float z) {
    const struct ChangeWave* w = &change.wave;
    const float dx = x - change.wave_x, dz = (z - LANE_Z) * w->depth, away = sqrtf(dx * dx + dz * dz);
    return (change.wave_s - away * w->per_cell - w->uneven * rand01(floor_int(x), floor_int(z + pic.cam_z), 70) * (away < w->calm ? away / w->calm : 1)) * w->per_block;
}

// How much is left of what is tall, dx cells aside from him: what is right
// behind him goes first.
#define SINK .2f                       // seconds each
#define SINK_LATER .14f                // and so much later the last of them
static inline float change_stands(float dx) { return change.sinks <= 0 ? 1 : 1 - ease((change.sinks - SINK_LATER * fminf(fabsf(dx) * (1 / 60.0f), 1)) * (1 / SINK)); }

// The floor of a round glass's meters (world_floor.c): columns x0 to x1 of row y
// of the panel, over what is there, to[0] is column x0. raw: as the world's own
// pixels are, else as LVGL has them.
void floor_row(const VgDial* d, float at, uint32_t rgb, float k, int y, int x0, int x1, uint16_t* to, int raw);
float floor_near(float x);             // where he comes to rest on it: from x on a few cells to the side
void floor_home(float x);              // there he stands now, on the meters
float floor_at(void);                  // and there he is on his tile, 0 to 16 cells

// The world's clocks alone, and one picture of it as it is then.
void world_run(float dt);
float world_now(void);
float world_cam(void);                 // where its own camera is then
void world_picture(void);
void world_no_picture(int warm_up);    // but so many rows of blocks are worked out ahead

// ---- Clawd, and where he is (world_player.c)

typedef struct {
    int act, seg, key;                 // seg: SEG_IN, SEG_LOOP or SEG_OUT
    int leave;                         // he should come to an end
    int next;                          // the act after this one, -1: he decides
    float answered_ms;                 // his call has been: he leaves then, whatever he is doing. NEVER: it hasn't
    float act_ms, seg_ms, loop_ms, key_ms;   // when the act, the segment, its loop and the drawing began
    float x, z;                        // where he was when this drawing, and this segment, began (z: player_distance)
    float deep;                        // and how far behind his lane (world_walk.c)
} Player;
enum { SEG_IN, SEG_LOOP, SEG_OUT };
extern Player player;
float player_x(float t);
float player_distance(float t);        // from the camera, as the acts have it (glass_z)
float player_deep(float t);            // behind his lane
void player_room(int place, int z, float t);   // the room behind it, so far from his lane
void player_in_room(void);             // and he stands in it: from here on that is his lane
void player_from_room(int deep, float lap);      // and back: that x of his lap is so far before him
void player_shut(void);                // the room is no longer there
void player_turns(int place, float t, float speed, float dur);   // the land turns into it then
void follow_into(float to);            // the camera goes so far into the picture, on a soft spring. Every tick
int follow_rests(void);                // and is back on his lane
void player_strays(float x);           // he is here, in the middle of his walk, as player_place has it, and still as deep in
void player_comes_back(float x);          // and from there he walks to his lane
const Key* keys_far(int from, int to, float cells);        // so many cells on in the loop of these drawings
void player_reset(void);

// He walks to any place there is (world_walk.c says more). x: the world's, deep: cells behind his lane.
void walk_to(float x, float deep);     // from there to the next, and so on
void walk_through(float x, float deep);          // the same with his arms before him, through a door
void walk_then(int act);               // what he does when he is there
#define A_STEP .5f                     // cells: nearer than that he is there
extern float walk_x, walk_deep;        // so far the drawing that is up takes him
void walk_reset(void);
void walk_starts(int key);
void walk_stops(void);                 // he puts down his foot, turns to us and is there
void walk_instead(float x, float deep);          // from where he puts it down he goes there
int walk_next(void);
int walk_after(void);
const Key* walk_key(int where, float cells);     // for who moves him himself: so far on that way, in eighths of a turn from towards us over the right
void walk_shift(float by);

void player_run(float t);              // up to t: drawings, acts, places
void player_tick(float t);             // what follows him about: camera, words
int player_settled(void);              // he has been where he is for a while
int player_stands(void);               // the drawing every animation begins and ends with
float stays_for(const Act* a);         // ms of his loop
void player_turns_not(int place);
int player_turning(int place);         // the land will turn into it soon
void player_younger(float by);         // see clock_back
// Out to sea and ashore again (world_voyage.c)
void voyage_reset(void);
void voyage_over(void);                // he is somewhere else
void voyage_left(void);                // and here he goes there himself
void voyage_younger(float by);
void voyage_shift(float by);
int voyage_in(int act);                // he goes there by his boat, and sets out for it
int voyage_ends(int enough, float t);  // his sailing, at the end of this round
int voyage_goes_on(void);              // to which act, -1: he decides
int voyage_boards(void);               // his way ends at his boat
int voyage_turns_back(void);           // he is needed, in his boat: with which key he goes on, -1: with the next
int voyage_done(void);                 // ashore, at the end of this drawing
int voyage_sails(void);
float voyage_stretch(void);
int voyage_back(void);
int voyage_waits(void);
float voyage_on_land(float x);
int voyage_sails_on(void);             // from ACT_HAIL
float voyage_stands(void);             // so far over the row his drawing stands on, in his boat
void voyage_tick(float t, float dt);
float voyage_leads(float* speed);
float voyage_lift(void);
float voyage_floats(void);             // how much of his boat is still there in a change
void voyage_boat(int sea_base);        // it is one of the things of the sea: x + sea_base is x there
void voyage_resumes(float x);          // the world is back, and he was moved to there
const Key* voyage_drifts(float ms);    // he answers from his boat, which falls behind: what he does so much later
int voyage_stows(uint8_t* frames);     // so many drawings of ANIM_ABOARD to put away what he has in his hand
float voyage_hops(float x);            // so far it is onto the quay
// Into a house and out again (world_door.c)
void door_reset(void);
void door_tick(float dt);
int door_in(int act);                  // what he does next is behind a door, and he sets out for it (world_walk.c)
int door_leads_out(void);              // he is where a door leads out of,
int door_out(int next);                // and sets out for that
void door_turns_back(void);
int door_lets_go(void);                // on his way there he may do something else
void door_walked(void);                // his walk is over
int door_hides(void);                  // nothing but the front is to be seen
int door_leads(void);                  // where to
// A change (world_change.h) may come while he is on his way in or out. x: where he is.
void player_goes_on(float x);          // the world is back, and he is behind his lane there: he walks out to it, by the door
int player_goes_aboard(void);          // if he was about to, or is again. 0: he wasn't
float door_runs_out(float x);          // he is taken along, and has to get this much nearer to his lane before he can turn aside: out of the house
void door_stops(void);                 // he goes no further, and turns to us
void door_waits(float x);              // he stays as deep in as he is, and the camera comes up to him
void door_goes_on(float x);            // the world is back: he walks out to his lane
#define HOUSE_AT 72                    // the front of a house one goes into, and where he stands in the room behind it: cells behind his lane
#define ROOM_AT 176                    // a multiple of 16, or the blocks of the two would not lie on each other
extern struct Doorway { int on; float z, x, left, right, foot, top, roof; } way_in;        // the doorway in this picture, z from the camera, x of its middle; on: there is a room behind it. roof: of the house over it
extern struct Covered { float z, left, right; } house_covers;    // from the camera so far is a house, 0: none, and between these x nothing low is seen through it: neither block nor prop there is worked out
#define COVERED_H 28                    // cells above the ground: as high as that is low
void door_prepare(void);
int door_for_the_night(int out);        // see there
void door_out_again(void);
void door_by_day(void);                 // from here on it is an ordinary way in or out again
// Goodnight (world_night.c)
enum { NIGHT_NONE, NIGHT_LOOKS, NIGHT_GOES_IN, NIGHT_INSIDE, NIGHT_COMES_OUT, NIGHT_MORNING };
extern struct Night {
    int stage;
    float near_u, in_s, lights_out, dark;                  // the camera; how long he has been in; his windows but one, and that one
} night;
int night_due(float t);                 // it is late, and nobody has worked for long
void player_was_home(float t);
int night_soon(float t);                // or nearly
int night_here(float t);                // and he is at his door
int night_sleeps(float t);
int night_next(float t);
void night_over(void);
void night_tick(float dt);
float night_window(int the_one, float u);
float night_town(void);                 // so much light is left in the town, 0 to 1
void night_reset(void);
struct House;
const uint8_t* door_hole(const struct House* h);       // where that house has none of its wall now (Prop.hole), 0: its door is shut
float door_grows(void);                // how many times as large as from his lane the front of the house he goes into is by now, 1 anywhere else
float door_ducks(float z);             // so much lower the camera is, z cells before the doorway or behind it, below 0
void door_dark(void);                  // behind everything in it
int town_front(const struct House* h, uint8_t hole[4]);          // that house as it stands there now, and where its door is in the drawing (world_ages.c)
void player_shift(float by);           // the world's x starts again further on
extern int player_held;                // he does nothing new, and the place stays the place
void player_home(float lap);           // he is at home there, whatever he did before
void player_place(float x);            // he is here, in the middle of his walk
const Key* loop_key_far(int act, float cells);     // of an act's loop: when his feet have carried him so far
const Key* loop_key_after(int act, float ms);
// Of the leap he answers with (call_way_back long): there he is off the ground,
// and there he is down again.
#define LEAPS .15f
#define LANDS .72f
float call_way_back(void);             // ms until he sets out for home, from the end of the call
static inline int calling(void) { return player.act == ACT_CALL || player.act == ACT_CALL_LEFT || player.act == ACT_CALL_HERE || player.act == ACT_HAIL; }
static inline float key_ms(const Key* k) { return k->ms16 * .0625f; }
static inline float key_advance(const Key* k) { return k->advance * (1 / 256.0f); }

extern int call_pending, cheer_pending;
extern float hurry;                    // he hurries when called: how fast the world's clock runs
extern struct Ride { float afloat, ashore, up, down; } ride;   // when he last put to sea and landed, went up and came down
extern struct Follow {
    float cam_x, cam_speed;
    float cam_z, cam_z_speed;
    float turn;                        // see Picture
    float to;                          // and there it was to be at the last tick (follow_into)
} follow;

// A place he is in. A new one rolls out over the old one from where he
// stands, so there can be a few at a time, the oldest first.
typedef struct {
    int place;
    float t0, x;                       // when its wave began and where he was
    float from_x, from_z;              // where it began: at his feet, or at what he goes in through and comes out of. z from the camera
    float speed, dur;                  // of the wave, in cells a second, and how long a block takes to change, in s
    float arrival;                     // the same x in the place's own
    int32_t base;                      // world x + base = x in this place
    int z;                             // and its lane is so far behind his
    uint8_t door;                      // it is a room behind a door
    int32_t gate, gate_out;        // where its corner is, in its own cells (Address): the one he comes in at, and the one he goes out at, NO_GATE: nobody knows yet
    uint8_t by_gate;                 // he came in at the one that stands on his lap
    uint8_t spreads;                   // it and the place before are both of his town (Place.town)
} Stage;
#define NO_GATE INT32_MIN
#define MAX_STAGES 4
extern Stage stages[MAX_STAGES];
extern int stage_count;
// Another place beside his, from a line on that was out of the picture when it was put there (world_beside.c).
#define NEIGHBOUR (MAX_STAGES - 1)        // that one of the stages
typedef float Edge(float z);           // so far to the right of where it crosses his lane the line is, z behind that
extern struct Beside {
    int on, right, seen;               // right: it lies to the right of the line; seen: some of it is in the picture
    float at;                          // where the line crosses his lane, the world's x
    Edge* edge;                        // 0: it is straight
} beside;
int beside_in_picture(float at, Edge* edge, int right);          // is there anything to be seen of what lies on that side of the line?
int beside_put(int place, float at, int its, Edge* edge);        // its: the same x in its own cells. Both a multiple of 4. 0: one would see it come
void beside_reset(void);
void beside_shift(float by);
void beside_tick(float t);
static inline float beside_line(float z) { return beside.at + (beside.edge ? beside.edge(z) : 0); }
static inline int stage_there(int stage) { return stage < stage_count || (stage == NEIGHBOUR && beside.on); }
// Nothing of a place is on the other side of the line. x: the world's, z: behind his lane.
static inline int over_the_line(int stage, float x, float z) { return beside.on && stage_count == 1 && (stage == NEIGHBOUR) != ((x >= beside_line(z)) == beside.right); }
extern float place_age[N_PLACES];      // seconds since each place was new, 99 if it isn't there
extern float home_x;                   // where at home he left from
static inline const Stage* stage_top(void) { return &stages[stage_count - 1]; }
static inline const Stage* stage_of(int place) {       // the newest one of it, 0: it isn't there
    for (int i = stage_count - 1; i >= 0; i--) if (stages[i].place == place) return &stages[i];
    return beside.on && stages[NEIGHBOUR].place == place ? &stages[NEIGHBOUR] : 0;
}
float lap_x(float x);                  // his x at home, or where he left it

// How a place leaves, whichever it is and wherever he goes. There is this one
// rule, and nobody has one of his own:
//  - What stands there goes down first, in its own light and under its own sky,
//    the furthest first: what still stands hides what goes, and nothing of it is
//    left up behind the place that comes. All of it is down after LEFT.
//  - Then the sky turns into the other one's, if that is another at all
//    (stage_over).
//  - The ground turns into the other one's from his feet outwards, and what
//    stands there comes up with it (Stage.speed, block() in world_blocks.c).
//    Where there is none (Place.open) it falls away, the furthest first as well.
// Between two places of his town (Place.town) there is nothing to hide: the sky
// and what is on the horizon are the same. There what stands goes only when the
// ground gets to it, and one place spreads through the other.
#define GOES .26f                      // seconds each thing takes,
#define GOES_LATER .14f                // and so much later than the furthest go those at his side
#define LEFT (GOES + GOES_LATER)
// How much of what stood there still does, so many seconds after the next place has begun to come, at z from the camera.
static inline float leaves_standing(float s, float z) { return 1 - ease((s - GOES_LATER * clampf((FAR_Z - z) * (1 / (FAR_Z - LANE_Z)), 0, 1)) * (1 / GOES)); }
// The same for what stands on this stage at x, z of the world: 1 as long as it is the last one.
static inline float stage_standing(int stage, float x, float z) {
    if (stage + 1 >= stage_count || stages[stage + 1].door) return 1;
    const Stage* next = &stages[stage + 1];
    const float s = (pic.ms - next->t0) * .001f;
    if (!next->spreads) return leaves_standing(s, z);
    if (s >= next->dur + .15f + 700 / next->speed) return 0;
    const float dx = x - next->from_x, dz = z - next->from_z;
    return 1 - ease((s - sqrtf(dx * dx + dz * dz) / next->speed) * (1 / GOES));
}
// Under whose sky he is.
static inline const Stage* stage_over(float t) {
    int i = stage_count - 1;
    while (i > 0 && (stages[i].door || t < stages[i].t0 + LEFT * 1000)) i--;
    return &stages[i];
}
float change_comes(float x, float z);  // and how far with the land in a change (change_risen)
#define LASTS 150
float change_lasts(float x, float z);  // from that many cells of land around it on it is all there
float change_grown(float x, float z);  // and that with what is tall: it goes before the land does (change_stands)
float stage_grown(int stage, float x, float z);        // how far that has come up which stands on it there, 0 to 1 and a little beyond (world_props.c). x, z: the world's

// What shakes the ground.
#define MAX_PRESSES 6
extern struct Press { float t0, x; } presses[MAX_PRESSES];                 // a ball, a foot
extern struct Thud { float t0, x, z; } thuds[2];       // he has landed: the ground gives by a cell, and the grass nods
extern struct Splash { float t0, x; } splashes[2];
extern struct Beat {
    float t0, t1;                      // the current one
    int count;
    int pattern;                       // of the dance floor, for this picture
    float cross, pulse;
} beat;

// ---- Home: a walk of HOME_LAP cells, then he is back at his door. It is
// always the same place, wherever he comes back from.

#define HOME_LAP 1760
#define ZONE_W 220
enum { ZONE_COTTAGE, ZONE_MEADOW, ZONE_HILLS, ZONE_ORCHARD, ZONE_POND, ZONE_CAMP, ZONE_FIELDS, ZONE_WOOD, N_ZONES };
#define DOOR_X   (ZONE_COTTAGE * ZONE_W + 110)
#define DOOR_AT  (DOOR_X + 2)           // the middle of his door: a multiple of 4, as the room behind it has it
#define GREETS_X   (DOOR_X + 29)         // here he stops and waves: his door to the left, the sign to the right
#define PUDDLE_X (ZONE_HILLS * ZONE_W + 120)
#define ICE_X    (PUDDLE_X + 15)         // and in winter more of his path is under it: it has run on along it and is frozen
#define ICE_HALF 32
#define BRIDGE_X (ZONE_POND * ZONE_W + 110)
#define FIRE_X   (ZONE_CAMP * ZONE_W + 128)
#define CLUB_AT  (FIRE_X - 68)         // the middle of the builders' door, a multiple of 4 too
#define MILL_X   (ZONE_FIELDS * ZONE_W + 150)
#define SNAIL_X  (ZONE_WOOD * ZONE_W + 124)
#define TUNE_X   (ZONE_ORCHARD * ZONE_W + 112)     // he plays the trumpet here
#define REST_X   (ZONE_ORCHARD * ZONE_W - 5)       // there is a bench here,
#define MONUMENT_X (REST_X + 39)       // beside the monument to Opus 4.5
#define PARROT_X (ZONE_WOOD * ZONE_W + 2)          // the monument to GPT-3, where the wood begins: midway between two lamps, clear of the racks before it and the track after it, and far from the stone
#define MONUMENT_Z 16
#define GOAL_X   (ZONE_MEADOW * ZONE_W + 50)      // on the green: two hats, and in the end an arch of light
#define GOAL_Z   38
#define KICK_X   (GOAL_X - 34)            // here he plays, and here the pitch lies round it
#define BOARD_X  (ZONE_MEADOW * ZONE_W + 210)     // the billboard for Opus 5.6, behind the far lane. No lamp is before its name while one can read it
#define BOARD_Z  98
#define HOOP_X   (FIRE_X + 64)            // beside the yard: here he plays, and the court begins behind a lamp
#define RACKS_X  (ZONE_FIELDS * ZONE_W + 144)      // by the mill: here he sits down, and the first racks stand in the field beside him
#define TRACK_X  (SNAIL_X - 48)           // on the lane through the wood: a stretch of it is the start, and here he gets in
#define STOPS_X  (DOOR_X - 60)         // and here he meets the bug
// A lantern every 110 cells behind his path. Before the pond it stands further
// left, out of the way of the ducks (world_scenes.c).
#define LANTERN_STEP 110
// One every so many cells, but not before the garden, his door, the pitch, the bridge and the builders' door.
static inline float lantern_x(int i) {
    const int n = wrap_int(i, HOME_LAP / LANTERN_STEP);
    return i * LANTERN_STEP + (n == 0 || n == 10 ? 27 : n == 1 ? 86 : n == 2 ? 83 : n == 8 ? -10 : 57);
}
// The short way round from one x of the lap to another.
static inline float lap_delta(float d) { return d - (float)HOME_LAP * floor_int(d / HOME_LAP + .5f); }
// An x of the lap, on the round that is nearest to the middle of the picture.
static inline float on_this_lap(float x, float middle) { return x + HOME_LAP * floor_int((middle - x) / HOME_LAP + .5f); }
// Below 1: in the pond.
static inline float pond(float x, float z) {
    const float a = lap_delta(x - BRIDGE_X - 6) / 66, b = (z - 46) / 34, bb = b * b;
    return a * a + (b < 0 ? bb * bb : bb);
}
// How high the path is: there is one wooden bridge.
static inline float path_h(float x) {
    const float a = fabsf(lap_delta(x - BRIDGE_X));
    return a < 18 ? 3 : a < 42 ? 3 - (a - 18) * .125f : 0;
}
// The port he puts to sea from, and the one he comes ashore at (world_port.c): his path ends at a quay, and from its edge on there is the sea.
#define QUAY_H 3                       // over the path, and so high over the water
#define PORT_REACHES 70                // cells from the water: so far his land is another one, and nothing grows
// The race track, which he walks to (world_track.c).
#define TRACK_REACHES 72               // cells from where it lies beside his home: so far it is his land still
extern struct Track {
    int on, ends;                      // ends: it is known where
    int from, to;                      // its two ends, in its own cells
    int home_in, home_out;             // its x + this is that of his lap, at the one and at the other
    int raced;                         // he has driven
    int nearer;                        // and stopped before he wanted to: its end can be nearer
    float go_ms;                       // when he got in
} circuit;
void track_reset(void);
void track_younger(float by);
void track_tick(float t);
int track_in(int act);                 // does he walk there? Then he sets out
int track_walks(void);                 // he is there
int track_waits(void);                 // he is on his way to the start, or was, or has to drive on
int track_back(void);                  // so he sets out for it again. 0: he is there
void track_stops(void);
float track_line(float x, float z);    // cells from the nearer end, x in its own
int track_land(float x, float z, float* lx);       // is it his land there? At this x of his lap
float track_across(float x, float z);  // from the middle of the road, which has a bend at both ends
int track_wide(void);                  // it goes down to the lower edge of the glass, and has no kerb there
int track_stands(float x, float z, float half);    // as it is everywhere along it, for so much to both sides
extern struct Port {
    int on, side;                      // side: 1 the sea is to the right of it, -1 to the left
    float lap;                         // where the edge is, on his lap
    int age;                           // as it was when he came there: AGE_17TH ...
} port;
int port_opens(int side, int lap, int place, float at, int its);         // there, where the world's x is at, and beyond it that place (beside_put). 0: one would see it come
void port_tick(void);
float port_edge(float z);
float port_inland(float x, float z);   // cells from the water, on his lap
float port_h(float x);
int port_off(float x);                 // nobody comes up to the glass from there: which way he has to go first, -1 or 1. 0: from here he can
int port_ahead(float x);               // it is so near before him that he comes up to the glass to the left
int port_light(float* x, float* z);    // where he comes ashore. 0: he isn't about to
void port_props(float cx);
// Under him, so far behind his lane.
static inline float under_him(float x, float deep) { return deep < 8 ? path_h(x) + port_h(x) : 0; }

// ---- The day (world_day.c)

extern struct Day {
    float hour;                        // by the clock, since midnight of the first day, but for these days. Where the sun is: sun_now
    int days;                          // taken off it, ten at a time (day_tick)
    float night;                       // 0 by day, 1 at night
    float sky;                         // how much of the sun, the moon and the stars there is
    float air;                         // and of the glow at the horizon, in the colour of the air
    float high;                        // 1: he is up among the clouds, where the air is brighter
    float tint[3], fog[3];             // the light on the land, and the colour of the air
    float clear;                       // how much of a blue day there is: none at dawn, at dusk and at night
    float blue[3];                     // and the colour of its sky high up
    int busy;                          // 0 he stays at home, 1 a trip now and then, 2 one after the other
    float path_h;                      // of the path under him
} day;
extern struct Butterfly { float x, y; } butterfly;
#define BUTTERFLY_Z 4
extern float robins_ms, bunny_ms;      // when they took fright, NEVER: not yet
extern VgNow told;                     // what the computer says
extern int is_told;                    // it has said something
void day_reset(void);
void day_light(float z, float* rgb);   // on what stands z behind him, away from home
void day_tick(float t, unsigned n);    // n: which tick it is
void day_younger(float by);
static inline float hour_of_day(void) { return day.hour - 24 * floor_int(day.hour / 24); }
float sun_now(void);                   // what time of day it is for the sun, 0 to 24 (world_sun.h)
uint32_t day_epoch(void);              // the date and the time in local seconds, 0: nobody knows

// Lamps, windows and the camp fire, by night.
#define MAX_LAMPS 8
extern struct Lamp { float x, z, inv_r2, power; const float* rgb; } lamps[MAX_LAMPS];
extern int lamp_count;
void day_lamps(float ms);              // which are near, for this picture
extern int winter_lights;              // there are coloured ones as well
void winter_light(float x, float z, float* rgb);       // (world_winter.c)
static inline void lamp_light_white(float x, float z, float* rgb) {        // without those
    for (int k = 0; k < lamp_count; k++) {
        const float dx = x - lamps[k].x, dz = z - lamps[k].z;
        float d = (dx * dx + dz * dz) * lamps[k].inv_r2;
        if (d < 1) {
            d = 1 - d;
            d *= d * lamps[k].power;
            rgb[0] += lamps[k].rgb[0] * d;
            rgb[1] += lamps[k].rgb[1] * d;
            rgb[2] += lamps[k].rgb[2] * d;
        }
    }
}
static inline void lamp_light(float x, float z, float* rgb) {
    lamp_light_white(x, z, rgb);
    if (winter_lights && z > 2 && z < 56) winter_light(x, z, rgb);
}

// ---- Blocks (world_blocks.c)

// What the front of a block looks like. From K_HOUSE on there is something on
// it (world_fronts.c).
// For all but snow the second and the third are plain: it lies thin on a lane, and what was cleared from it lies on its bank.
enum { K_PLAIN, K_LANE, K_BANK, K_WET, K_PUDDLE, K_CLOUD, K_HOUSE, K_TOWER, K_BOARD, K_LED, K_RACK, K_WOOD, K_DECK, K_CURTAIN, K_BRICK, K_PODIUM, N_FRONTS };
_Static_assert(N_FRONTS <= 16, "Block.kind has four bits for it");

// A block as its place describes it.
typedef struct {
    float h;
    float r, g, b;                     // the top
    float side_r, side_g, side_b;      // the front
    float glow;
    uint8_t kind;
    uint8_t full;                      // how tall it is once it has risen, if that isn't h
} Look;
void ground_at(const Stage* s, float x, float z, Look* k);
int hall_ground(const Stage* s, float dx, float z, int iz, Look* k);           // behind the door of a house (world_door.c), 0: that isn't in it
static inline float grain_at(int ix, int iz) { return rand01(ix, iz, 3) - .5f; }

// The same, packed.
typedef struct {
    float h;
    uint16_t side;                     // RGB565, bytes not swapped
    uint8_t r, g, b, glow;
    uint8_t kind;                      // in the upper 4 bits which stage it belongs to
    uint8_t full;
} Block;
static inline int block_kind(const Block* b) { return b->kind & 15; }
static inline float side_r(const Block* b) { return (b->side >> 11) * 8.2f; }
static inline float side_g(const Block* b) { return ((b->side >> 5) & 63) * 4.05f; }
static inline float side_b(const Block* b) { return (b->side & 31) * 8.2f; }

typedef struct { uint32_t check; Block block; } Remembered;     // check: whose block it is and what is in it, as one number
#define MAX_BLOCKS 2300
#define MAX_REMEMBERED 2048
#define MAX_ROW_BLOCKS 56
extern Block* block_pool;
extern Remembered* remembered;

typedef struct {
    float near_z, far_z;               // from the camera
    int16_t size;                      // of its blocks
    uint8_t count;                     // blocks, first * size is the left end
    uint8_t hidden, hidden_to;         // these of them are behind a house,
    uint8_t inside, inside_to;         // but not these, which one sees through its door
    uint8_t grows, grows_to;           // and these are being built on: what is remembered of them no longer fits
    uint8_t learns;                    // what is hidden is worked out all the same this time, and remembered
    uint8_t moves;                     // a bit for each stage: this row of its ground moves by itself (Place.moves), so nothing of it is remembered
    int16_t flood[MAX_STAGES][3];      // the light there on each stage that has floodlights, of 256
    float stands[MAX_STAGES];          // stage_standing() of each stage here, while there is more than one and the next doesn't spread
    int first;
    int line;                          // the first of its blocks to the right of the line, while there is a place beside his
    int z;
    const uint16_t* pages;             // where in remembered each PAGE of its blocks is, the first of them is number first_page of the row
    int first_page;
} Row;
#define PAGE 4                         // blocks
#define NO_PAGE 0xffff
typedef struct { int first; int16_t z; uint8_t size, count; uint16_t at[MAX_ROW_BLOCKS / PAGE + 2]; } PagedRow;
extern PagedRow* paged_rows;           // of this picture and of the one before, 2 * MAX_ROWS
void blocks_moved(int z);              // the same ground is counted from there from now on
#define MAX_ROWS 72                    // near to far
extern Row* rows;
extern int row_count;
extern float ground_begins;            // so far from the camera is its edge: of the first row one sees only what is behind that
extern Block** row_blocks;             // MAX_ROWS
void blocks_layout(void);              // which rows and blocks this picture needs
void blocks_events(void);              // and what is going on in it
float ground_nod(float x, float z);    // how far what grows there leans from a landing, in cells at its top
void blocks_share_reset(int from, int to);     // last: from here on the cores may take these rows

// ---- What there is to know of a place: one row for each (world_places.c).
// x, z: in its own cells, ix, iz: the same in blocks; cx: the middle of the
// picture; t: seconds since he got there.
typedef void Ground(const Stage* s, float x, float z, int ix, int iz, Look* k);
typedef void Props(const Stage* s, float cx, float t);
typedef void Light(const Stage* s, float x, float z, float* rgb);
// What there is over it. OUTDOORS: the sky of the hour with its sun, its moon and
// its stars. HALL:
// a large dark room, with a faint light of its own at the far end, always the same
// (r, g, b). ROOM: dark up there, and the panel rests.
enum { ROOM, OUTDOORS, HALL };
typedef struct { uint8_t kind, r, g, b; } Over;
typedef struct {
    Ground* ground;                    // how high it is there, and what colour
    Props* props;                      // what stands there. 0: nothing
    int16_t moves[2];                  // the ground moves by itself from this z to that: the rest is remembered from picture to picture
    struct { uint8_t half, back; } walls;  // of a room: so far from where he arrived to either side, and this z. Behind them is only the dark. back 0: none
    uint8_t tree;                      // his tree and the far town of the age stand on its horizon, so many percent of them over it
    uint8_t flood;                     // by night its floodlights reach this far back. 0: none
    uint8_t snows;                     // snow falls there as at home, and lies (snow_there): nothing of its ground may glow
    uint8_t open;                      // there is no ground at all, only the land far below (world_clouds.c)
    uint8_t wide;                      // every visit is to another stretch of it
    uint8_t town;                      // it is a part of his town, under the open sky (above stage_over)
    Over over;
    uint8_t by_the_hour;               // what stands there has the light of the hour (day_light); its ground asks for that itself. His home has more: lamps
    float light[3];                    // on whoever comes there, without its lamps; 1 is noon. None: that of the hour, as at home
    const struct Inside* inside;       // it is a room behind a door (world_room.h)
    Light* lit;                        // its light, if that is another one from spot to spot and from hour to hour: on its ground, on what stands there and on him
} Place;
extern const Place PLACES[N_PLACES];

// ---- Where on his lap his houses are, and what he goes to (world_map.c). A house has a
// door, and behind it are one or more places. Everything is from the middle of the
// door, or from where he sets out: x along the lap, z back from his lane.

typedef struct { int8_t left, right, near, back; } Box;
static inline int in_box(const Box* b, float x, float z) { return z > b->near && z < b->back && x > b->left && x < b->right; }
enum { HIS_HOUSE, THEIR_HOUSE, N_HOUSES };        // these numbers are dice as well: a new one goes to the end
typedef struct House {
    int16_t x;                         // the middle of its door: a multiple of 4, as the room behind it has it
    uint8_t since;                     // from this age on it has a door he goes in by, and its ground is cleared
    float from, to;                    // the part of every century in which the next one goes up (town_site)
    uint8_t front, leaf;               // its drawings (TOWN_...): the front, and the door in it
    Box flat, bare[3];                 // so far round it the ground is flat, and nothing grows
    uint8_t path[3], paved;            // the path up to it: its colour, and whether it is laid in stones
    struct { uint8_t kind, wall[3], boards[3], runner[3], bar[3]; } hall;          // behind the door
} House;
extern const House HOUSES[N_HOUSES];
#define N_ADDRESSES 11
typedef struct {
    uint8_t act, place;                // what he does there, and the place that is then. PLACE_HOME: it stays his lap
    uint8_t busy;                      // when that much is going on (day.busy) he goes there by himself,
    uint8_t from, to;                  // and in these ages. Its corner is built with the first of them
    uint8_t built;                     // its corner comes with this age, 0: with the first of them
    uint8_t on_lap;                    // its corner is all of it: he plays there on his lap, and nothing rises (world_arenas.c)
    uint8_t walks;                     // he walks there (world_track.c): its corner isn't on his lap
    uint8_t put_by;                    // 1: kept for later. He never goes there, and it has no corner on his lap
    int16_t x;                         // where he sets out, when he comes by
    int16_t in_x, in_z;                // and where he goes in. in_x is of the lap, too
    const House* house;                // the one it is in, 0: he goes in under the open sky
    Box laid;                          // its corner (below): so much of its ground,
    struct { int16_t id; int8_t x, z; } things[2];         // and what stands on it, id 0: none
} Address;
extern const Address ADDRESSES[N_ADDRESSES];      // in the order they came: the number of each is dice as well
int trip_in(int act, int age);         // does he go there by himself in that age?
int goes_there(const Address* a, int age);
int indoors(void);                     // there is a room round him, with a door
int act_place(int act);                // where he does that, in the age the town has now
int address_place(const Address* a);
const Address* room_of(int place);     // the one behind a door that is this place, 0: it has none
const Address* room_for(int act);      // or the one where he does that
int house_site(const House* h, float* p);         // town_site() for it
int house_done(const House* h);        // nobody is building there
int house_opens(const House* h);       // and he can go in
float house_room(const House* h);      // how far its ground is cleared, 0 to 1
float houses_clear(float lx, float z); // how far what grows there has given way to one, 1: nothing grows there

// ---- A corner of a place that stands on his lap, from some age on: a bit of its
// ground and a thing or two. He goes in there, the place spreads out of it, and
// where he goes out again there is the same corner: neither the ground nor the
// things of it move then, they only get the other light. The place draws them
// just as they are here (from_gate), so nothing of it is there twice.
// It is part of that place's address: Address.laid, and Address.things.
#define GATES_BACK 76                  // none is laid further back than this, or across the seam of the lap
static inline int has_corner(const Address* a) { return a->laid.right > a->laid.left && !a->put_by; }
const Address* gate_of(int place);     // 0: it has none
void arenas_reset(void);
void arenas_tick(float t);
int arena_full(const Address* a);      // its stand on his lap is: he plays there next
int arena_waits(const Address* a);     // and hasn't seen him yet
int trip_awaits(int i, float t);       // he will do that when he comes by there
float gate_comes(const Address* c);    // how much of it has been built on his lap, 0 to 1
int gate_there(const Address* c);      // it stands there, nobody is at work on it, and it looks as in its place
int gate_laid(const Address* c, float x, float z);     // is this block of its ground? x from the corner
const Address* same_gate(const Stage* a, const Stage* b, float* x);          // both have it, in the same spot: at x of the world. a is before b
int gate_at_home(float lx, float z, Look* k);            // the ground of one, if there is any
int gate_snow(float lx, float z);      // when it turns white there, as in its place: snow_there(). -1: it isn't one
float gate_clears(float lx, float z);  // how far what grew there has given way to one, 1: nothing grows there
int gate_grows(float cx, float* from, float* to, int* near, int* back);        // where the ground of one is being laid just now, near cx: x on this lap, z from the lane
// x from the nearest corner of this stage: whatever repeats itself close by counts from there.
static inline float from_gate(const Stage* s, float x) { return x - (s->gate_out != NO_GATE && fabsf(x - s->gate_out) < 72 ? s->gate_out : s->gate); }

static inline int behind_walls(const Stage* s, float x, float z) {     // x, z: in its own cells
    const Place* p = &PLACES[s->place];
    return p->walls.back && (z >= p->walls.back || fabsf(x - s->arrival) >= p->walls.half);
}
#define EVERYWHERE {-1000, 1000}
void port_ground(float x, float z, int ix, int iz, Look* k);           // over what is there else (world_port.c)
Ground none_ground, home_ground, race_ground, sea_ground, clouds_ground, court_ground, club_ground, city_ground, pitch_ground, servers_ground, room_ground;
Props servers_props, home_props, race_props, sea_props, clouds_props, club_props, city_props, office_props, room_props;
Light room_light;
void club_arrive(void);
void club_tick(void);                  // when he stops dancing the others go. After player_tick
void club_younger(float by);           // see clock_back
// The builders' office, and the case in it (world_office.c)
void office_reset(void);
void office_arrive(void);              // the bug there: where it is when he comes,
void office_tick(float t);             // and where it runs, after player_tick
enum { NO_CASE, A_CASE, SOLVED };      // but for NO_CASE all of them are in there, and nobody before the house
int player_dropped(void);              // what he was called away from in a room and goes back to, -1: nothing
int office_case(void);
float office_in(void);                 // so much of the tape is across the door
void office_street(int due);
// Every room behind a door that has a row of its own for every age (world_room.c)
void room_prepare(void);               // before anybody asks for its light in this picture
void room_on_wall(int row);            // what hangs there, after this row of blocks
// His own (world_his_room.c)
void room_reset(void);
void room_street(int due);
int cat_in(void);                      // his cat is in the room, and not in the window outside
void room_arrive(void);                // how untidy it is this time
int room_first(int act);               // he is in, and this is what he came for: what he does first,
int abacus_lets_go(void);
int abacus_in_hand(void);
int abacus_stows(int from, int i);
void abacus_nods_off(void);            // he begins it (ACT_DOZES),
int abacus_sleeps(float t);            // and in his sleep: the key that comes next
const Holds* abacus_with_him(void);
float abacus_leads(float* speed);
int room_over(void);
int room_next(void);                   // and next. -1: that was all
void room_again(void);                 // he was called away from this one: it is the next again,
int room_goes_on(void);                // and he goes on with it, or begins if he had only just come in
int room_middle(int next);             // off again: he is on his way to its middle, and what he does after that
typedef struct { float u0, v0, u1, v1, r, g, b, light; } RoomPanel;            // on the front of a block: u of its width, v cells up
#define ROOM_PANELS 16
#define ROOM_WALL_H 43                 // as high at least: a heap never is
int room_panels(const Block* b, int i, RoomPanel* to);         // of block i of a row: how many
#define K_ROOM K_HOUSE                 // what a house is there: a wall, or a heap

// ---- The sea, and his ship in it (world_sea.c)

int sea_arrival(int visit);            // his x out there as he puts to sea
void sea_prepare(void);                // where the ship is in this picture, before any block is asked for
#define HULL_REACH 46                  // to either side of him no block further away
void sea_hold(Block* b, float x, float z, int other);  // the block carries the ship; other: it isn't the sea's, or not yet
int sea_colour(void);                  // of the water under its line, RGB565
void sea_at_hull(int k);               // the crests that break along it and the spray, in front of him; k: the row there
void sea_reset(void);
void sea_tick(float t);                // after player_tick
void sea_younger(float by);
void sea_shift(float by);

// ---- High up (world_clouds.c)

#define CLOUDS_H (-17.0f)              // where they are widest; a block of one is Look.full tall
#define CLOUDS_SHADE (CLOUDS_H - 3)    // below that they are in the shade
void clouds_land(void);                                // before everything else that is drawn

// ---- Flat shapes, far to near (world_shapes.h, world_shapes.c)

enum { SHAPE_FILL, SHAPE_SHADE, SHAPE_CLAWD, SHAPE_WORDS, SHAPE_ORB, SHAPE_FLOOR, SHAPE_TREE,
    SHAPE_SKY, SHAPE_SMOKE,            // and up to 32 more: so much of what is behind it it covers, of 32
    SHAPE_VEIL = SHAPE_SMOKE + 33 };   // half of it, and that in half the time: two pixels at once
typedef struct {
    _Alignas(4) int16_t y0;            // so that it is copied as four words
    int16_t y1;
    int16_t xl, xr;                    // left and right edge at row y0, in 1/32 px
    int16_t dl, dr;                    // and how much they move per row, in 1/128 px
    uint16_t c;                        // colour; SHAPE_SHADE: how dark, of 32, 0 = 18; SHAPE_ORB, SHAPE_CLAWD: which, and he may have edges too: xl, xr in px, both 0: none
    uint8_t kind;
} Shape;
// Both cores draw them up at once: one what is far, from the front of shapes,
// the other what is near, from its back.
#define MAX_SHAPES 9000
extern Shape* shapes;
// Every strip of the panel (vg_strips) has two lists of what it has to paint,
// far and near: the numbers of its shapes, in the order they were drawn up.
// A list takes its room in bundles from one store, again one core from the
// front and the other from the back: 31 numbers, and the last place says at
// which place it goes on. A bundle is a line of the cache. When the store is
// full shapes are left out, so tools/voxel/matrix.py watches how full it gets.
#define BUNDLE 32
#define MAX_BUNDLES 900
#define MAX_STRIPS 100                 // any row after that is in the last one
extern uint16_t* shape_numbers;        // the store
typedef struct { uint16_t first, next; } ShapeList;    // the places of its first number and after its last. The same: it is empty
extern ShapeList (*strip_shapes)[MAX_STRIPS];          // [0] far, [1] near; in fast memory
extern uint8_t* strip_of_row;          // VG_MAX_H + 1
extern int strip_lines;                // how high they are
extern int shape_count[2], bundle_count[2];            // of each core
void shapes_reset(void);               // none yet
#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
#define THIS_CORE xPortGetCoreID()
#else
extern _Thread_local int this_core;    // the laptop has one core that plays both; in threads.c two do
#define THIS_CORE this_core
#endif

// ---- What stands in the world (world_props.c, world_places.c, world_fronts.c)

// A drawing, of the props that were always there or of the town's (TOWN_PROP).
typedef struct {
    const uint8_t *bytes, *inks;       // how it is kept: tools/voxel/rows.py
    const uint16_t* rows;
    const uint8_t (*rgb)[3];
    const uint8_t* glow;
    int w, h, runs;
} Art;
static inline Art art_of_town(const TownArt* a) { return (Art){TOWN_BYTES, TOWN_INKS + a->inks, TOWN_ROWS + a->row0, TOWN_RGB + a->color0, TOWN_GLOW + a->color0, a->w, a->h, a->runs}; }
static inline Art art_of(int id) {
    if (id >= TOWN_PROP) {
        const TownArt* a = &TOWN_ART[id - TOWN_PROP];
        return art_of_town(a);
    }
    const PropArt* a = &PROPS[id];
    return (Art){PROP_BYTES, PROP_INKS + a->inks, PROP_ROWS + a->row0, PROP_RGB, PROP_GLOW, a->w, a->h, a->runs};
}
// Reading it: for (Reading q = reading(&art); next_run(&q);) with q.run, row by row
// and from the left. next_top gives what is open to the sky instead. Not both.
typedef struct {
    Run run;
    const Art* a;
    const uint8_t *at, *up;            // what is left of this row, and of the one above it
    int16_t row, x, left, from, end, up_left, up_end;
    uint8_t up_gap, tops;
} Reading;
static inline Reading reading(const Art* a) { return (Reading){.a = a, .row = -1}; }
int next_run(Reading* q);
int next_top(Reading* q);

#define GUEST 1000                     // prop ids from here on: another Clawd, guests[id - GUEST]
typedef struct {
    float z, x, h;                     // from the camera; the ground is h 0
    float grown;                       // 0 still under the ground, 1 all there
    float light, scale;
    float tint[3];
    int id;
    float bare;                        // a tree: how much of its leaves is gone (world_winter.c)
    float built;                       // so much of it is there, from below: 0 to 1
    int mirrored;
    uint8_t ghost;                     // made of light: one sees the world through it
    int16_t dark, on;                  // its lights are out; it stands on something so high
    const uint8_t* lit;                // but not in this window: x, y, x, y of its drawing. 0: in all
    float worn;                        // moss on what is open to the sky, 0 to 1
    float air;                         // so much more of it before this than there is so far away, 0 to 1
    uint8_t through;                   // IN_DOOR: it is seen through a door (way_in), and nothing of it beside that. Behind that house: only what is on that side of its door
    const uint8_t* hole;               // nothing is there: from and to a column, from and to a row. An open door (world_door.c), or 0
} Prop;
enum { ANYWHERE, IN_DOOR, LEFT_OF_DOOR, RIGHT_OF_DOOR, OVER_DOOR };
#define MAX_PROPS 160
extern Prop* props;                    // far to near
extern int prop_count;
extern int prop_stage;                 // the stage the next ones are put on
extern float prop_dye[3];              // and their colour is multiplied by this: whoever sets it sets it back to 1
enum { FLOATS = 1, FLOATS_LAST };      // on the water: and with him in it (change_lasts)
extern int prop_floats;                // the land may come and go under it: FLOATS
extern float prop_built;               // only so much of them has been built, from below: the same
extern float prop_worn;                // the same
extern float prop_air;                 // the same
extern int prop_lamplit;               // they carry light of their own: at night they are no darker than by it. The same, back to 0
extern int prop_dark;
extern int prop_light;                 // they are made of light: the same, back to 0
extern const uint8_t* prop_lit;        // the same, back to 0
extern const uint8_t* prop_hole;       // the same, back to 0
extern int prop_mirrored;              // they look the other way: the same, back to 0
#define MAX_GUESTS 8
// x and z in the place's own cells.
extern struct On { int high; float x, z; } prop_on;       // what comes stands on something so high, there, and comes up with it. Back to 0
extern const Stage* prop_stood;        // it stood there on this stage already: it only gets the new light. 0: it comes up
void prop_put(int id, float x, float z, float h, float light);
void prop_put_scaled(int id, float x, float z, float h, float light, float scale);
void prop_smoke(float x, float z, float h, float light, float size, float u);          // a puff of smoke, from where it came out (u 0) to where nothing is left of it (1)
void prop_put_grown(int id, float x, float z, float up);       // on the ground, but only so much of it out of it
void door_leaf(const Prop* p);
void prop_put_part(int id, float x, float z, float h, float scale, float up);          // the same at any height and size
void prop_draw(const Prop* p);
// It comes round again every so many cells: its x that is nearest to cx.
static inline float around(float x, float cx, float every) {
    const float u = (x - cx) / every + .5f;
    return cx + (u - floor_int(u) - .5f) * every;
}
int prop_cost(const Prop* p);                 // about how many shapes it takes
void places_props(void);               // everything there is in this picture
void flood_light(int place, float z, float* rgb);         // that of a place with floodlights, z behind him
void place_light(int place, float* rgb);       // on whoever comes there, without its lamps; 1 is noon
void front_draw(const Block* b, int i, int size, float x, float zoom, float top, float bottom, float light);

// ---- What happens at home now and then (world_scenes.c): the concert, the
// ducks behind him, and the bug

void scenes_reset(void);
void scenes_home(void);                // everybody back to where they live; how often it has been stays
void scenes_tick(float t);             // after player_tick
void scenes_younger(float by);
void town_younger(float by);           // see clock_back
void scenes_act(float t);              // he begins an act, or a part of it
void scenes_landed(float t);           // and has landed
int scenes_bug_waits(void);            // on his path
float scenes_hold(void);               // so long he stays in the loop of his act
int scenes_busy(void);                 // one thing at a time: no trip now
int scenes_full(void);                 // it is a concert, and has a length of its own
int scenes_rests(void);                // he sits down on the bench this time,
float scenes_seat(void);               // and so high up he is, in cells
int scenes_friends(void);              // the rabbit in the wood doesn't run from him
int scenes_word(void);                 // of the spinner, ANY_WORD: none
float scenes_lead(float* speed);       // he walks so many cells ahead of the camera's middle
int scenes_kicks(float x[4], float up[4]);     // blocks of his path that jump, x of the lap
int scenes_clear(float x, float z);    // nothing grows there
void scenes_props(float cx);           // cx: the middle of the picture on the lap

// ---- The robin on the monument (world_robin.c). It comes over to him when he sits on the bench

void robin_reset(void);
void robin_home(void);                 // back on its stone
void robin_tick(float t, float his_x); // his_x: on the lap that is nearest
void robin_put(float lap, float his_x);
int robin_on_him(void);
int robin_comes(void);                 // it is on its stone, and would

// ---- world_runs.c

int runs_memory(int have);             // unpacks his drawings, CLAWD_RUNS. 0: no room

// ---- The great tree in the middle of his garden (world_tree.c)

#ifndef TREE_PIXEL
#define TREE_PIXEL 3                   // of the panel, for one of its own
#endif
// What the garden takes from it, 0 to 1: how old it is, all there at 1, and how
// green it has been these weeks. 1 and 1 without a tree.
extern struct TreeGrown { float age, green; } tree_grown;
int tree_memory(int on);
void tree_reset(void);
void tree_tick(void);
void tree_younger(float by);           // see clock_back
void tree_draw(void);                  // behind the land
void tree_row(int y, uint16_t* line);
int flyers_side(void);                 // what flies over it is to the left of him, -1, or to his right, 1. 0: nothing does

// ---- The six ages of his town (world_ages.c)

// It follows what the app says (world_town.h) step by step.
extern struct Town {
    float age;                         // 0 the 17th century stands, 5 the 22nd does; in between the next one is being built
    float care;                        // 1 somebody works here, 0 nobody has for a long time
    float out;                         // the crew: 0 at home in their yard, 1 at work
    int mends;                         // they put everything in order again
} town;
void town_reset(void);
void town_tick(void);
// The part of every century in which one thing is replaced, from and to: which age's
// stands there, and in *p how far the next one is, 0: not begun.
int town_site(float from, float to, float* p);
void shade_reset(void);
void shade_tick(void);                 // what is behind the lettering (world_paint.c)
void shade_ready(void);
float word_from(void);                  // nearer to us than this the spinner's word stands on the land, behind his lane. -1e9: it doesn't
int town_street(float lx);              // the age of what he walks on and of what grows there. It only changes out of the picture
const uint8_t* town_path(int age, int ix, int iz);        // the colour of his path there, 0: grass. Its last four rows go on down to the lower edge
float town_lamp_on(int i, const float** rgb);  // how bright lamp i is at night, 0: there is none
void town_lamp(int i, float x);
void town_home(float x, float t);      // his house, the sign and who is at work there
void town_yard(float x);               // where the crew lives
void town_one(int thing, int age, int which, float x, float z, float h, int hops, int left);           // one of them: TOWN_CREW_... hops: he does, each in his own time. 0: he stands
#define WELL_X (ZONE_MEADOW * ZONE_W + 112)       // both in the middle between two lamps
#define BEACON_X (ZONE_HILLS * ZONE_W + 112)
#define BEACON_Z 62
int town_since(int age, float x);      // whether it has come that far there: what somebody made arrives with its age
float town_comes(int age, float x, float* left);       // how much of what comes there with that age has been built, 0 to 1, and in *left (0: never mind) how much is left of what it replaces
float town_clears(int age, float x);   // and before that: how far what grows there has given way to it
int town_at_work(float x);             // the head of the road is there
int town_lane(float z);               // what passes behind the fields goes along there
int rest_bench(void);                  // what he sits on at REST_X: a log, and later a bench
void town_goal(float x);               // on the green, and in the first two ages who stands in it
void town_stand(float x, float z);     // that of 1850, and five in it
void town_board(float x, float z, float h);         // the billboard
void town_well(float x);
void town_rail(float x);
void town_beacon(float x);
void town_mill(float x);
void town_props(float cx, float t);    // all that isn't in one place
int town_art(int thing, int age);      // prop id of its first drawing
int town_look(int thing, int age);     // and of the one that is due now
void town_person(int cheers, float x, float z, int seed, int left);      // one of the small ones, where he is on a trip
void town_fan(int up, float x, float z, float h, float scale, int left);
int town_there(void);                  // the age of the places he goes to: what it was when he left
int nobody_sees(float x);                   // what stands there on his lap can be another now: he is at home, and it is far out of the picture
int town_inside(int house);            // and of a house he goes into (HIS_HOUSE), as its front has it
// In the 22nd century the places he goes to are made of light, out of the ground: one sees the
// world through them. What he and the others stand on is solid.
static inline int of_light(int place) { return PLACES[place].town && place != PLACE_HOME && town_there() >= AGE_OF_LIGHT; }
int light_block(const Block* b);         // the same of a block with a front: also of a rack of theirs on his lap
void color_of_light(const uint8_t* c, float light, float* rgb);        // what a thing of light has of its colour
#define K_LIGHT K_TOWER                // what a tower is there: a block of light. full: 1 there is somebody or something, 0 only its edge
int town_is(int id, int thing);        // which age's of that thing it is, -1: something else

// ---- A Clawd with a body (world_body.c)

#define MAX_PIECES_OF_HIM 224          // no drawing has more
typedef struct {
    // To be said, in pixels of the picture:
    int frame, mirrored;               // the drawing, of all there are (ANIM_FRAMES)
    float x, feet, ground;             // his middle, the line his feet are on, and the one his shadow is on
    float q;                           // pixels a cell
    float turn;                        // how far he has turned: -1 his left side shows, 1 his right
    float solid;                       // 1: all of his body, 0: as flat as on the meters
    float light[3], moon;              // what there is of his colours, and of moonlight on his edge
    int sharp;                         // whole pixels only, like the props. He himself goes smoothly from size to size
    int shade;                         // how dark his shadow is, of 32, 0: he has none
    float thick;                       // of a thing: ANIM_THICK. 0: as deep as he is
    const uint16_t* colors;            // CLAWD_565, or his in this theme
    // And what follows from it (body_read):
    int run0, run1;                    // his drawing, in CLAWD_RUNS
    uint8_t part[MAX_PIECES_OF_HIM];   // what each piece of it is
    int side, corner, deep;            // -1 his side is on the left of the glass, 1 on the right, 0 he faces us; the column between it and his front, and its cells
    int trunk_from, trunk_to, belly;   // facing us: from where to where he goes without his arms, and his last row above the legs. trunk_to 0: nobody knows
    float left, top;                   // the corner of the drawing
    float hides[4];                    // nothing behind that of him can be seen: x, y, x, y. For him alone
    float turned;                      // so much of his side is there, up to 1
    float back_x, back_y, limb_x, limb_y;      // from his front to his back, and the same of an arm or a leg
    float shadow_from, shadow_to;
    uint16_t front[N_CLAWD_COLORS], under;     // his colours in this light, and that of what is in the shade of his belly
    int rim;                           // how wide the moonlight is
} Body;
void body_read(Body* b);
void body_hides(Body* b);              // after that
void body_shadow_behind(const Body* b);        // the far half of his shadow, before he is drawn,
void body_draw(const Body* b, int number);     // he, number: 0 is him, from 1 on guests,
void body_shadow_before(const Body* b);        // and the near half
void body_row(const Body* b, int y, uint16_t* line, int left, int right);      // of the picture

// ---- Clawd himself (world_clawd.c)

extern Body *him, *guests;
Body* guest_next(void);
static inline int guest_number(const Body* b) { return (int)(b - guests) + 1; }
void clawd_pose(void);
void clawd_light(float* rgb);          // the light he stands in
void clawd_draw(void);                 // the words behind him, the far half of his shadow, and him
void clawd_shadow_before(void);
int clawd_lowest(int anim, int frame); // the row under his lowest pixel; 37 is the ground
int clawd_airborne(int anim, int frame);
int clawd_top(int anim, int frame, int column);

// ---- Sky (world_sky.c)

void sky_place(void);                  // where the sun and the moon are in this picture: before anybody asks
void sky_hours(float* sun, float* moon, float* lit);           // how far each is up out there, above 0 it is to be seen, 1: all the way; lit: how much of the moon
int sky_side(int moon);                // it, or the sun, is to the left of the middle: -1, or 1
float sky_phase(void);                 // of the moon: 0 new, .5 full
// A path of light on the water, from what shines down to whoever looks.
typedef struct {
    float slope;                       // it lies so many cells to the side for each cell of distance from the camera
    float from;                        // and begins that far from it
    float much, rgb[3];
} Gleam;
int sky_gleams(Gleam* g);              // of the two, after sky_place(): how many there are
void sky_draw(void);
void sky_at(float y, float* rgb);      // the colour of the sky in that row
void sky_sun(float high, float* rgb, float* rim);      // the sun's, 0: low, 1: all the way up. The rim is the outermost of its pixels
int probe_orb(int which, float out[3]);
void sky_orb_row(int y, uint16_t* line, int orb);   // 0 the sun, 1 the moon
void sky_row(int y, uint16_t* line);   // and of the sky behind them, by day
#define SKY_ROWS (VG_MAX_H / 2)
#define SKY_BYTES (SKY_ROWS * 4 * 2)
void sky_open(void* cells);            // so much memory for its pixels, before the cores share anything

// ---- Words (world_words.c)

typedef struct {
    const uint8_t* bits;
    uint8_t w, h, alpha, front;        // front: over everything, else behind Clawd
    int16_t x, y;
    uint16_t c;
    uint8_t text;                      // which of the texts it belongs to (world_words.c)
} Letter;
#define MAX_LETTERS 200
extern Letter* letters;                // of this picture
void words_init(void);
void words_move(int x, int y);         // the background does, and what is in it
void words_prepare(void);
float words_room(float x, float y);    // after that: pixels from there to the box around the nearest text of this picture, whatever it says and wherever it stands. 0: inside
// One text on the glass as the world writes it, from x on, on row y of the
// panel. s empty: it isn't there.
typedef struct { char s[64]; int face; float x; int y; uint32_t c; float alpha; uint8_t lvgl; } Written;       // lvgl: with its letters where LVGL sets them on the meters
enum { WRITTEN_CLOCK, WRITTEN_WORD, N_WRITTEN };
void words_written(Written* to);
void words_keep(const char* word, float star_ms);      // the spinner goes on from this one
void words_reset(void);
void words_younger(float by);          // see clock_back
uint32_t next_char(const char** s);
int glyph_of(int face, uint32_t ch, VgGlyph* g);
// Rows y0 to y1 of them, onto lines of w pixels that begin at x0.
void words_paint(int y0, int y1, uint16_t* to, int x0, int w, int front);

// ---- Somebody is needed (world_call.c)

extern struct Call {
    float word;                        // how much of the spinner word there is
} call;
void call_reset(void);
void call_tick(float t, float ms);     // ms: of the real clock
int call_moving(void);                 // the word is between two sizes: call_pieces has it
int call_at_rest(void);                // and all there
void call_pieces(void);

// ---- Bars (world_bars.c)

// A piece of the background that has changed.
typedef struct { int16_t x, y, w, h; } Piece;
#define MAX_PIECES 208                 // every piece of both bars, and the word
extern Piece* pieces;
extern int piece_count;
void piece_add(int x0, int y0, int x1, int y1);
// The place bar r has: with a limit that isn't there the other bar has the
// first, against the land. The week's ring stays where it is, on the outside.
static inline int bar_place(int r) { return told.none & 1 && !layout.round ? 1 - r : r; }
// What the panel has (world_sent.c).
int sent_open(void);                   // 0: no memory
void sent_close(void);
void sent_over(int x, int y, int w, int h);    // something else than the picture goes there
void bars_reset(void);
void bars_again(void);                 // all of them, onto an empty background
void bars_catch_up(void);              // they are at what the computer says, without walking there
void bars_tick(void);
void bars_draw(int most);              // onto the background, only what has changed, and no more pieces than that
enum { RUNS_ROUND = 24, RUNS_SLOWLY = 12 };      // all of them take 0.1 s: so many in one picture on the way to the meters, and in the world. A new colour runs round the rings
int bars_due(void);                    // how many there are still
// Bar r as it is shown: in percent, pace below 0: none; colours of the track,
// the fill, Fable and the pace line, 0xRRGGBB.
void bars_on(uint32_t rgb);             // for bars_row: the rings on this colour, whatever is on the background
void bars_row(int y, int x0, int x1, uint16_t* to);    // over what is there, as vg_rings_row
void bars_look(int r, float* fill, float* fable, float* pace, uint32_t c[4]);
float bars_turn(float at);              // rings: so many hundredths along, as an angle from the top
void bars_window(void);                // so far the window is open between them, too
int bars_open_enough(void);            // rings: there is room between their ends for the clock
// The clock there (.open, world_words.c), in pixels of the panel.
#define CLOCK_INK 0xfaf9f5             // as the meters have it
#define CLOCK_HALF_INK 0xb0aea5        // and its AM or PM
int clock_ready(void);                 // another one, or in other colours, than the last time
int clock_box(int box[4]);             // where it is. 0: there is none
void clock_row(int y, int x0, int x1, uint16_t* to);   // its pixels from x0 on, over what is there
void clock_forget(void);               // the background is black again

// ---- Pixels

static inline void IRAM_ATTR fill_pixels(uint16_t* d, int n, uint16_t c) {
    if (n <= 0) return;
    if ((uintptr_t)d & 2) { *d++ = c; n--; }
    const uint32_t two = ((uint32_t)c << 16) | c;
    uint32_t* w = (uint32_t*)d;
    int m = n >> 1;
    while (m >= 8) {
        w[0] = two; w[1] = two; w[2] = two; w[3] = two;
        w[4] = two; w[5] = two; w[6] = two; w[7] = two;
        w += 8;
        m -= 8;
    }
    while (m--) *w++ = two;
    if (n & 1) *(uint16_t*)w = c;
}
