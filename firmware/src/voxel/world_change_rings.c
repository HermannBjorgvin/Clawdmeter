// The change between the meters and the world on a round glass. The rings, the
// clock in their opening, the spinner and Clawd are the same on both sides, so
// nothing of them moves: he turns to go, the land comes up out of the tiles of
// the floor (world_floor.c), from his feet outwards, and the numbers go into the rings that say the same. On the way back the
// farthest land goes first; he ends his stride, or his act, and turns to you.
//
// Every part of the world has its own way there and back (WAYS). The lettering
// goes on springs (RING): each piece sets out with the tap and straight for its
// place, and goes back from wherever it is when somebody taps again.
#include "world_change.h"
#include <stdio.h>
#include <string.h>

// ---- The tables. Seconds since the tap, pixels, and cells of his.

static const struct Way { Span out, back; }
    LETTERS = {{0, .92f}, {.14f, 1.06f}},
    GLOW = {{.70f, 1.80f}, {0, .70f}},
    STARS = {{.90f, 1.90f}, {0, .56f}},
    ORB = {{.70f, 2.00f}, {0, .56f}},                 // back: it is down from where the numbers stand before they are there
    DIM = {{.60f, 1.20f}, {.10f, .60f}},
    DARK = {{0, .30f}, {.78f, 1.08f}},               // the colour of the panel, from the theme's to black
    SOLID = {{0, .13f}, {0, .13f}},                  // he is flat on the meters; back: with the last of the land
    SOFT = {{0, .15f}, {0, .15f}},                   // from the land that goes to the land that comes
    TALL = {{0, .30f}, {0, SINK + SINK_LATER}};      // what stands on it, on the way back: before the land goes
static const float RISES = 3, SETS = 1.3f;            // the sun: how softly it arrives, and sets off
static const float END = 2.05f, BACK = 1.08f;
// The land: how fast its edge runs outwards, over how many cells it comes up,
// and by how much one block may be later than the next.
static const float REACH = 150, BAND[2] = {78, 45}, UNEVEN[2] = {13, 7.5f}, DEPTH = .55f, CALM = 30;
static const float TILED = .3f;        // for so much of its way up a block is flat, a part of its tile
static const Span FLOOR = {170, 290};  // when the land has come so far, nothing of the floor is seen any more: it is gone before he comes to a hole in it
static const float RECEDES = 190, SOONER = .9f;       // on the way back its edge comes in so fast, and faster far out: all of it is gone in 1.05 s
// The lettering. LETTERS is only its clock: s, the seconds it has been on its
// way out. Each piece has a spring (world_change.h) of that response, and they
// all set out with the tap. home: on the way back it sets out when s is below
// that, on a spring of response_home; s itself begins to run .14 s after the tap.
//   what goes    draws in where it stands: the titles, the lines under the
//                numbers, the battery
//   the numbers  swing out to their ring and towards the end of its fill, and
//                get smaller on the way: the ring says it from now on
static const struct Ring { float response, home, response_home; } RING[RING_COUNT] = {
    [RING_GOES] = {.20f, .74f, .30f},
    [RING_NUMBERS] = {.26f, .70f, .34f},
};
static const float SWINGS = 1.0f;     // so far the numbers go along their ring at most, a sixth of the way round
#define ALL_ROUND 6.2831853f
static const Span SWING = {.78f, 1};   // and only when they are out at it
static const float TURN = 2.3f;       // how soon they are out there: 1 is the straight way
#define TRAVEL .92f
static const float PRINTS = .18f;     // seconds in which the lines under the numbers grow
// Him.
static const float TURNED = .10f, STANDS_STILL = .25f, FACES = .20f, RESTS = .35f;       // he has turned to go; the last drawing of his walk; he turns to you; and the camera comes to rest on him
static const float HURRIES = 2.6f;     // tapped home in the middle of an act: so much faster he plays the rest of it
static const float SOON = 2.4f;        // and on the way out, so fast that it takes no more seconds than this
#define AT_HOME 64                     // there on his lap, and on his tile as he stood on it, he sets out: by the lamp at his gate, with a walk of five seconds ahead

enum { STANDS, BUSY, GETS_READY, WALKS, HALTS };
static inline Rings* me(void) { return &show->rings; }
static inline int on_the_way_out(void) { return show->dir > 0 && !me()->at_sea; }

// ---- What goes there and back

static void track(Track* k, const struct Way* w, int dir, float t, float d) {
    const Span s = dir > 0 ? w->out : w->back;
    const float full = dir / (s.b - s.a), most = 12.5f * fabsf(full) * d;
    const int far_end = dir > 0 ? k->p <= 0 : k->p >= 1;
    if (far_end && t < s.a) return;
    k->v = far_end ? full : k->v + clampf(full - k->v, -most, most);          // half way it turns softly
    k->p = clampf(k->p + k->v * d, 0, 1);
    if (dir > 0 ? k->p >= 1 : k->p <= 0) k->v = 0;
}
static inline float part(int i) { return clampf(me()->go[i].p, 0, 1); }
static void springs_step(float d) {
    const float s = me()->letters.p * TRAVEL;
    for (int i = 0; i < RING_COUNT; i++) {
        const struct Ring* g = &RING[i];
        if (show->dir > 0) spring_step(&me()->go[i], 1, g->response, 1, d);
        else spring_step(&me()->go[i], s >= g->home, g->response_home, 1, d);
    }
}
static int springs_rest(int world) {
    for (int i = 0; i < RING_COUNT; i++) if (me()->go[i].p != world) return 0;
    return 1;
}
static inline float band(void) { return mixf(BAND[0], BAND[1], me()->soft.p); }
static inline float uneven(void) { return mixf(UNEVEN[0], UNEVEN[1], me()->soft.p); }
// So far the last block has come up, too.
static float all_of_it(void) {
    const float across = (glass.hole + 4) * FAR_Z / glass.focal, away = (FAR_Z - LANE_Z) * DEPTH;
    return sqrtf(across * across + away * away) + band() + uneven();
}
// He was out at sea and has no boat any more: the rest of the water goes, and what comes is his home.
static void comes_home(void) {
    Rings* r = me();
    if (r->reach > 0 || r->state == WALKS) return;
    const float by = AT_HOME + floor_at() - floor_near(r->at);
    player_home(AT_HOME);
    r->at += by;
    r->at_from += by;
    show->cam += by;
    r->at_sea = 0;
}
static void land_step(float d) {
    Rings* r = me();
    if (r->at_sea) comes_home();
    // The last of it goes home in the same picture as the lettering, or sooner if there is less of it to go.
    const float left = r->letters.p * (LETTERS.back.b - LETTERS.back.a) + (r->letters.p >= 1 ? fmaxf(LETTERS.back.a - r->t, 0) : 0), takes = logf(1 + SOONER * r->reach / RECEDES) / SOONER;
    const float all = all_of_it(), slower = left > takes && !r->at_sea ? takes / left : 1, full = on_the_way_out() ? REACH : -(RECEDES + SOONER * r->reach) * slower, most = 12.5f * fabsf(full) * d;
    if (r->reach <= 0 || r->reach >= all || r->speed * full > 0) r->speed = full;
    r->speed += clampf(full - r->speed, -most, most);
    r->reach = clampf(r->reach + r->speed * d, 0, all);
}

// ---- Him

static void goes_on(int state) {
    me()->state = state;
    me()->s = me()->s_from = 0;
    me()->turn_from = me()->turn;
    me()->from = me()->x;
}
// He stands in his boat at sea. It goes down with him, and comes up with him again.
static inline int in_boat(void) { return player.act == ACT_HAIL && voyage_sails(); }
static inline int can_stand(void) { return me()->reach >= (in_boat() ? LASTS : band()); }
// He is where he is, and the camera comes to him. On the way both go the few
// cells to where he can stand on the floor.
static void rests(void) {
    me()->at_from = me()->at;
    me()->aside = floor_near(me()->at) - me()->at;
    goes_on(HALTS);
}
static void halts(int stride) {
    Rings* r = me();
    r->at = player_x(world_now());
    r->x = r->at - show->cam;
    r->turn = follow.turn;
    r->mirrored = stride && KEYS[player.key].flags & KEY_MIRRORED;
    if (player_deep(world_now()) > 0) door_waits(r->at);
    else if (calling() && !in_boat()) player_place(r->at);   // he was only about to
    player_held = 1;
    rests();
    if (!stride) r->s = r->s_from = STANDS_STILL;
}
// Whatever he is doing in the world, he comes to its end: faster than usual, and
// it is over as soon as he stands as he always stands.
static inline int walks_on(int act) { return act == ACT_WALK || act == ACT_BACK; }
// On his way home from something tall: his boat's sail still stands before the
// lines under the numbers, or he leaps off it.
static inline int still_tall(void) { return me()->state == WALKS && !on_the_way_out() && KEYS[player.key].flags & KEY_TALL; }
static void leaves(void) {
    call_pending = cheer_pending = 0;
    me()->stride = -1;
    me()->s = 0;
    me()->anim = player.act;
    door_stops();
    if (player.act != ACT_WALK) {
        player.leave = 1;
        player.next = ACT_WALK;
    }
}
static void he_steps(float d) {
    Rings* r = me();
    const Key* k = &KEYS[player.key];
    r->s += d;
    switch (r->state) {
    case STANDS:
        if (on_the_way_out()) goes_on(GETS_READY);
        break;
    case BUSY:                         // he plays what he is playing to its end
        r->frame_ms += d * 1000 * (on_the_way_out() ? r->rushes : HURRIES);
        while (r->frame < show->m.act.frames && r->frame_ms >= show->m.act.holds[r->frame]) r->frame_ms -= show->m.act.holds[r->frame++];
        if (r->frame >= show->m.act.frames) goes_on(on_the_way_out() ? GETS_READY : STANDS);
        break;
    case GETS_READY:                        // no step before there is ground under it
        r->turn = toward(r->turn, in_boat() ? 0 : FRAME_SIDE[ANIM_FRAMES[ANIM_WALKING] + 1] * .01f, d / .14f);
        if (!on_the_way_out()) rests();
        else if (r->s >= TURNED && can_stand()) {
            player_held = 0;
            if (in_boat()) voyage_resumes(r->at);
            else if (player.deep > 0) player_goes_on(r->at);
            else player_place(r->at);
            follow.cam_x = show->cam;
            follow.cam_speed = 0;
            follow.turn = r->turn;
            goes_on(WALKS);
        }
        break;
    case WALKS:
        player_held = on_the_way_out() && !can_stand();     // tapped again when the land was nearly gone: his foot waits for it
        if (on_the_way_out()) break;
        if ((voyage_sails() && player.act != ACT_ROAM) || player.act == ACT_UP || player.act == ACT_AWAY) r->anim = player.act;         // he is out at sea, sits on the ice or at his abacus: it isn't over before he is ashore, or on his feet
        if (player.act != r->anim || (!walks_on(r->anim) && player_stands())) halts(0);
        else if (r->reach < band() && walks_on(r->anim)) halts(1);
        else if (walks_on(r->anim)) {
            const int frame = k->anim == ANIM_WALKING ? k->frame : -1;
            if ((r->stride == 6 && frame != 6) || (r->stride >= 0 && r->s > .6f)) halts(1);
            r->stride = frame < 0 ? 0 : frame;
        }
        break;
    case HALTS: {
        const float rest = fmaxf(RESTS, fabsf(r->from) / 40);
        r->turn = r->turn_from * (1 - ease(r->s / FACES));
        const float comes = ease((r->s - r->s_from) / rest);          // from where it is, whether he had a step to end or not
        r->x = r->from * (1 - comes);
        r->at = r->at_from + r->aside * comes;
        if (on_the_way_out()) goes_on(GETS_READY);
        else if (r->s >= fmaxf(STANDS_STILL, r->s_from + rest)) {
            r->x = r->from = r->turn = 0;
            goes_on(STANDS);
        }
        break;
    }
    }
    change.hurry = r->state == WALKS && !on_the_way_out() && !walks_on(r->anim) ? HURRIES : 0;
    if (r->state != WALKS) show->cam = r->at - r->x;
}
static void he_is_drawn(void) {
    const Rings* r = me();
    change.him = r->state == WALKS ? 0 : 1;
    change.him_x = r->x;
    change.him_up = 0;
    change.him_turn = r->turn;
    change.him_mirrored = 0;
    change.him_anim = ANIM_WALKING;
    change.him_frame = 0;
    if (r->state == BUSY) {
        change.him_anim = show->m.act.anim;
        change.him_frame = r->frame;
    } else if (r->state == GETS_READY) {
        change.him_frame = !in_boat();
        change.him_mirrored = r->turn * FRAME_SIDE[ANIM_FRAMES[ANIM_WALKING] + 1] < 0;     // he was on his way home, and turns round
    }
    else if (r->state == HALTS && r->s < STANDS_STILL) {
        change.him_frame = 7;
        change.him_mirrored = r->mirrored;
    }
}

// ---- The lettering

// In the ink of the meters on their ground, and in the clock's as far as that is black.
static uint32_t ink(uint32_t c, uint32_t on_black) { return mix_rgb(c, on_black, me()->dark.p); }
static float up(float p) { return p < 1 ? 1 - powf(1 - p, TURN) : 1; }
// Out to the side and then along the ring towards the end of the fill, smaller
// and smaller. It is never over the ring itself.
static void to_its_ring(const VgMeter* m, int ring) {
    Text t = held(text_of(&m->percent), .5f);
    t.ink = ink(t.ink, CLOCK_INK);
    const float p = part(RING_NUMBERS), left = 1 - p;
    if (left <= 0) return;
    float fill, fable, pace;
    uint32_t c[4];
    bars_look(ring, &fill, &fable, &pace, c);
    const float cap = size_of(&t), middle = cap * .5f, wide = text_width(&t) * .5f;
    const float dx = t.x - glass.w * .5f, y = t.y - middle - glass.h * .5f, end = bars_turn(clampf(fill, 0, 100));
    // The column says to which side; a number in the middle goes to the side its fill ends on.
    const int right = fabsf(dx) > 8 ? dx > 0 : end < ALL_ROUND / 2;
    const float rim = glass.hole - 3 - sqrtf(wide * wide + middle * middle) * left;
    const float x = mixf(fabsf(dx), fmaxf(sqrtf(fmaxf(rim * rim - y * y, 0)), fabsf(dx)), up(p)) * (right ? 1 : -1);
    float swing = end - atan2f(x, -y);
    swing -= ALL_ROUND * roundf(swing / ALL_ROUND);            // the short way
    swing = clampf(swing, -SWINGS, SWINGS) * ramp(p, SWING);
    const float c1 = cosf(swing), s1 = sinf(swing);
    t.x = glass.w * .5f + x * c1 - y * s1;
    t.y = glass.h * .5f + x * s1 + y * c1 + middle * left;
    t.size = cap * left;
    if (p > 0) t.snap = 0;
    if (t.size >= 3) say(t);
}
// Without a number to go stale the lines of a column aren't dimmed.
static Text column_of(const VgMeter* m, const VgLine* l) {
    Text t = text_of(l);
    t.ink = ink(t.ink, CLOCK_HALF_INK);
    if (!m->percent.s[0]) t.alpha = 1;
    return t;
}
static void dash(int i, float k) {
    k = seen(k);
    const VgBox* b = &show->m.meter[i].bar;
    if (b->w && k > .03f) part_box(b->x + b->w * (1 - k) * .5f, b->y + b->h * (1 - k) * .5f, b->w * k, b->h * k, b->r * k, b->c, 1, 2000);
}
static void column(int i) {
    const VgMeter* m = &show->m.meter[i];
    const float gone = 1 - part(RING_GOES);
    grown(column_of(m, &m->title), gone, .5f, .5f);
    if (m->percent.s[0]) to_its_ring(m, show->m.count == 1 ? 1 : i); else dash(i, gone);
    grown(column_of(m, &m->reset), gone * me()->lines, .5f, .5f);
}
static void lettering(void) {
    const VgMeters* m = &show->m;
    if (change.own_words) return;
    parts->behind = 1;
    battery_left(1 - part(RING_GOES), ink(m->battery.c, CLOCK_HALF_INK));
    for (int i = 0; i < m->count; i++) column(i);
    parts->behind = 0;
    char line[64];
    Text word = text_at_home(WRITTEN_WORD);
    const char* blank = strchr(word.s, ' ');
    if (!told.plain && show->word[0]) {
        const float middle = glass.w * .5f + layout.word.dx;
        snprintf(line, sizeof(line), "%s %s", star_now(), show->word);
        word.s = line;
        word.x = (int)(middle - text_width(&word) * .5f);
    } else if (!told.plain && blank) {
        snprintf(line, sizeof(line), "%s%s", star_now(), blank);
        word.s = line;
    }
    if (m->word.s[0]) word.ink = mix_rgb(m->word.c, word.ink, me()->dark.p);
    word.alpha = 1;
    say(word);
}

// ---- For world_change.c

static void begin(int from_world) {
    Rings* r = me();
    const VgMeters* m = &show->m;
    show->live = 1;
    vg_dial(glass.w, glass.h, &r->dial);
    if (from_world) {
        Track* const all[] = {&r->letters, &r->glow, &r->stars, &r->orb, &r->dim, &r->dark, &r->solid, &r->tall};
        for (int i = 0; i < (int)(sizeof(all) / sizeof(all[0])); i++) all[i]->p = 1;
        for (int i = 0; i < RING_COUNT; i++) r->go[i].p = 1;
        r->reach = all_of_it();
        show->cam = pic.cam_x;
        r->state = WALKS;
        r->lines = !still_tall();
        r->drawn = 1;                  // all of the glass is the world's already
        return;
    }
    player_held = 1;
    world_run(0);
    player_home(AT_HOME);
    r->soft.p = r->tall.p = 1;
    r->lines = 1;
    r->at = show->cam = AT_HOME + floor_at();
    if (m->act.frames && m->act.anim >= 0) {
        r->state = BUSY;
        r->frame = m->act.frame;
        r->frame_ms = m->act.ms;
        float left = -r->frame_ms;
        for (int i = r->frame; i < m->act.frames; i++) left += m->act.holds[i];
        r->rushes = fmaxf(1, left / (SOON * 1000));
    }
    if (m->him.here != 1 && m->him.cell) r->x = r->from = (m->him.here ? m->him.x - glass.w * .5f : -.5f * glass.w - 14 * m->him.cell) / m->him.cell;      // out for a stroll: he goes from there
    if (m->him.here == 2) {            // and he is on his feet already
        r->turn = FRAME_SIDE[ANIM_FRAMES[ANIM_WALKING] + 1] * (m->him.left ? -.01f : .01f);
        goes_on(GETS_READY);
    }
    r->at += r->x;                     // the floor stays, he is somewhere else on it
}
static void turn(void) {
    Rings* r = me();
    r->t = 0;
    r->orb.p = 1 - powf(1 - r->orb.p, show->dir > 0 ? SETS / RISES : RISES / SETS);      // it is where it was
    r->at_sea = show->dir > 0 && r->anim == ACT_SAIL && stage_of(PLACE_SEA) && (r->state != WALKS || (player.act == ACT_SAIL && player.seg == SEG_OUT));
    if (show->dir > 0) {
        if (r->reach <= 0) r->soft.p = 1;
        return;
    }
    if (r->reach >= all_of_it()) {
        r->soft.p = 0;
        r->reach = all_of_it();
    }
    if (r->state == WALKS) leaves();
}
static void step(float d) {
    Rings* r = me();
    const int dir = show->dir;
    show->u = clampf(show->u + (dir > 0 ? d : -d * END / BACK), 0, END);
    r->t += d;
    // While the numbers are still coming back after he had something to say, or
    // he fills the glass, the lettering waits.
    if (dir > 0 || r->letters.p < 1 || (call_at_rest() && pic.nearness < 5.6f)) {
        track(&r->letters, &LETTERS, dir, r->t, d);
        springs_step(d);
    }
    track(&r->glow, &GLOW, dir, r->t, d);
    track(&r->stars, &STARS, dir, r->t, d);
    track(&r->orb, &ORB, dir, r->t, d);
    track(&r->dim, &DIM, dir, r->t, d);
    track(&r->dark, &DARK, dir, r->t, d);
    track(&r->soft, &SOFT, r->at_sea ? -1 : dir, 1, d);
    if (dir > 0 || r->reach < SOLID.back.b * RECEDES) track(&r->solid, &SOLID, dir, 1, d);
    track(&r->tall, &TALL, r->at_sea ? -1 : dir, r->t, d);
    land_step(d);
    he_steps(d);
    // On the way back the lines under the numbers wait until nothing tall of his is there.
    r->lines = toward(r->lines, !still_tall(), d / PRINTS);
    world_run(d * 1000);
    if (r->state == WALKS) show->cam = world_cam();
}
static void read(void) {
    pic.nearness = 5;
    words_written(show->w);
    battery_read();
}
static void draw(float u, float dt) {
    Rings* r = me();
    (void)u;
    (void)dt;
    // All of the glass: on another colour than black, for the first picture, as
    // the rings may have been on their way on the meters, and for the one that
    // is black again.
    const int all = !r->drawn || (show->m.bg && r->dark.p < 1);
    change.whole = all || r->all_was;
    change.clock[0] = ink(show->m.clock.c, CLOCK_INK);
    change.clock[1] = ink(show->m.half.c, CLOCK_HALF_INK);
    bars_draw(show->dir > 0 ? MAX_PIECES : RUNS_ROUND);

    change.world = 1;
    const uint32_t bg = mix_rgb(show->m.bg, 0, ease(r->dark.p));
    change.bg = color_of(bg);
    if (change.whole) {
        bars_on(bg);
        change.window[0] = change.window[1] = 0;
        change.window[2] = glass.w;
        change.window[3] = glass.h;
    }
    r->all_was = all;
    r->drawn = 1;
    change.own_words = r->letters.p >= 1 && springs_rest(1);
    if (change.own_words && show->word[0]) words_keep(show->word, fmodf(show->star_ms + show->ms, 1560));
    change.wave = (struct ChangeWave){1, 1 / band(), uneven(), DEPTH, CALM, TILED};
    change.floor.dial = &r->dial;
    change.floor.c = show->m.floor;
    change.floor.k = 1 - ramp(r->reach, FLOOR);
    change.wave_s = r->reach;
    change.held = 1;
    change.cam_x = show->cam;
    change.wave_x = r->state == WALKS ? player_x(world_now()) : r->at;
    change.glow = ease(r->glow.p);
    change.stars = r->stars.p;
    change.dim = r->dim.p;
    change.orb = show->dir > 0 ? 1 - ease_out(r->orb.p, RISES) : powf(1 - r->orb.p, SETS);
    change.ground = ease(r->reach / band());
    change.solid = r->solid.p;
    change.sinks = (1 - r->tall.p) * (SINK + SINK_LATER);
    for (int i = 0; i < N_CLAWD_COLORS; i++) r->colors[i] = mix565(parts->him_colors[i], CLAWD_565[i], (int)(r->solid.p * 32 + .5f));
    change.him_colors = r->solid.p < 1 ? r->colors : 0;
    he_is_drawn();
    parts_clear();
    lettering();
    world_picture();
}
static void leave(void) { if (me()->state == STANDS) floor_home(show->cam); }
static int in_world(void) {
    const Rings* r = me();
    return r->state == WALKS && springs_rest(1) && r->letters.p >= 1 && r->glow.p >= 1 && r->stars.p >= 1 && r->orb.p >= 1 && r->dim.p >= 1 && r->solid.p >= 1 && r->reach >= all_of_it();
}
static int at_meters(void) {
    const Rings* r = me();
    return r->state == STANDS && springs_rest(0) && r->lines >= 1 && r->letters.p <= 0 && r->glow.p <= 0 && r->stars.p <= 0 && r->orb.p <= 0 && r->dim.p <= 0 && r->dark.p <= 0 && r->solid.p <= 0 && r->reach <= 0;
}

const struct HomeScreen RINGS_HOME = {begin, turn, step, read, draw, in_world, at_meters, END, leave};
