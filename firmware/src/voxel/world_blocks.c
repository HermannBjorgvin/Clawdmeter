// The blocks of one picture: which there are, how high each is just now while
// one place turns into another, and everything that shakes them. The cores
// share the rows.
#include "world_weather.h"
#include <string.h>

int vg_blocks;
Block* block_pool;
Remembered* remembered;
PagedRow* paged_rows;
Row* rows;
int row_count;
Block** row_blocks;
float place_age[N_PLACES];

static float lap_him;                  // where he is on his lap
static float his_z;                    // and how far from where the camera is when he walks there
static int light[3], damp[3];          // of the hour on the land, and what the air adds to water; of 256
static int snow_shine[3];              // and what is different where it lies white
static int moonlit;                    // of 256: how much of the moon the ice on his path has
static struct { float depth, x, k; } presses_now[MAX_PRESSES];
static struct { float depth, x, z; } thuds_now[3];
static struct { float x, up; } kicks_now[4];
static int press_count, thud_count, kick_count;
static struct { const Address* c; float x, u; } stays;      // the corner that is of both places while the one turns into the other, and how much of the new light it has

// ---- Where a block is remembered

// There is little room to spare, and the camera goes along his lane, up to a house and
// into it. So it is given out by the page: a few blocks side by side on one row of the
// ground. What was in sight in the picture before keeps its page, wherever it is now,
// and only what comes into sight takes one that is free.
#define PAGES (MAX_REMEMBERED / PAGE)
#define WANTED 0xfffe
static int paged, paged_count[2];      // which half of paged_rows is of the picture before, and how many rows each has
void blocks_moved(int z) {
    PagedRow* p = paged_rows + paged * MAX_ROWS;
    for (int i = 0; i < paged_count[paged]; i++) p[i].z += z;
}
static void pages_give(int hidden_too) {
    uint32_t taken[PAGES / 32] = {0};
    const PagedRow *was = paged_rows + paged * MAX_ROWS, *const last = was + paged_count[paged];
    paged ^= 1;
    paged_count[paged] = row_count;
    PagedRow* const now = paged_rows + paged * MAX_ROWS;
    for (int k = 0; k < row_count; k++) {
        Row* r = &rows[k];
        PagedRow* p = &now[k];
        p->z = (int16_t)r->z;
        p->size = (uint8_t)r->size;
        r->first_page = p->first = r->first >> 2;
        r->pages = p->at;
        p->count = (uint8_t)(((r->first + r->count - 1) >> 2) - p->first + 1);
        while (was < last && was->z < p->z) was++;
        const int known = was < last && was->z == p->z && was->size == p->size;
        for (int i = 0; i < p->count; i++) {
            const int from = (p->first + i) * PAGE - r->first, to = from + PAGE, old = p->first + i;
            const int seen = hidden_too || from < r->hidden || to > r->hidden_to || (from < r->inside_to && to > r->inside);
            const int page = !seen ? NO_PAGE : known && old >= was->first && old < was->first + was->count && was->at[old - was->first] != NO_PAGE ? was->at[old - was->first] : WANTED;
            if (page < WANTED) taken[page >> 5] |= 1u << (page & 31);
            p->at[i] = (uint16_t)page;
        }
    }
    int word = 0;
    for (int k = 0; k < row_count; k++)
        for (int i = 0; i < now[k].count; i++) {
            if (now[k].at[i] != WANTED) continue;
            while (word < PAGES / 32 && taken[word] == ~0u) word++;
            if (word == PAGES / 32) { now[k].at[i] = NO_PAGE; continue; }        // full: it is worked out every time
            const int bit = __builtin_ctz(~taken[word]);
            taken[word] |= 1u << bit;
            now[k].at[i] = (uint16_t)(word * 32 + bit);
        }
}

// ---- What this picture needs

float ground_begins;
static inline int at_most(int v, int most) { return v > most ? most : v; }
static void these(const Row* r, int from, int to, uint8_t* first, uint8_t* end) {
    from = clamp_int(from - r->first, 0, r->count);
    *first = (uint8_t)from;
    *end = (uint8_t)clamp_int(to - r->first, from, r->count);
}
void blocks_layout(void) {
    const float under = glass.bottom - pic.horizon;        // of the horizon there is so much ground
    const float nearest = way_in.on ? 8 : !change.on ? glass.focal * pic.cam_h / under : under < 1 ? 380 : clampf(glass.focal * pic.cam_h / under, 12, 380);      // the walls of a hall are seen over the edge of the ground
    // While he is on his lane it begins with a whole row, and one sees the front of what stands higher. When
    // the camera goes after him that edge moves out under the glass, or a beam comes in whole from one
    // picture to the next. At sea there are only waves there, and no time for more of them.
    const float still = glass.focal * CAMERA_H / (glass.bottom - glass.horizon_home);
    const float out = change.on ? 0 : ease(fabsf(pic.cam_z) * (1 / 8.0f)) * (1 - pic.afloat) * (4 / CAMERA_H);
    ground_begins = way_in.on ? 8 : fmaxf(floor_int(still / 4) * 4 + (nearest - still) - out * still, 8);
    int z = floor_int((ground_begins + pic.cam_z) / 4) * 4, used = 0;
    float grows_from, grows_to;
    int grows_near, grows_back;
    const Stage* const home = stage_of(PLACE_HOME);
    const int grows = home && gate_grows(pic.cam_x + home->base, &grows_from, &grows_to, &grows_near, &grows_back);
    row_count = 0;
    his_z = pic.z + pic.cam_z;
    while (z - pic.cam_z < FAR_Z && row_count < MAX_ROWS) {
        // Bigger blocks further out, from where their grid has a line.
        int size = z - pic.cam_z >= glass.coarse_z[1] && !(z & 15) ? 16 : z - pic.cam_z >= glass.coarse_z[0] && !(z & 7) ? 8 : 4;
        if (row_count && rows[row_count - 1].size > size) size = rows[row_count - 1].size;
        Row* r = &rows[row_count];
        r->near_z = z - pic.cam_z;
        r->far_z = r->near_z + size;
        r->size = size;
        r->z = z;
        const float half = ((glass.right - glass.left) / 2 + 4) * r->far_z / glass.focal;
        const int last = floor_int((pic.cam_x + half) / size);
        r->first = floor_int((pic.cam_x - half) / size);
        r->count = last - r->first + 1 > MAX_ROW_BLOCKS ? MAX_ROW_BLOCKS : last - r->first + 1;
        if (used + r->count > MAX_BLOCKS) break;
        r->hidden = r->hidden_to = r->inside = r->inside_to = r->grows = r->grows_to = r->learns = 0;
        if (grows && z - LANE_Z - home->z < grows_back && z + size - LANE_Z - home->z > grows_near) these(r, floor_int((grows_from - home->base) / size), floor_int((grows_to - home->base) / size) + 1, &r->grows, &r->grows_to);
        if (house_covers.z > 0 && r->near_z > house_covers.z + 1) {              // whole ones
            const float k0 = r->near_z / house_covers.z, k1 = r->far_z / house_covers.z, left = house_covers.left + .3f - pic.cam_x, right = house_covers.right - .3f - pic.cam_x;
            these(r, floor_int((pic.cam_x + (left > 0 ? left * k1 : left * k0)) / size) + 1, floor_int((pic.cam_x + (right > 0 ? right * k0 : right * k1)) / size), &r->hidden, &r->hidden_to);
        }
        if (way_in.on && r->near_z >= way_in.z - .01f && (way_in.z < 5 || way_in.foot + way_in.top > 0)) {      // once the front is down there is only the land. And a little more than one sees through the door, which the wall hides
            const float k0 = r->near_z / way_in.z, k1 = r->far_z / way_in.z, left = way_in.x + way_in.left - .1f - pic.cam_x, right = way_in.x + way_in.right + .1f - pic.cam_x;
            if (way_in.z < 5) r->inside_to = r->count;
            else these(r, floor_int((pic.cam_x + fminf(left * k0, left * k1)) / size), floor_int((pic.cam_x + fmaxf(right * k0, right * k1)) / size) + 1, &r->inside, &r->inside_to);
        }
        row_blocks[row_count++] = &block_pool[used];
        used += r->count;
        r->moves = 0;
        if (beside.on) r->line = floor_int(beside_line(z + size * .5f - LANE_Z) / size + .5f);
        for (int i = 0; i < MAX_STAGES; i++) {
            if (!stage_there(i)) continue;
            const int16_t* moves = PLACES[stages[i].place].moves;
            const float middle = z + size * .5f - LANE_Z - stages[i].z;
            r->moves |= (middle >= moves[0] && middle < moves[1]) << i;
            if (stage_count > 1) r->stands[i] = i + 1 < stage_count && stages[i + 1].spreads ? 1 : stage_standing(i, 0, z + size * .5f);
            if (PLACES[stages[i].place].flood) {
                float lit[3];
                flood_light(stages[i].place, middle, lit);
                for (int c = 0; c < 3; c++) r->flood[i][c] = (int16_t)(lit[c] * 256);
            }
        }
        z += size;
    }
    // As soon as anything happens there what is behind a house is needed too, and all of it at once
    // would take one picture too long. So while he is on his lane one row of it is learned at a time.
    static int learning;
    const int on_his_lane = pic.cam_z == 0 && !way_in.on;
    if (++learning >= row_count) learning = 0;
    if (on_his_lane && row_count) rows[learning].learns = 1;
    pages_give(on_his_lane);
    vg_blocks = used;
    stays.c = stage_count > 1 ? same_gate(stage_top() - 1, stage_top(), &stays.x) : 0;
    stays.u = ease((pic.ms - stage_top()->t0) * (1 / 700.0f));
    lap_him = pic.x;
    if (home) lap_him = pic.x + home->base;
    for (int i = 0; i < 3; i++) {
        light[i] = (int)(day.tint[i] * 256);
        snow_shine[i] = (int)(weather.tint[i] * 256) - light[i];
        damp[i] = (int)(day.fog[i] * .55f);
    }
    moonlit = (int)(day.night * 256);
}

static void dance_floor(void) {
    const float f = clampf((pic.ms - beat.t0) / (beat.t1 - beat.t0), 0, 1);
    beat.pattern = beat.count / 2;
    beat.cross = ease(((beat.count & 1) * .5f + f * .5f) / .6f);
    beat.pulse = .5f + .5f * sine(f + .25f);
}
// He has landed: the blocks around him sink by a cell in 60 ms and are back 240
// ms later. No colour, and nothing further out.
static float thud_depth(float s) { return s < 0 || s >= .30f ? 0 : s < .06f ? s / .06f : 1 - ease((s - .06f) / .24f); }
static void thud_now(float s, float x, float z) {
    const float depth = thud_depth(s);
    if (depth <= 0) return;
    thuds_now[thud_count].depth = depth;
    thuds_now[thud_count].x = x;
    thuds_now[thud_count++].z = z;
    // He goes down with them. Not at the glass, where his feet are out of the picture anyway.
    if (pic.afloat <= 0 && fabsf(pic.x - x) < 10) pic.lift -= depth * clampf(pic.z / LANE_Z * 4 - 3, 0, 1);
}
// What grows close by nods once, away from him, a little later further out.
float ground_nod(float x, float z) {
    float nod = 0;
    if (z - LANE_Z > 30) return 0;
    for (int i = 0; i < 2; i++) {
        const float dx = x - thuds[i].x, s = (pic.ms - thuds[i].t0) * .001f - fabsf(dx) * .004f;
        if (s > 0 && s < .5f && fabsf(dx) < 24) nod += (dx < 0 ? -1.2f : 1.2f) * sine(s) * (1.5f - 2 * s);
    }
    return nod;
}
void blocks_events(void) {
    dance_floor();
    for (int i = 0; i < N_PLACES; i++) place_age[i] = 99;
    for (int i = 0; i < MAX_STAGES; i++) if (stage_there(i)) place_age[stages[i].place] = (pic.ms - stages[i].t0) * .001f;

    pic.lift = pic.on_cloud + voyage_lift();
    sea_prepare();                     // the ship rides the water under its hull
    if (change.on) pic.lift *= change.ground;            // with the land it goes down to the floor
    if (change.him > 0) pic.lift += change.him_up;

    press_count = thud_count = kick_count = 0;
    for (int i = 0; i < 2; i++) thud_now((pic.ms - thuds[i].t0) * .001f, thuds[i].x, thuds[i].z);
    if (change.on && change.thud_s >= 0) thud_now(change.thud_s, change.thud_x, pic.z);
    float x[4], up[4];
    kick_count = scenes_kicks(x, up);
    for (int i = 0; i < kick_count; i++) {
        kicks_now[i].x = pic.x + lap_delta(x[i] - pic.x - stage_top()->base);
        kicks_now[i].up = up[i];
    }
    for (int i = 0; i < MAX_PRESSES; i++) {
        const float t = (pic.ms - presses[i].t0) * .001f;
        if (t < 0 || t > .6f) continue;
        const float k = 1 - t / .6f;
        presses_now[press_count].depth = 3 * k * k * fabsf(sine(t * 2.1f + .25f));
        presses_now[press_count].x = presses[i].x;
        presses_now[press_count].k = k;
        press_count++;
    }
}

// ---- One block

static inline void pack(const Look* k, Block* b) {
    b->h = k->h;
    b->r = to_byte(k->r);
    b->g = to_byte(k->g);
    b->b = to_byte(k->b);
    b->side = (to_byte(k->side_r) & 0xf8) << 8 | (to_byte(k->side_g) & 0xfc) << 3 | to_byte(k->side_b) >> 3;
    b->glow = to_byte(k->glow * 128);
    b->kind = k->kind;
    b->full = k->full ? k->full : to_byte(k->h);
}

// In light of so much red, green and blue, of 256.
static inline void lit_by(Block* b, int r, int g, int bl) {
    b->r = at_most(b->r * r >> 8, 255);
    b->g = at_most(b->g * g >> 8, 255);
    b->b = at_most(b->b * bl >> 8, 255);
    const int sr = (b->side >> 11) * r >> 8, sg = ((b->side >> 5) & 63) * g >> 8, sb = (b->side & 31) * bl >> 8;
    b->side = at_most(sr, 31) << 11 | at_most(sg, 63) << 5 | at_most(sb, 31);
}
#define SNOWED 0x80                    // of a remembered kind: its snow is on it
// The land in the light of the hour, and of the lamps. Water plays with it.
static inline void light_of_day(Block* b, int white, float x, float z, int ix, int iz) {
    const int kind = block_kind(b);
    int shines = 0;
    if (kind == K_WET || (kind == K_PUDDLE && !(b->kind & SNOWED))) {
        const int col = lap_column(ix), glint = rand01(col, iz, (int)(pic.ms * .0011f + rand01(col, iz, 5) * 3)) > .78f, m = glint ? 363 : 256;
        b->r = at_most(((b->r * 141 >> 8) + damp[0]) * m >> 8, 255);
        b->g = at_most(((b->g * 159 >> 8) + damp[1]) * m >> 8, 255);
        b->b = at_most(((b->b * 179 >> 8) + damp[2]) * m >> 8, 255);
        if (kind == K_PUDDLE && weather.ice) shines = ice_on(b, lap_delta(x - lap_him), z, ix, iz) * moonlit >> 8;
    }
    int r = light[0] + shines, g = light[1] + shines, bl = light[2] + shines;
    if (white) {
        r += snow_shine[0] * white >> 8;
        g += snow_shine[1] * white >> 8;
        bl += snow_shine[2] * white >> 8;
    }
    if (lamp_count) {
        float lamp[3] = {0, 0, 0};
        lamp_light(x, z, lamp);
        if (lamp[0] > 0) {
            r += (int)(lamp[0] * 256);
            g += (int)(lamp[1] * 256);
            bl += (int)(lamp[2] * 256);
        }
    }
    lit_by(b, r, g, bl);
}

// What is tall away from home gets it on its top only: its front is a wall.
static inline void snow_comes(const Stage* s, Block* b, int white, float z, int ix, int iz) {
    const uint16_t wall = b->side;
    snow_on(b, white, z, ix, iz);
    if (s->place != PLACE_HOME && b->h > 3) b->side = wall;
}
static inline uint32_t check_of(uint32_t key, const Block* b) {
    uint32_t w[3];
    _Static_assert(sizeof(w) == sizeof(*b), "a block is three words");
    memcpy(w, b, sizeof(w));
    return ((((key ^ w[0]) * 0x9E3779B1u) ^ w[1]) * 0x85EBCA6Bu ^ w[2]) * 0xC2B2AE35u;
}
// A block that isn't remembered yet, or that has turned all white: from now on
// it is remembered like that. Seldom, so it stays out of the way.
static __attribute__((noinline)) void remember(const Stage* s, Remembered* m, uint32_t key, int known, float x, float z, int ix, int iz, Block* b) {     // m: 0 if not
    if (!known) {
        Look k;
        ground_at(s, x, z, &k);
        pack(&k, b);
        float lx;
        if (s->place == PLACE_RACE && circuit.on && track_land(x, z, &lx)) b->glow = snow_order(lx, z, floor_int(lx / 4), iz, &k);
        // Nothing where it snows glows: what is remembered there instead is its turn to be white. Also while
        // nothing lies, or the first flake would have all of them worked out again in one picture.
        else if (PLACES[s->place].snows) {
            const int gate = s->place == PLACE_HOME && z < GATES_BACK && k.kind != K_PUDDLE ? gate_snow(x - HOME_LAP * floor_int(x / HOME_LAP), z) : -1;
            b->glow = k.kind == K_LIGHT && of_light(s->place) ? 0 : gate >= 0 ? gate : s->place == PLACE_HOME ? snow_order(x, z, ix, iz, &k) : snow_there(s->place, z, gate_of(s->place) ? floor_int(from_gate(s, x) / 4) : ix, iz);
        }
    }
    if (PLACES[s->place].snows && snow_lies(b->glow) == 256) {
        snow_comes(s, b, 256, z, ix, iz);
        b->kind |= SNOWED;
    }
    if (!m) return;
    m->block = *b;
    m->check = check_of(key, b);
}
static __attribute__((noinline)) void snow_now(const Stage* s, Block* b, int white, float z, int ix, int iz) {
    if (white < 256) snow_comes(s, b, white, z, ix, iz);
}
// Block i of a row, as this stage has it. What stands still is remembered from
// picture to picture. Both cores read and write it, now and then the same one
// at the same time: then the check fits neither, and it is worked out again.
// A place that goes leaves its room to the one that comes.
static void block_of_stage(int stage, int i, const Row* r, Remembered* m, int goes, Block* b) {
    const Stage* s = &stages[stage];
    const int size = r->size, row_z = r->z - s->z;
    const float x = i * size + size * .5f + s->base, z = row_z + size * .5f - LANE_Z;
    float lx = 0;
    const float line = s->place == PLACE_RACE && circuit.on ? track_line(x, z) : NEVER;
    const int land = line < TRACK_REACHES && track_land(x, z, &lx);         // it is his land still, and lies as still
    if (r->moves >> stage & 1 && !land) {
        Look k;
        ground_at(s, x, z, &k);
        pack(&k, b);
        if (PLACES[s->place].flood && !(k.kind == K_LIGHT && of_light(s->place))) lit_by(b, r->flood[stage][0], r->flood[stage][1], r->flood[stage][2]);
        b->kind |= stage << 4;
        return;
    }
    const int ix = (i * size + s->base) / 4, iz = (row_z - LANE_Z) / 4, home = s->place == PLACE_HOME, snows = PLACES[s->place].snows;
    _Static_assert(N_PLACES <= 16, "four bits of the key are the place");
    const uint32_t key = ((uint32_t)(ix + 8000) << 15 ^ (uint32_t)((row_z / 4) & 511) << 6 ^ (uint32_t)((size >> 3) << 4) ^ (uint32_t)s->place) | 1u << 30 | (uint32_t)((home && port.on) || land) << 31;       // beside a quay another ground is remembered
    int known = 0, white = 0;
    if (m) {
        const Remembered was = *m;
        known = was.check == check_of(key, &was.block) && !(home && i - r->first < r->grows_to && i - r->first >= r->grows);
        if (known) *b = was.block;
    }
    if (snows && known) {
        white = snow_lies(b->glow);
        if (white < 256 && b->kind & SNOWED) known = 0;        // it thaws, and what was under it?
    }
    if (!known || (white == 256 && !(b->kind & SNOWED))) {
        remember(s, goes ? 0 : m, key, known, x, z, ix, iz, b);
        if (snows) white = snow_lies(b->glow);
    }
    if (snows) {
        b->glow = 0;
        b->kind &= 15;
        if (white) snow_now(s, b, white, z, ix, iz);
    }
    if (home) light_of_day(b, on_lane(block_kind(b), white), x, z, ix, row_z / 4);
    else if (PLACES[s->place].flood && !(block_kind(b) == K_LIGHT && of_light(s->place))) {
        const int shine = (int)(white * (1 - day.night));        // it is as white as at home, but where a lamp shines on it
        Block own = *b;
        lit_by(b, r->flood[stage][0] + (snow_shine[0] * shine >> 8), r->flood[stage][1] + (snow_shine[1] * shine >> 8), r->flood[stage][2] + (snow_shine[2] * shine >> 8));
        if (line < TRACK_REACHES) {    // out of the light of his lap into that of the track
            const int q = (int)(ease(line * (1.0f / TRACK_REACHES)) * 256);
            light_of_day(&own, land ? on_lane(block_kind(&own), white) : white, x + (x - circuit.from < TRACK_REACHES + 130 ? circuit.home_in : circuit.home_out), z, land ? floor_int(lx / 4) : ix, row_z / 4);
            b->r = own.r + ((b->r - own.r) * q >> 8);
            b->g = own.g + ((b->g - own.g) * q >> 8);
            b->b = own.b + ((b->b - own.b) * q >> 8);
            const int r0 = own.side >> 11, g0 = own.side >> 5 & 63, b0 = own.side & 31, r1 = b->side >> 11, g1 = b->side >> 5 & 63, b1 = b->side & 31;
            b->side = (r0 + ((r1 - r0) * q >> 8)) << 11 | (g0 + ((g1 - g0) * q >> 8)) << 5 | (b0 + ((b1 - b0) * q >> 8));
        }
    } else if (PLACES[s->place].lit && (b->r | b->g | b->b)) {      // behind its walls it is dark
        float rgb[3];
        PLACES[s->place].lit(s, x, z, rgb);
        lit_by(b, (int)(rgb[0] * 256), (int)(rgb[1] * 256), (int)(rgb[2] * 256));
    }
    b->kind |= stage << 4;
}

static inline void tint(Block* b, int red, int green, int blue, float k, float glow) {
    const int q = (int)(k * 256);
    b->r += (red - b->r) * q >> 8;
    b->g += (green - b->g) * q >> 8;
    b->b += (blue - b->b) * q >> 8;
    b->glow = at_most(b->glow + (int)(glow * 128), 255);
}
// Under the glass, on this row: where the land comes up from. That is under the
// lowest the window reaches (home_window), also when it no longer does.
static inline float under_glass(float z) { return pic.cam_h - (layout.bar_y[1] - glass.dy - pic.horizon) * z / glass.focal - 1; }

// ---- One place turns into another (the rule: above stage_over() in world_internal.h)

#define FLAT 3                         // higher than that is tall
// So much of what is tall there is left, 0 to 1. Clouds hang in the air: they shrink there.
static inline void lower(Block* b, float left) {
    const int kind = block_kind(b);
    if (left >= 1 || is_gone(b->h)) return;
    if (kind == K_CLOUD) {
        b->h = left < .05f ? NOTHING_THERE : CLOUDS_H + (b->h - CLOUDS_H) * left;
        b->full *= left;
    } else if (b->h > FLAT && kind != K_DECK) b->h = FLAT + (b->h - FLAT) * left;
}
// Where the next place has no ground, the old one falls away under him: its end
// comes towards him down the glass at an even speed. Seconds after the next has
// begun to come, for what is z from the camera, and how long each block falls.
#define FALLS .30f
#define COMES_UP 40                    // from so far below comes what rises out of the empty air, a cloud or the ground
static inline float falls_at(float z) { return .24f + .66f * fminf(rows[0].far_z / z, 1); }

// The same when the place itself is left. Towers and racks stand all the way to
// the horizon, and what is on a front has no air before it: down there they would
// be a black line. Once they are down they are ground.
static inline void leaves(Block* b, float left) {
    lower(b, left);
    if (left < .12f && (block_kind(b) == K_TOWER || block_kind(b) == K_RACK) && !light_block(b)) b->kind &= 0xf0;
}

// Behind the walls of a room there is only the dark (Place.walls). It needs no
// wave to go: once the walls are down the new land comes into it at once, from
// there outwards, or it would stand there black under a sky that is lit already.
// How far it has come up, below 0 not at all.
#define INTO_DARK 1500                 // cells a second
static inline float comes_into_dark(const Stage* next, float x, float z) {
    const float dx = x - next->x, dz = z - LANE_Z, t = (pic.ms - next->t0) * .001f - LEFT - (sqrtf(dx * dx + dz * dz) - 48) * (1.0f / INTO_DARK);
    return t < 0 ? -1 : .42f + t / next->dur;
}
static inline int in_dark(int stage, float x, float z) { return behind_walls(&stages[stage], x + stages[stage].base, z - LANE_Z); }

// Where a block is on the way from one place to the next: which stage it is of,
// how far that one has come up there (u, from .42 on; before that the old one
// sinks), and how far the old one has fallen away for it (falls). Below 0: not at all.
typedef struct { int stage; float u, falls; } Turn;
#define LATE .10f                      // seconds, at most: no two blocks go together
static inline int lights_up(int stage) { return stage > 0 && (of_light(stages[stage].place) || of_light(stages[stage - 1].place)); }
static Turn turn_at(float x, float z) {
    Turn t = {stage_count - 1, -1, -1};
    for (; t.stage > 0; t.stage--) {
        const Stage* s = &stages[t.stage];
        const float dx = x - s->from_x, dz = z - s->from_z, age = (pic.ms - s->t0) * .001f, ax = fabsf(dx), az = fabsf(dz);
        if (!PLACES[s->place].open) {  // most are well before the wave or well behind it: that is seen without the root
            if (age * s->speed <= (ax > az ? ax : az)) continue;
            if ((age - LATE - s->dur) * s->speed >= ax + az) break;
        }
        const float since = age - (lights_up(t.stage) ? .02f : LATE) * rand01(floor_int(x), floor_int(z), 70);
        float on = since - sqrtf(dx * dx + dz * dz) / s->speed;
        if (PLACES[s->place].open) {
            const float falls = (since - falls_at(z)) * (1 / FALLS);
            if (falls <= 0) continue;
            if (falls < 1) { t.falls = falls; break; }
            on = fmaxf(fminf(on, (falls - 1) * FALLS + .42f * s->dur), 0);         // only when it is gone a cloud comes up there
        } else if (on <= 0) continue;
        if (on < s->dur) t.u = on / s->dur;
        break;
    }
    return t;
}
// A room behind a door.
static int block_through(int n, int i, const Row* r, Remembered* m, Block* b) {
    if (n >= r->inside && n < r->inside_to) {
        block_of_stage(stage_count - 1, i, r, m, 0, b);
        if (way_in.z >= 5) b->h = fminf(b->h, pic.cam_h + (way_in.roof - pic.cam_h) * r->near_z / way_in.z);        // nor is anything of it over the roof
    } else if (n >= r->hidden && n < r->hidden_to) *b = (Block){.h = NOTHING_THERE};
    else block_of_stage(0, i, r, m, 0, b);
    return 0;
}
static inline int between(int a, int b, int u) { return a + ((b - a) * u >> 8); }
// It is of both: it stays where it is.
static __attribute__((noinline)) void block_stays(int i, const Row* r, Remembered* m, Block* b) {
    Block old;
    const int u = (int)(stays.u * 256);
    block_of_stage(stage_count - 1, i, r, m, 0, b);
    if (u >= 256) return;
    block_of_stage(stage_count - 2, i, r, m, 1, &old);
    b->r = between(old.r, b->r, u);
    b->g = between(old.g, b->g, u);
    b->b = between(old.b, b->b, u);
    b->side = between(old.side >> 11, b->side >> 11, u) << 11 | between(old.side >> 5 & 63, b->side >> 5 & 63, u) << 5 | between(old.side & 31, b->side & 31, u);
}
// While there is more than one place. Is it of the sea, and still?
static void line_of_light(int stage, float u, Block* b) {
    if (!lights_up(stage)) return;
    if (is_gone(b->h)) return;
    // Bright where it is, and behind it the ground is still aglow.
    const float line = u < .42f ? 1 - (.42f - u) * (1 / .06f) : 1 - (u - .42f) * (1 / .07f), after = u < .42f ? 0 : .30f * (1 - (u - .42f) * (1 / .58f)), k = fmaxf(fminf(line * 1.6f, 1), after);
    if (k <= 0) return;
    tint(b, 150, 250, 255, k, k * .3f);
    const int q = (int)(k * 256);
    b->side = between(b->side >> 11, 14, q) << 11 | between(b->side >> 5 & 63, 56, q) << 5 | between(b->side & 31, 31, q);
}
#define SINKS_TO (-6.0f)               // of his town's: between the two each is so low, and neither has to know the other
static int block_turns(int i, const Row* r, Remembered* m, float x, float z, Block* b) {
    if (stays.c && x > stays.x + stays.c->laid.left && x < stays.x + stays.c->laid.right && z - LANE_Z < stays.c->laid.back && gate_laid(stays.c, x - stays.x, z - LANE_Z) &&
        !puddle_lies(stays.c->x + x - stays.x, z - LANE_Z)) {          // that is of his lap alone: it goes and comes like the land round the corner
        block_stays(i, r, m, b);
        return 0;
    }
    Turn t = turn_at(x, z);
    Block old;
    if (t.falls > 0) t.stage--;
    if (t.u >= 0 && stages[t.stage].spreads) {
        const int comes = t.u >= .42f;
        const float low = lights_up(t.stage) ? 0 : SINKS_TO;
        block_of_stage(t.stage - !comes, i, r, m, 0, b);
        if (comes) {
            b->h = fminf(low + (b->h - low) * overshoot((t.u - .42f) / .58f), b->h + 2);
            leaves(b, r->stands[t.stage]);
        } else {
            leaves(b, 1 - ease(t.u * stages[t.stage].dur * (1 / GOES)));
            b->h += (low - b->h) * (t.u / .42f) * (t.u / .42f);
        }
        line_of_light(t.stage, t.u, b);
        return 0;
    }
    const int air = t.u >= 0 && PLACES[stages[t.stage].place].open;              // the old one is gone already
    if (air && t.u < .42f) {
        *b = (Block){.h = NOTHING_THERE, .kind = t.stage << 4};
        return 0;
    }
    const int under = t.u >= 0 ? t.stage - 1 : t.stage;                         // the one that goes, or that is still there
    if (air) old = (Block){.h = NOTHING_THERE, .r = 1};
    else if (under < stage_count - 1 && in_dark(under, x, z)) {
        const Stage* next = &stages[under + 1];
        old = (Block){.kind = under << 4};
        t.u = fmaxf(t.u, fminf(comes_into_dark(next, x, z), 1));
        t.stage = under + 1;
        if (t.u < 0) {
            // What will come is worked out while the walls still stand, a few blocks
            // in every picture: all of it at once would take one picture too long.
            if (!PLACES[next->place].open && (pic.ms - next->t0) * .001f > LEFT * rand01(i, r->z, 72)) block_of_stage(under + 1, i, r, m, 0, b);
            *b = old;
            if (t.falls > 0) b->h -= 60 * t.falls * t.falls;
            return 0;
        }
    } else if (t.u >= 0) {
        block_of_stage(under, i, r, m, 1, &old);
        leaves(&old, r->stands[under]);
    } else {
        block_of_stage(under, i, r, m, 0, b);
        leaves(b, r->stands[under]);
        if (t.falls > 0) b->h -= 60 * t.falls * t.falls;
        return stages[under].place == PLACE_SEA;
    }
    const int none = PLACES[stages[t.stage].place].open || is_gone(old.h);       // there is nothing to sink
    if (t.u < .42f) {
        const float w = t.u / .42f;
        block_of_stage(t.stage, i, r, m, 0, b);
        const float low = fminf(old.h, b->h) - 6;
        *b = old;
        b->h = none ? NOTHING_THERE : old.h + (low - old.h) * w * w;
        return 0;
    }
    block_of_stage(t.stage, i, r, m, 0, b);
    if (!is_gone(b->h)) {
        const float low = none ? b->h - COMES_UP : fminf(old.h, b->h) - 6;
        b->h = fminf(low + (b->h - low) * overshoot((t.u - .42f) / .58f), b->h + 2);
    }
    if (t.stage < stage_count - 1) leaves(b, r->stands[t.stage]);      // he is off again already
    return 0;
}

// Number n of its row. turns: there is more than one place.
static inline __attribute__((always_inline)) void block(int n, const Row* r, Block* b, const int turns) {
    const int i = r->first + n, size = r->size, row_z = r->z, page = r->pages[(i >> 2) - r->first_page];
    Remembered* const m = page == NO_PAGE ? 0 : &remembered[page * PAGE + (i & 3)];
    if (!turns && n >= r->hidden && n < r->hidden_to) {
        if (r->learns) block_of_stage(0, i, r, m, 0, b);
        *b = (Block){.h = NOTHING_THERE};
        return;
    }
    const float x = i * size + size * .5f, z = row_z + size * .5f;
    const float risen = change.on ? change_risen(x, z) : 1;
    if (risen <= 0) {
        memset(b, 0, sizeof(*b));
        b->h = GONE;
        return;
    }
    int sea = stages[0].place == PLACE_SEA;
    int land = 0;                      // it is beside the water, and holds nothing
    if (turns && beside.on && stage_count == 1) {
        const int stage = (i >= r->line) == beside.right ? NEIGHBOUR : 0;
        block_of_stage(stage, i, r, m, 0, b);
        sea = stages[stage].place == PLACE_SEA;
        land = !sea;
    } else if (turns) sea = way_in.on ? block_through(n, i, r, m, b) : block_turns(i, r, m, x, z, b);
    else block_of_stage(0, i, r, m, 0, b);
    if (change.sinks > 0) lower(b, change_stands(x - change.wave_x));
    if (pic.afloat > 0 && !land && fabsf(x - pic.x) < HULL_REACH) sea_hold(b, x, z, !sea);
    for (int j = 0; j < press_count; j++) {
        if (fabsf(x - presses_now[j].x) < 6 && fabsf(z - his_z) < 5) {
            b->h -= presses_now[j].depth;
            tint(b, 255, 120, 66, .9f * presses_now[j].k, .5f * presses_now[j].k);
        }
    }
    for (int j = 0; j < thud_count; j++)
        if (fabsf(x - thuds_now[j].x) < 10 && fabsf(z - thuds_now[j].z) < 5 && block_kind(b) != K_DECK) b->h -= thuds_now[j].depth;
    for (int j = 0; j < kick_count; j++)
        if (fabsf(x - kicks_now[j].x) < size * .5f && fabsf(z - his_z) < 5) b->h += kicks_now[j].up;
    if (risen < 1 && !is_gone(b->h) && change.wave.tiled > 0) b->h *= overshoot((risen - change.wave.tiled) / (1 - change.wave.tiled));      // its tile first (world_draw.c)
    else if (risen < 1 && !is_gone(b->h)) {
        const float from = under_glass(z), h = from + (b->h - from) * overshoot(risen);
        b->h = from < b->h && h > b->h + 2 ? b->h + 2 : h;
    }
}

// ---- Shared out: each core takes the next row that nobody has

static volatile int next_row;
static int last_row;
void blocks_share_reset(int from, int to) {
    next_row = from;
    last_row = to;
}
// By itself, or what is only for a change of place would cost him something at home as well.
static inline __attribute__((always_inline)) void row(int k, const int turns) {
    const Row* r = &rows[k];
    for (int i = 0; i < r->count; i++) block(i, r, &row_blocks[k][i], turns);
}
static void __attribute__((noinline)) row_turns(int k) { row(k, 1); }
void IRAM_ATTR vg_blocks_share(void) {
    int k;
    while ((k = __atomic_fetch_add(&next_row, 1, __ATOMIC_RELAXED)) < last_row) {
        if (stage_count > 1 || beside.on) row_turns(k);
        else row(k, 0);
    }
}
