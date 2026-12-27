// He walks to any place there is: along his lane, across it, into the land and out
// of it again, in eight directions (tools/voxel/moves/eight_ways.py has the
// drawings). For whoever builds a scene:
//
//   walk_to(x, deep);                 as many as you like, one after the other
//   walk_through(x, deep);            the same with his arms before him: a door
//   walk_then(act);                   and what he does there. Without it he decides
//
// x is the world's, deep how many cells behind his lane. He sets out when what he
// is doing is over. He goes straight from one place to the next, turns into it on
// the spot, and stretches his steps by so little that they come out even: his feet
// stand where he puts them. How large he is follows from where he is (pic.z), and
// at the end he stands and faces us. The camera goes with him along the lane but
// not into the land; who wants that moves follow.cam_z (world_door.c).
#include "world_internal.h"

#include <string.h>

enum { TOWARDS, RIGHT = 2, AWAY = 4, LEFT_OF_US = 6, ALL_ROUND = 8 };       // which way he faces: eighths of a turn, over the right

#define MOST_PLACES 8
static struct {
    struct { float x, deep; int narrow; } to[MOST_PLACES];
    int count, at;                     // so many, and to this one he goes next
    int then;
    int faces, narrow;
    int turns, side;                   // drawings until he faces there, and round which side
    int pushes;                        // and until the door gives
    int steps, step;                   // drawings of this stretch that are left, and which of the loop comes next
    float x, deep;                     // the stretch: so much of it for each cell of a drawing
    int stands;
} way;
float walk_x, walk_deep;               // so far the drawing that is up takes him

void walk_reset(void) { memset(&way, 0, sizeof(way)); way.then = -1; walk_x = walk_deep = 0; }
static void add(float x, float deep, int narrow) {
    if (player.act != ACT_ROAM && player.next != ACT_ROAM) {
        walk_reset();
        player.next = ACT_ROAM;
        player.leave = 1;
    }
    if (way.at == way.count) way.at = way.count = 0;       // he has been to all of them, and may still be on his way to the last
    if (way.count == MOST_PLACES) return;
    way.to[way.count].x = x;
    way.to[way.count].deep = deep;
    way.to[way.count++].narrow = narrow;
}
void walk_to(float x, float deep) { add(x, deep, 0); }
void walk_through(float x, float deep) { add(x, deep, 1); }
void walk_then(int act) { way.then = act; }
int walk_after(void) { return way.then; }
void walk_shift(float by) { for (int i = 0; i < way.count; i++) way.to[i].x -= by; }
// He sets out from the drawing that is up: in the middle of his stroll he is on his way to one side already.
void walk_starts(int key) {
    const Key* k = &KEYS[key];
    const int strolls = k->anim == ANIM_WALKING && k->frame > 1 && k->frame < 7;
    way.stands = 0;                    // it has one drawing at least
    way.faces = !strolls ? TOWARDS : k->flags & KEY_MIRRORED ? LEFT_OF_US : RIGHT;
    if (player.next == ACT_ROAM) player.next = -1;
}

void walk_stops(void) {
    way.steps %= WAY[way.faces].count == 6 ? 3 : 1;
    way.pushes = 0;
    way.at = way.count;
    way.then = -1;
}

// Not there after all, but here: he ends his step first.
void walk_instead(float x, float deep) {
    walk_stops();
    way.at = way.count = way.stands = 0;
    add(x, deep, 0);
}

static int turn_to(int where) {
    int far = wrap_int(where - way.faces, ALL_ROUND);
    if (far > ALL_ROUND / 2) far -= ALL_ROUND;
    if (far == ALL_ROUND / 2 && way.faces != TOWARDS && way.faces <= AWAY) far = -far;       // always so that his face or his right side comes round
    way.faces = where;
    way.step = 0;
    if (far >= -1 && far <= 1) return 0;                       // he only leans into it
    way.side = far < 0 ? -1 : 1;
    way.turns = 2;
    return 1;
}
static int keyed(int i) { return ACTS[ACT_ROAM].loop + i; }
const Key* walk_key(int where, float cells) { return keys_far(keyed(WAY[where].steps), keyed(WAY[where].steps + WAY[where].count), cells); }
// The drawing after this one, he stands at player.x and player.deep. Below 0: he is there.
int walk_next(void) {
    walk_x = walk_deep = 0;
    for (;;) {
        if (way.turns) return keyed(WAY[wrap_int(way.faces - way.side * way.turns--, ALL_ROUND)].low);
        const Way* w = &WAY[way.faces];
        if (way.steps && way.pushes) {
            const int key = keyed(ROAM_PUSHES + ROAM_PUSH - way.pushes--);
            walk_deep = key_advance(&KEYS[key]);
            return key;
        }
        if (way.steps) {
            const int key = keyed((way.narrow ? w->narrow : w->steps) + way.step);
            const float cells = key_advance(&KEYS[key]);
            if (++way.step == w->count) way.step = 0;
            way.steps--;
            walk_x = way.x * cells;
            walk_deep = way.deep * cells;
            return key;
        }
        if (way.at == way.count) {
            if (way.faces != TOWARDS && turn_to(TOWARDS)) continue;
            return way.stands++ ? -1 : keyed(ROAM_STANDS);
        }
        const float x = way.to[way.at].x - player.x;
        float deep = way.to[way.at].deep - player.deep;
        const float far = sqrtf(x * x + deep * deep);
        if (far < A_STEP) {
            way.at++;
            continue;
        }
        const int where = wrap_int(floor_int(atan2f(x, -deep) * (ALL_ROUND / 6.2831853f) + .5f), ALL_ROUND);
        if (where != way.faces && turn_to(where)) continue;
        w = &WAY[way.faces];
        const int narrow = way.to[way.at++].narrow && w->narrow;
        if (narrow && !way.narrow && way.faces == AWAY) {
            way.pushes = ROAM_PUSH;
            for (int i = 0; i < ROAM_PUSH; i++) deep -= key_advance(&KEYS[keyed(ROAM_PUSHES + i)]);
        }
        way.narrow = narrow;
        // As many drawings as come nearest to that, and whole steps of them where he sees or shows us his legs from the front.
        const int each = w->count == 6 ? 3 : 1;
        float loop = 0, cells = 0;
        for (int i = 0; i < w->count; i++) loop += key_advance(&KEYS[keyed(w->steps + i)]);
        way.steps = (int)(far * w->count / (loop * each) + .5f) * each;
        if (way.steps < each) way.steps = each;
        for (int i = 0; i < way.steps; i++) cells += key_advance(&KEYS[keyed(w->steps + (way.step + i) % w->count)]);
        way.x = x / cells;
        way.deep = deep / cells;
    }
}
