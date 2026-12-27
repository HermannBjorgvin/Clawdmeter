// Another land beside his. From a certain line on there is another place, and it is
// put there while that line is still out of the picture: nothing has to turn into
// anything, nothing comes out of the ground under him, and nobody sees a seam. He
// walks over to it. From the moment he crosses the line that is where he is, and
// what he comes from lies on the other side of it until it is out of the picture too.
//
//   beside_put(place, at, its, edge)     from there on; 0: one would see it come
//
// Where the line runs is for the one who puts it there to say (Edge): straight into
// the picture, or along a coast. On either side everything is as it always is: its
// blocks, what stands there, its lamps, its snow.
#include "world_internal.h"

#include <string.h>

struct Beside beside;

#define MARGIN 84                      // cells: what stands at the line reaches over it, the land before it is another one (PORT_REACHES), and the water is calm before a coast
int beside_in_picture(float at, Edge* edge, int right) {
    for (int z = 16 - LANE_Z; z < FAR_Z - LANE_Z; z += 16) {
        const float half = ((glass.right - glass.left) * .5f + 4) * (z + LANE_Z) / glass.focal + MARGIN, off = at + (edge ? edge(z) : 0) - follow.cam_x;
        if (right ? off < half : off > -half) return 1;
    }
    return 0;
}
int beside_put(int place, float at, int its, Edge* edge) {
    const int right = at > follow.cam_x;
    if (beside.on || stage_count != 1 || beside_in_picture(at, edge, right)) return 0;
    beside = (struct Beside){.on = 1, .right = right, .at = at, .edge = edge};
    Stage* s = &stages[NEIGHBOUR];
    memset(s, 0, sizeof(*s));
    s->place = place;
    s->t0 = world_now();
    s->x = s->from_x = at;
    s->from_z = LANE_Z;
    s->speed = 1e5f;
    s->dur = .1f;
    s->arrival = its;
    s->base = its - floor_int(at);
    if (place == PLACE_HOME) s->base = wrap_int(s->base, HOME_LAP);
    s->gate_out = NO_GATE;
    return 1;
}
void beside_reset(void) { beside.on = 0; }
void beside_shift(float by) {
    if (!beside.on) return;
    beside.at -= by;
    stages[NEIGHBOUR].x -= by;
    stages[NEIGHBOUR].from_x -= by;
    stages[NEIGHBOUR].base += (int32_t)by;
}
// He is over the line: the two change places, and in the picture nothing does.
static void crosses(float x) {
    const Stage was = stages[0];
    if (was.place == PLACE_HOME) home_x = x + was.base;
    stages[0] = stages[NEIGHBOUR];
    stages[NEIGHBOUR] = was;
    beside.right = !beside.right;
}
void beside_tick(float t) {
    if (!beside.on || stage_count != 1) return;
    const float x = player_x(t);
    if ((x > beside.at) == beside.right) crosses(x);
    const int seen = beside_in_picture(beside.at, beside.edge, beside.right);
    if (beside.seen && !seen) beside.on = 0;
    beside.seen = seen;
}
