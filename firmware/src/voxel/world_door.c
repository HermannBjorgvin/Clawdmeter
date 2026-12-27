// Into his house and out of it again. He stops before it, turns his back, walks up
// the path, smaller with every step, pushes the door open and walks in, and the
// camera goes after him: through the doorway, down the hall and out into the room,
// where he turns round. On the way out it goes before him. Nothing grows and nothing
// fades: his lane, the front of the house and the room each have their place behind
// each other, and while the door is open the room is there behind it (Stage.z). What
// is seen of it is what can be seen through the doorway (block_through in
// world_blocks.c). How he walks: world_walk.c.
#include "world_shapes.h"
#include "world_places.h"

#include <string.h>

struct Doorway way_in;
struct Covered house_covers;
#define DOORWAY_W 18                   // as it is in the drawings (tools/voxel/town/fronts.py). Without his arms he is 16 wide
#define DOORWAY_H 20

static struct {
    const Address* to;                 // the place behind it, and the house that is in
    enum { NO_DOOR, GOES_IN, COMES_OUT } way;
    int waits;                         // he does, in a change, and the camera goes up to him
    int follows;                       // the camera is, or was, on its way after him
    int swings;                        // it goes on from where it is
    float open;                        // how far the door is, in quarters of a turn
    int front;                         // the drawing of the house, and in it from and to which column, from and to which row the door is
    uint8_t hole[4];
} door;

void door_reset(void) {
    memset(&door, 0, sizeof(door));
    way_in.on = 0;                     // that of the last picture leads nowhere now
}
static float door_x(const Stage* home) { return on_this_lap(door.to->house->x, player.x + home->base) - home->base; }

// ---- His way

// Is there a door to where he does that? Then he sets out for it.
int door_in(int act) {
    const Address* to = room_for(act);
    if (!to || change.on || !house_opens(to->house) || stage_top()->place != PLACE_HOME) return 0;
    door.to = to;
    const float x = door_x(stage_top()), aside = fabsf(x - player.x);
    if (aside > 48) return 0;
    if (aside > 1) walk_to(x, 0);      // on along his lane, until it is behind him
    walk_to(x, HOUSE_AT - 6);
    walk_through(x, HOUSE_AT + 14);
    walk_to(x, ROOM_AT);
    walk_then(act);
    door.way = GOES_IN;
    door.follows = 1;
    return 1;
}
int door_leads_out(void) {
    const Address* from = room_of(stage_top()->place);
    return stage_count == 1 && from && !change.on && house_opens(from->house);
}
// He has done what he was in there for. next: what he does then, -1: he decides outside.
int door_out(int next) {
    if (!door_leads_out()) return 0;
    door.to = room_of(stage_top()->place);
    player_from_room(ROOM_AT, door.to->house->x);
    const float x = door_x(&stages[0]);
    walk_to(x, HOUSE_AT + 14);
    walk_through(x, HOUSE_AT - 10);
    walk_to(x, 0);
    walk_then(next);
    door.way = COMES_OUT;
    door.follows = 1;
    follow.to = ROOM_AT;
    return 1;
}
int door_lets_go(void) { return !stage_top()->door && !night.stage; }             // he is needed. Inside he hurries on to its end,
// or if he has only just set out he turns round: it is nearer to the glass of the room than to the one outside.
#define NEARER (ROOM_AT * .62f)
void door_turns_back(void) {
    if (door.way != COMES_OUT || !stage_top()->door || player.act != ACT_ROAM || change.on || player.deep < fmaxf(NEARER, HOUSE_AT + 16)) return;
    walk_instead(door_x(&stages[0]), ROOM_AT);
    door.way = GOES_IN;
}

// So far is the camera behind him when he is so deep in: he gets ahead of it on
// his way up to the house, and in the hall it catches up with him.
static float ahead(float deep) { return LANE_Z + 40 * ease((deep - 4) / 56) - 40 * ease((deep - 78) / 64); }
static float camera(float deep) { return door.waits ? deep : deep + LANE_Z - ahead(deep); }

// His walk is over, whatever he does next. He is in the room, or on his lane, or he is needed before the door.
void door_walked(void) {
    if (door.way == GOES_IN && stage_top()->door) player_in_room();
    door.way = NO_DOOR;
}

// ---- A change comes in the middle of it

#define BEFORE_IT (HOUSE_AT - 12)       // there he can go past the front
#define IN_THE_ROOM 132                // and from there on out of the picture in the room
float door_runs_out(float x) {
    const float deep = player_deep(world_now());
    player_strays(x);
    door.way = COMES_OUT;
    return deep > BEFORE_IT && deep < IN_THE_ROOM ? deep - BEFORE_IT : 0;
}
void door_stops(void) {
    if (player.act != ACT_ROAM) return;
    walk_stops();
    door.way = COMES_OUT;
}
void door_waits(float x) {
    player_strays(x);
    door.way = NO_DOOR;
    door.waits = 1;
    follow.to = player.deep;
}
void door_goes_on(float x) {
    player_strays(x);
    const float out = stage_top()->door && player.deep > BEFORE_IT ? door_x(&stages[0]) : player.x;
    walk_to(out, player.deep);         // he has run to the side in the room: out by the door, not through the wall
    player_comes_back(out);
    door.way = COMES_OUT;
    door.waits = 0;
    follow.to = camera(player.deep);
}

// Goodnight (world_night.c): the same door, but the camera stays where it is, and he shuts it behind him.
#define IN_BED (HOUSE_AT + 30)         // so far behind it he is then
#define BEHIND_IT (HOUSE_AT + 13)      // from there on it can shut
// out: 0: he goes in, 1: he comes out, -1: he is wanted where he is. 0: he can't.
int door_for_the_night(int out) {
    const Address* to = room_for(ACT_IDEA);
    const Stage* home = stage_top();
    if (!to || (!out && (home->door || home->place != PLACE_HOME))) return 0;
    door.to = to;
    door.follows = 0;
    door.way = out ? COMES_OUT : GOES_IN;
    const float x = door_x(&stages[0]);
    if (out) player.deep = fminf(player.deep, HOUSE_AT + (out > 0 ? 16 : 8));         // he has been up and waiting: nobody sees where
    if (out < 0) return 1;
    if (!out && fabsf(x - player.x) > 1) walk_to(x, 0);
    if (!out) walk_to(x, HOUSE_AT - 6);
    walk_through(x, out ? HOUSE_AT - 10 : HOUSE_AT + 14);
    walk_to(x, out ? 0 : IN_BED);
    return 1;
}
void door_out_again(void) { door.way = COMES_OUT; }          // he had stopped in the middle of it
void door_by_day(void) { door.follows = door.swings = 1; }
static void night_door(float dt) {
    const float deep = player_deep(fmaxf(pic.ms, player.key_ms));
    const int in = door.way != COMES_OUT, open = deep > HOUSE_AT - (in ? 12 : 22) && deep < (in ? BEHIND_IT : IN_BED);
    if (open) player_room(door.to->place, ROOM_AT, pic.ms);
    door.open = toward(door.open, open ? 1.12f : 0, dt * .001f * 1.12f / .32f);
    if (door.open <= 0 && !open && stage_top()->door) player_shut();
}

void door_tick(float dt) {
    if (night.stage == NIGHT_GOES_IN || night.stage == NIGHT_INSIDE || night.stage == NIGHT_COMES_OUT) {
        night_door(dt);
        return;
    }
    if (!door.follows) return;
    const float deep = player_deep(fmaxf(pic.ms, player.key_ms));
    if (door.way == GOES_IN && deep > HOUSE_AT - 24) player_room(door.to->place, ROOM_AT, pic.ms);
    if (door.way == COMES_OUT && stage_top()->door && deep < HOUSE_AT - 24) player_shut();
    const float open = !stage_top()->door ? 0 : 1.12f * ease(door.way == GOES_IN ? (deep - (HOUSE_AT - 6)) / 6 : (deep - (HOUSE_AT - 22)) / 16);
    door.open = door.swings && stage_top()->door ? toward(door.open, open, dt * .001f * 1.12f / .32f) : open;
    if (door.open == open) door.swings = 0;
    follow_into(camera(deep));
    if (!door.way && deep <= 0 && follow_rests()) door.follows = 0;
}
// Its top is as high as the camera, which would hang under it until it is gone from
// one picture to the next. So the camera goes through lower, and the top of the
// door goes up out of the picture.
#define DUCKS 6
float door_ducks(float z) { return DUCKS * ease((64 - z) / 40) * ease((z + 14) / 34); }
// How many times as large as from his lane the front is by now, because the camera has gone up to it after him.
float door_grows(void) { return door.follows && pic.cam_z > 0 ? (HOUSE_AT + LANE_Z) / fmaxf(HOUSE_AT + LANE_Z - pic.cam_z, 1) : 1; }
int door_hides(void) { return way_in.on && way_in.z < 6; }
int door_leads(void) { return door.to->place; }

// ---- What there is to see

// Of a front: from which to which column round its door nothing can be seen through
// it, up to COVERED_H, and how high it is right over the door before there is a gap in it.
typedef struct { int id; int16_t from, to; float roof; } Shut;
static const Shut* shut(const House* h, int id, const uint8_t hole[4]) {
    static Shut known[N_HOUSES];       // no drawing of a house is number 0
    const int i = (int)(h - HOUSES);
    if (known[i].id != id) {
        const Art art = art_of(id);
        uint8_t rows[256] = {0}, from_row[256] = {0}, to_row[256] = {0};        // the last piece of a column that is over the door
        const int lintel = hole[2];
        for (Reading q = reading(&art); next_run(&q);)
            for (int x = q.run.from; x < q.run.to; x++) {
                if (q.run.row < lintel) {
                    if (to_row[x] != q.run.row) from_row[x] = q.run.row;
                    to_row[x] = q.run.row + 1;
                }
                rows[x] += q.run.row >= art.h - COVERED_H;
            }
        int from = hole[0], to = hole[1];
        while (from > 0 && rows[from - 1] == COVERED_H) from--;
        while (to < art.w && rows[to] == COVERED_H) to++;
        known[i].id = id;
        known[i].from = (int16_t)from;
        known[i].to = (int16_t)to;
        known[i].roof = 99;
        for (int x = hole[0] > 6 ? hole[0] - 6 : 0; x < hole[1] + 6 && x < art.w; x++) known[i].roof = fminf(known[i].roof, art.h - (to_row[x] == lintel ? from_row[x] : lintel));
    }
    return &known[i];
}
static void house_hides(void) {
    house_covers.z = 0;
    const Stage* home = &stages[0];
    if (change.on || home->place != PLACE_HOME || (stage_count > 1 && !way_in.on)) return;
    for (const House* h = HOUSES; h < HOUSES + N_HOUSES; h++) {
        const float x = on_this_lap(h->x, pic.cam_x + home->base) - home->base, z = HOUSE_AT + LANE_Z - pic.cam_z;
        if (z < 5 || fabsf(x - pic.cam_x) > 200 || !house_opens(h)) continue;
        uint8_t hole[4];
        const Shut* front = shut(h, town_front(h, hole), hole);
        const float left = x - (hole[0] + hole[1]) * .5f;
        house_covers.z = z;
        house_covers.left = left + front->from;
        house_covers.right = left + front->to;
    }
}
void door_prepare(void) {
    way_in.on = stage_top()->door;
    house_hides();
    if (!way_in.on) return;
    door.front = town_front(door.to->house, door.hole);
    way_in.z = HOUSE_AT + LANE_Z - pic.cam_z;
    way_in.x = door_x(&stages[0]);
    way_in.left = -DOORWAY_W * .5f;
    way_in.right = DOORWAY_W * .5f;
    const Art art = art_of(door.front);
    way_in.foot = (change_grown(way_in.x + way_in.left - door.hole[0] + art.w * .5f, way_in.z) - 1) * (art.h + 3);         // in a change it goes down with the front
    way_in.top = DOORWAY_H;
    way_in.roof = shut(door.to->house, door.front, door.hole)->roof - 1;
}
const uint8_t* door_hole(const House* h) { return way_in.on && h == door.to->house ? door.hole : 0; }
static void dark_piece(const Art* a, const Run* r, float left, float q, float ends) {
    const float y0 = fmaxf(screen_y(way_in.foot + a->h - r->row, q), glass.top), y1 = fminf(screen_y(way_in.foot + a->h - r->row - 1, q), ends + 1);
    if (r->to > r->from && y1 > y0) shape_rect(screen_x(left + r->from, q), y0, screen_x(left + r->to, q), y1, 0);
}
// The dark in there, before anything is put in it.
void door_dark(void) {
    if (!way_in.on) return;
    if (way_in.z < 5) { shape_rect(glass.left, glass.top, glass.right, pic.horizon + 1, 0); return; }
    const float q = glass.focal / way_in.z;
    if (way_in.z < 90) {               // up behind the clock there is only the dark of the house, in its outline
        const Art art = art_of(door.front);
        const float left = way_in.x + way_in.left - door.hole[0], ends = glass.top;
        Run piece = {0};
        for (Reading r = reading(&art); next_run(&r) && screen_y(way_in.foot + art.h - r.run.row, q) < ends; piece.to = r.run.to) {
            if (r.run.row == piece.row && r.run.from == piece.to) continue;
            dark_piece(&art, &piece, left, q, ends);
            piece = r.run;
        }
        dark_piece(&art, &piece, left, q, ends);
    }
    shape_rect(screen_x(way_in.x + way_in.left, q), screen_y(way_in.foot + way_in.top, q), screen_x(way_in.x + way_in.right, q), change.on ? fminf(screen_y(way_in.foot, q), glass.bottom) : pic.horizon + 2, 0);
}

// The door itself. It swings in, away from us, round its right hand post.
void door_leaf(const Prop* p) {
    const Art art = art_of(town_look(door.to->house->leaf, town_is(door.front, door.to->house->front)));
    const float a = door.open * .25f, away = sine(a), across = sine(a + .25f), light = (1 - .38f * away) * distance_light(p->z);
    float x[2], z[2], top[2], foot[2];
    for (Reading q = reading(&art); next_run(&q);) {
        const float u[2] = {art.w - q.run.to, art.w - q.run.from};
        for (int i = 0; i < 2; i++) {
            z[i] = p->z + u[i] * away;
            const float zoom = glass.focal / z[i];
            x[i] = screen_x(way_in.x + way_in.right - u[i] * across, zoom);
            top[i] = screen_y(way_in.foot + art.h - q.run.row, zoom);
            foot[i] = screen_y(way_in.foot + art.h - q.run.row - 1, zoom);
        }
        if (x[1] >= x[0]) continue;    // it has turned out of sight
        const uint8_t* c = art.rgb[q.run.color];
        shape_flank(x[0], top[0], foot[0], x[1], top[1], foot[1], rgb565(fminf(c[0] * p->tint[0] * light, 255), fminf(c[1] * p->tint[1] * light, 255), fminf(c[2] * p->tint[2] * light, 255)), SHAPE_FILL);
    }
}

// The hall behind it, down to the room: boards with a runner between two walls. dx:
// from its middle, z: as the room has it, which begins where the hall ends.
#define HALL_ENDS (-56)
int hall_ground(const Stage* s, float dx, float z, int iz, Look* k) {
    const float a = fabsf(dx);
    if (z >= HALL_ENDS || z < HOUSE_AT - ROOM_AT || calling()) return 0;             // he comes up to the glass in the room: then its floor goes on to us
    const House* h = room_of(s->place)->house;
    const uint8_t *wall = h->hall.wall, *c = a >= 8 ? h->hall.boards : iz & 3 ? h->hall.runner : h->hall.bar;
    if (a >= 20) {                     // the dark on the other side of it
        top(k, 0, 0, 0, 1);
        front(k, 0, 0, 0);
        k->h = k->full = 43;
    } else if (a >= 16) {
        top(k, wall[0], wall[1], wall[2], .8f);
        front(k, wall[0], wall[1], wall[2]);
        k->h = k->full = 43;
        k->kind = h->hall.kind;
    } else {
        top(k, c[0], c[1], c[2], a >= 8 && iz & 1 ? .96f : .86f);
        front_like_top(k, .5f);
        k->h = 0;
    }
    return 1;
}
