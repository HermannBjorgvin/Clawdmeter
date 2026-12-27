// The picture as a list of flat shapes: rows of blocks from far to near,
// outside to inside, and everything that stands on them where it belongs. A
// block is a top (a trapezoid), a front (a rectangle) and, off to the side, a
// flank. Two cores share the work: one draws what is far, the other what is
// near, and him.
#include "world_shapes.h"
#include "world_weather.h"

static int first_far_row, first_near_prop;     // where the work is divided
static int open_below;                 // there is a place without ground (Place.open), or still or already some of one

// In blocks: how much work it is.
#define SKY_COSTS (130 + (int)(18 * town.age))         // with the town and its tree
#define HE_COSTS 60
static inline int row_cost(const Row* r) {
    const int count = r->count - r->hidden_to + r->hidden;         // behind a house none is drawn
    return r->near_z > pic.z + 24 ? count * 5 / 4 : count;
}       // far away more of each is to be seen
void vg_prep(void) {
    if (change.on && !change.world) return;
    open_below = 0;
    for (int i = 0; i < stage_count; i++) open_below |= PLACES[stages[i].place].open;
    places_props();
    clawd_pose();
    weather_prepare();

    // Half of the shapes each, but the row he stands on is always near.
    int all = SKY_COSTS + HE_COSTS, far = SKY_COSTS, his_row = 0;
    for (int i = 0; i < row_count; i++) {
        all += row_cost(&rows[i]);
        if (rows[i].far_z <= pic.z + .01f) his_row = i;
    }
    for (int i = 0; i < prop_count; i++) all += prop_cost(&props[i]);
    first_far_row = row_count;
    first_near_prop = 0;
    while (first_far_row > his_row + 1) {
        const Row* r = &rows[first_far_row - 1];
        int more = row_cost(r), next = first_near_prop;
        while (next < prop_count && props[next].z >= r->far_z - .01f) more += prop_cost(&props[next++]);
        if (far * 2 + more > all) break;               // closer to half without it
        far += more;
        first_far_row--;
        first_near_prop = next;
    }
    words_prepare();
}

// What this core adds from here on is only in the opening.
static void seen_through_door(float foot) {
    const float q = glass.focal / way_in.z;
    shapes_within(screen_x(way_in.x + way_in.left, q), screen_y(way_in.foot + way_in.top, q), screen_x(way_in.x + way_in.right, q), foot);
}

// A plain sheet of ground under everything, in case two edges miss each other
// by a hair. Where the ground changes its height each band of it reaches down
// to where the next one begins. Under a room seen through its door it is the room's.
static void ground_sheet(int of_room) {
    float top = 0, end = 0;
    int color = -1;                    // of the band before, not drawn yet
    for (int k = row_count - 1; k >= 0; k -= 3) {
        const Row *r = &rows[k], *nearer = &rows[k > 2 ? k - 2 : 0];
        int i = floor_int(pic.cam_x / r->size) - r->first;
        if (of_room) {
            if (r->inside_to <= r->inside) continue;
            if (i < r->inside || i >= r->inside_to) i = (r->inside + r->inside_to) / 2;
        } else {                       // beside the house and its door, both at once: they overlap
            int from = r->hidden, to = r->hidden_to;
            if (r->inside_to > r->inside) {
                from = to > from && from < r->inside ? from : r->inside;
                to = to > r->inside_to ? to : r->inside_to;
            }
            if (i >= from && i < to) i = to < r->count ? to : from - 1;
        }
        if (i < 0 || i >= r->count) continue;
        const Block* b = &row_blocks[k][i];
        if (block_kind(b) >= K_HOUSE && light_block(b)) continue;           // the land behind it goes on under it
        float light = distance_light(r->far_z);
        const float h = b->h > 0 ? 0 : b->h, y = screen_y(h, glass.focal / r->far_z), air = (1 - light) * pic.sky;
        light *= .8f;
        if (light < .02f) continue;
        if (color >= 0) shape_rect(glass.left, top, glass.right, fmaxf(y, end) + 1, color);
        top = y;
        end = k > 2 ? screen_y(h, glass.focal / nearer->near_z) : glass.bottom;
        color = rgb565(b->r * light + day.fog[0] * air, b->g * light + day.fog[1] * air, b->b * light + day.fog[2] * air);
    }
    if (color >= 0) shape_rect(glass.left, top, glass.right, glass.bottom, color);
}

// How high the ground of a row goes. What is taller stands on it.
#define HILLS 24
// How a row is seen.
typedef struct {
    float zoom_near, zoom_far;
    float light, air[3];               // of the block's own colour, and what the air adds
    int behind;                        // him
} View;

// The lowest of the blocks right in front of this one. h: if there is nothing
// to be seen of them.
static inline float height_before(int k, int i, float h) {
    if (!k) return change.on ? h - 32 : -22;
    const Row *r = &rows[k], *n = &rows[k - 1];
    const int first = floor_int((float)((r->first + i) * r->size) / n->size) - n->first;
    const int last = floor_int((float)((r->first + i + 1) * r->size - 1) / n->size) - n->first;
    float lowest = 1e9f;
    for (int j = first; j <= last; j++) {
        const float v = j >= 0 && j < n->count ? row_blocks[k - 1][j].h : h;
        if (v < lowest) lowest = v;
    }
    if (is_gone(lowest)) return h - 10;    // the land is still coming up: it is as thick as that
    return open_below ? fmaxf(lowest, h - 10) : lowest;      // or it falls away under him, in lumps
}
// Out of the floor of the meters a block comes flat: from the side he is on its
// colour runs over its place there, and then it gets its height. 0: it has done that.
static int tile_draw(const Row* r, const Block* b, float x, float light, const float air[3]) {
    const float mx = x + r->size * .5f, mz = (r->near_z + r->far_z) * .5f, full = change_risen(mx, mz) / change.wave.tiled;
    if (full >= 1) return 0;
    if (full <= 0) return 1;
    const float dx = mx - change.wave_x, dz = (mz - LANE_Z) * change.wave.depth, less = 1 - full;
    float x0 = x - pic.cam_x, x1 = x0 + r->size, z0 = fmaxf(r->near_z, ground_begins), z1 = r->far_z;
    if (fabsf(dx) > fabsf(dz)) *(dx > 0 ? &x1 : &x0) += dx > 0 ? -less * r->size : less * r->size;
    else *(dz > 0 ? &z1 : &z0) += (dz > 0 ? -less : less) * (z1 - z0);
    const float q0 = glass.focal / z0, q1 = glass.focal / z1;
    shape_trapezoid(screen_y(b->h, q1), CENTER + x0 * q1, CENTER + x1 * q1, screen_y(b->h, q0), CENTER + x0 * q0, CENTER + x1 * q0,
                    rgb565(b->r * light + air[0], b->g * light + air[1], b->b * light + air[2]), SHAPE_FILL);
    return 1;
}
// Somebody of light on a stand, or only the edge of the step where nobody is.
static void light_draw(const Block* b, float light, float left, float right, float top, float foot, float zoom, float hidden) {
    if (foot <= top || foot <= hidden) return;
    light *= haze(top);
    shape_add((int)(top + .5f), (int)(foot + .5f), left, right, 0, 0, rgb565(16 * light, 84 * light, 150 * light), SHAPE_VEIL);
    if (b->full > 0) shape_rect(left + .7f * zoom, top, right - .7f * zoom, fminf(top + 2.6f * zoom, foot), rgb565(b->r * light, b->g * light, b->b * light));
    else shape_rect(left, top, right, top + 1, rgb565(48 * light, 140 * light, 190 * light));
}
// Block i of row k. right: it is to the right of the middle, so it is its left
// flank that shows.
static inline void block_draw(int k, int i, int right, const View* v) {
    const Row* r = &rows[k];
    const Block* b = &row_blocks[k][i];
    const int size = r->size, kind = block_kind(b);
    const float q0 = v->zoom_near, q1 = v->zoom_far;
    if (is_gone(b->h)) return;
    // Where it ends as its neighbour works out where that begins, or once in a while there is a pixel between the two.
    const float h = b->h, at = (r->first + i) * size, x = at - pic.cam_x, xe = at + size - pic.cam_x;
    const float left = CENTER + x * q0, end = CENTER + xe * q0,
                y0 = screen_y(h, q0), y1 = screen_y(h, q1);
    const float light = v->light * (1 + b->glow * (1 / 128.0f)), *air = v->air;
    if ((left > glass.right && CENTER + x * q1 > glass.right) || (end < glass.left && CENTER + xe * q1 < glass.left)) return;
    if (change.on && change.wave.tiled > 0 && tile_draw(r, b, (r->first + i) * size, light, air)) return;

    const float before = height_before(k, i, h);
    const float* const he = him->hides;            // down to where nothing of it can be seen for him
    const float hidden = v->behind && fminf(left, CENTER + x * q1) >= he[0] && fmaxf(end, CENTER + xe * q1) <= he[2] && fminf(y0, y1) >= he[1] ? he[3] : -1e9f;
    const int of_it = kind >= K_HOUSE && light_block(b);          // one sees through it, and it has no top
    if (of_it && kind == K_LIGHT) {
        light_draw(b, light, left, end, y0, screen_y(before, q0), q0, hidden);
        return;
    }
    if (h < pic.cam_h && y0 > hidden && !of_it)
        shape_trapezoid(y1, CENTER + x * q1, CENTER + xe * q1, y0, left, end,
                        rgb565(b->r * light + air[0], b->g * light + air[1], b->b * light + air[2]), SHAPE_FILL);
    if (kind == K_CLOUD) {             // all of it: it hangs in the air
        const float m = light * .97f, under = h - b->full, y = screen_y(under, q0), shade = under < CLOUDS_SHADE ? screen_y(fminf(CLOUDS_SHADE, h), q0) : y;
        shape_rect(left, y0, end, shade, rgb565(side_r(b) * m + air[0], side_g(b) * m + air[1], side_b(b) * m + air[2]));
        if (shade < y) shape_rect(left, shade, end, y, rgb565(side_r(b) * m * .76f + air[0], side_g(b) * m * .82f + air[1], side_b(b) * m * .93f + air[2]));
    } else if (before < h) {           // the front, down to the row before it
        const float foot = screen_y(before, q0), m = light * (kind == K_CLOUD ? .94f : .74f);
        if (foot <= hidden) {}
        else if (kind >= K_HOUSE) front_draw(b, r->first + i, size, left, q0, y0, foot, light);
        else if (!k && !change.on) {   // nothing lies before it: what would be its side is still its top, or a trough of the swell ends in a box at the edge of the glass
            if (foot > y0) shape_rect(left, y0, end, foot, rgb565(b->r * light + air[0], b->g * light + air[1], b->b * light + air[2]));
            return;
        }
        else if (foot > y0) shape_rect(left, y0, end, foot, rgb565(side_r(b) * m + air[0], side_g(b) * m + air[1], side_b(b) * m + air[2]));
        if (foot - y0 > 2 && foot > hidden && kind < K_CLOUD) {     // near by its edges show
            const float edge = 8 * v->light;
            if (q0 > 2.6f && kind != K_WET) shape_rect(left, y0, end, y0 + 1, rgb565(b->r * light * 1.22f + edge, b->g * light * 1.22f + edge, b->b * light * 1.22f + edge));
            if (q0 > 3.4f) shape_rect(end - 1, y0 + 1, end, foot, rgb565(side_r(b) * m * .72f, side_g(b) * m * .72f, side_b(b) * m * .72f));
        }
    }

    const int inner = right ? i - 1 : i + 1;       // the flank that faces the middle
    if (inner < 0 || inner >= r->count || q0 <= 1.5f) return;
    float beside = row_blocks[k][inner].h;
    if (is_gone(beside)) beside = kind == K_CLOUD ? h - b->full : h - 10;
    if (open_below) beside = fmaxf(beside, h - (kind == K_CLOUD ? b->full : 10));
    if (beside >= h) return;
    const float edge = right ? x : xe, x0 = CENTER + edge * q0, x1 = CENTER + edge * q1;
    if (right ? x0 < CENTER : x0 > CENTER) return;
    const float foot = screen_y(beside, q0), foot1 = screen_y(beside, q1);
    if (foot <= hidden) return;
    if (kind >= K_HOUSE) {             // like its front: without the air
        if (foot <= glass.top) return;
        const float m = light * .5f * haze(fmaxf(y0, glass.top) * .5f + foot * .5f);
        if (of_it) { shape_flank(x0, y0, foot, x1, y1, foot1, rgb565(24, 110, 176), SHAPE_VEIL); return; }
        if (kind == K_ROOM && b->full < ROOM_WALL_H && PLACES[stages[b->kind >> 4].place].inside) {         // a heap: as its top is
            shape_flank(x0, y0, foot, x1, y1, foot1, rgb565(b->r * m * 1.2f, b->g * m * 1.2f, b->b * m * 1.2f), SHAPE_FILL);
            return;
        }
        if (kind == K_ROOM && b->full >= ROOM_WALL_H && PLACES[stages[b->kind >> 4].place].inside) {        // what runs along the wall runs round the corner
            RoomPanel p[ROOM_PANELS];
            const int n = room_panels(b, 0, p);
            for (int j = 0; j < n; j++) {
                const float up = p[j].v1 + h - b->full, down = fmaxf(p[j].v0 + h - b->full, beside);
                if (up <= down) continue;
                const float t0 = screen_y(up, q0), t1 = screen_y(up, q1), f0 = screen_y(down, q0), f1 = screen_y(down, q1), lit = m * 1.35f;
                shape_flank(x0, t0, f0, x1, t1, f1, rgb565(p[j].r * lit, p[j].g * lit, p[j].b * lit), SHAPE_FILL);
            }
            return;
        }
        shape_flank(x0, y0, foot, x1, y1, foot1, rgb565(side_r(b) * m, side_g(b) * m, side_b(b) * m), SHAPE_FILL);
        return;
    }
    const float m = light * .5f * (kind == K_CLOUD ? 1.86f : 1.12f);
    if (foot <= y0) return;
    shape_flank(x0, y0, foot, x1, y1, fmaxf(foot1, y1), rgb565(side_r(b) * m + air[0], side_g(b) * m + air[1], side_b(b) * m + air[2]), SHAPE_FILL);
}
static void row_draw(int k, const View* v) {
    const Row* r = &rows[k];
    const int middle = floor_int(pic.cam_x / r->size) - r->first;
    if (r->inside_to > r->inside && way_in.z >= 5) {     // some are of the room, and of those nothing is beside its door
        int within = 0;
        for (int n = 0, to = middle < r->count - 1 ? middle : r->count - 1; n < r->count; n++) {
            const int i = n <= to ? n : r->count + (to > -1 ? to : -1) - n, is = i >= r->inside && i < r->inside_to;
            if (is && !within) seen_through_door(glass.bottom);
            else if (!is && within) shapes_anywhere();
            within = is;
            block_draw(k, i, n > to, v);
        }
        if (within) shapes_anywhere();
        return;
    }
    for (int i = 0; i <= middle && i < r->count; i++) block_draw(k, i, 0, v);
    for (int i = r->count - 1; i > middle && i >= 0; i--) block_draw(k, i, 1, v);
}

// Whatever of the hull is below the water line is painted over, always.
static void water_line(int k, float zoom) {
    const Row* r = &rows[k];
    float lowest = 99;
    if (pic.afloat <= 0 || change.him < 0) return;
    for (int i = 0; i < r->count; i++)
        if (fabsf((r->first + i + .5f) * r->size - pic.x) < 36 && row_blocks[k][i].h < lowest) lowest = row_blocks[k][i].h;
    const float half = change.on ? 19 * zoom : 2 * CENTER, x = screen_x(pic.x, zoom);      // with holes in the land not beyond the hull
    shape_rect(fmaxf(change.on ? x - half : glass.left, glass.left), screen_y(lowest, zoom) + 1, fminf(change.on ? x + half : glass.right, glass.right), glass.bottom, sea_colour());
}

// The near half of his shadow lies on the ground, and under whatever is nearer.
#define SHADOW_ENDS 6
static int shadow_drawn;
static inline void prop_draw_before(const Prop* p) {
    if (!shadow_drawn && p->z < pic.z - SHADOW_ENDS) {
        shadow_drawn = 1;
        clawd_shadow_before();
    }
    prop_draw(p);
}

static void draw_part(int near) {
    int next = near ? first_near_prop : 0, he_is_drawn = 0;
    if (near) shadow_drawn = 0;
    if (!near) {
        sky_draw();
        if (change.on && change.floor.k > 0) {
            int box[4];
            vg_floor_box(change.floor.dial, box);
            shape_special(SHAPE_FLOOR, box[1] - glass.dy, box[3] - glass.dy, 0);
        }
        tree_draw();
        door_dark();
        clouds_land();
        if (!change.on && !open_below) {    // with nothing under it nothing is to be hidden
            if (!way_in.on || way_in.z >= 5) ground_sheet(0);
            if (way_in.on) {
                if (way_in.z >= 5) seen_through_door(screen_y(way_in.foot, glass.focal / way_in.z));
                ground_sheet(1);
                shapes_anywhere();
            }
        }
    }
    for (int k = near ? first_far_row - 1 : row_count - 1; k >= (near ? 0 : first_far_row); k--) {
        const Row* r = &rows[k];
        View v;
        v.zoom_near = glass.focal / fmaxf(r->near_z, ground_begins);
        v.zoom_far = glass.focal / r->far_z;
        while (next < prop_count && props[next].z >= r->far_z - .01f && (he_is_drawn || props[next].z >= pic.z)) {
            if (he_is_drawn) prop_draw_before(&props[next++]); else prop_draw(&props[next++]);
        }
        if (near && !he_is_drawn && r->far_z <= pic.z + .01f) {
            he_is_drawn = 1;
            clawd_draw();
            water_line(k, v.zoom_far);
            while (next < prop_count && props[next].z >= r->far_z - .01f) prop_draw_before(&props[next++]);     // his boat, when it isn't in his drawing
            sea_at_hull(k);
        }
        flakes_before(k);
        v.light = distance_light((r->near_z + r->far_z) * .5f);
        v.behind = r->near_z > pic.z && !change.on;
        if (v.light < .02f) continue;
        for (int i = 0; i < 3; i++) v.air[i] = day.fog[i] * ((1 - v.light) * pic.sky);
        row_draw(k, &v);
        room_on_wall(k);
        trail_draw(k);
    }
    if (!near) return;
    if (!he_is_drawn) {
        while (next < prop_count && props[next].z >= pic.z) prop_draw_before(&props[next++]);
        clawd_draw();
    }
    while (next < prop_count) prop_draw_before(&props[next++]);        // nearer than all of the ground there is to be seen
    if (!shadow_drawn) clawd_shadow_before();
}
void vg_shapes(int near) {
    if (change.on && !change.world) return;
#ifndef ESP_PLATFORM
    this_core = near;
#endif
    draw_part(near);
    vg_prims = shape_count[0] + shape_count[1];
}
