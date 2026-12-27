#include "mascot_line.h"
#include "clawd_anim.h"
#include "clawd_policy.h"
#include "paper.h"
#include "ui_round.h"
#include "usage_rate.h"
#include <Arduino.h>
#include <initializer_list>
#include <math.h>
#include <string.h>

// ---- What is on the glass

// A drawing of his, so many cells right of where he stands. art: 0, nothing.
struct Pose {
    const ClawdAnim* art;
    uint16_t frame;
    bool     mirrored;
    int      dx;
};
static lv_obj_t* obj = NULL;
static int  middle_x, feet_y, cell;
static Pose shown = {};

// Behind the ring he is gone: so far its soft edge reaches out over him, in half pixels.
#define RIM_SOFT 3

// The column of the first cell of a drawing, from his middle.
static int first_cell(const Pose& p) {
    return p.dx + (p.mirrored ? CLAWD_ART_MIDDLE - p.art->ox - p.art->w : p.art->ox - CLAWD_ART_MIDDLE);
}
// Row 0 is the one he stands with on the line, and up from there; 0: nothing.
static void read_row(const Pose& p, int row, uint8_t* cells) {
    if (p.art && row < p.art->h) clawd_frame_row(p.art, p.frame, p.art->h - 1 - row, cells);
    else memset(cells, 0, CLAWD_ART_W);
}
static uint8_t code_at(const Pose& p, const uint8_t* cells, int column) {
    if (!p.art) return 0;
    const int x = column - first_cell(p);
    return x < 0 || x >= p.art->w ? 0 : cells[p.mirrored ? p.art->w - 1 - x : x];
}
static uint16_t color_at(const Pose& p, const uint8_t* cells, int column) {
    const uint8_t c = code_at(p, cells, column);
    return c && c < CLAWD_PALETTE_SIZE ? p.art->palette[c] : 0;
}

static void draw(lv_event_t* e) {
    if (!shown.art) return;
    Paper p;
    if (!paper_open(e, &p)) return;
    const int r2 = 2 * round_rim() + RIM_SOFT;
    const int left = middle_x + first_cell(shown) * cell;
    uint8_t codes[CLAWD_ART_W];
    int read = -1;                     // the row that is in there
    for (int y = p.y0 < 0 ? 0 : p.y0; y < p.y1 && y < feet_y; y++) {
        const int row = (feet_y - 1 - y) / cell;
        if (row >= shown.art->h) continue;
        const int dy = 2 * (y - middle_x) + 1, in = r2 * r2 - dy * dy;     // the glass is as high as it is wide
        if (in <= 0) continue;
        const int half = (int)(sqrtf(in) * .5f);
        const int x0 = LV_MAX(p.x0, LV_MAX(left, middle_x - half)), x1 = LV_MIN(p.x1, LV_MIN(left + shown.art->w * cell, middle_x + half));
        uint16_t* const line = p.row(y);
        if (row != read) read_row(shown, read = row, codes);
        for (int x = x0; x < x1;) {
            const int k = (x - left) / cell, end = LV_MIN(x1, left + (k + 1) * cell);
            const uint8_t c = codes[shown.mirrored ? shown.art->w - 1 - k : k];
            if (c && c < CLAWD_PALETTE_SIZE) for (; x < end; x++) line[x] = shown.art->palette[c];
            x = end;
        }
    }
}

// Shows this from now on. Only the cells that differ are drawn again: a box for
// every few rows, so that LVGL's list of them stays short.
#define BAND 6
static void pose(const ClawdAnim* art, uint16_t frame, bool mirrored, int dx) {
    const Pose was = shown, now = {art, frame, mirrored, dx};
    shown = now;
    if (!obj) return;
    int from = 1 << 20, to = -(1 << 20), rows = 0;
    for (const Pose* p : {&was, &now}) {
        if (!p->art) continue;
        const int a = first_cell(*p);
        from = LV_MIN(from, a);
        to = LV_MAX(to, a + p->art->w);
        rows = LV_MAX(rows, p->art->h);
    }
    for (int band = 0; band < rows; band += BAND) {
        int x0 = to, x1 = from, y0 = band + BAND, y1 = band;
        for (int row = band; row < band + BAND && row < rows; row++) {
            uint8_t before[CLAWD_ART_W], after[CLAWD_ART_W];
            read_row(was, row, before);
            read_row(now, row, after);
            for (int x = from; x < to; x++) {
                if (color_at(was, before, x) == color_at(now, after, x) && !code_at(was, before, x) == !code_at(now, after, x)) continue;
                x0 = LV_MIN(x0, x);
                x1 = LV_MAX(x1, x + 1);
                y0 = LV_MIN(y0, row);
                y1 = LV_MAX(y1, row + 1);
            }
        }
        if (x1 <= x0) continue;
        const lv_area_t a = {middle_x + x0 * cell, feet_y - y1 * cell, middle_x + x1 * cell - 1, feet_y - y0 * cell - 1};
        lv_obj_invalidate_area(obj, &a);
    }
}

// ---- What he is doing

enum Mode {
    SEATED,                            // he stands there
    ACT,
    WALK,                              // out behind the ring, or home
    AWAY,
    HELD,                              // minimal mode's alert: pointing, still
    CALLING,                           // an alert: he waves and points where he stands
};
enum After { AT_HOME, STAY_AWAY, STROLL, TURN };        // what comes when he has walked there

static Mode     mode = SEATED;
static const ClawdAnim *anim = NULL, *walking = NULL;
static uint16_t frame = 0, speed = 100;
static uint32_t frame_started = 0;
static bool     from_loop = false;
static int      dx = 0;                // cells right of the middle
static int      facing = +1;
static After    after = AT_HOME;
static int      walk_dx = 0;           // that is where he walks to
static uint8_t  act_left = 0;
static bool     act_auto = false;      // it was his own idea
static uint32_t loop_ms = 0, loop_since = 0;           // a scene: so long he stays in its loop
// What he does as soon as the act he is in has come to its end: another one, or
// he leaves. Nothing cuts him short, except that he plays the rest faster.
static const ClawdAnim* next_act = NULL;
static uint8_t  next_times = 0;
static uint16_t next_speed = 100, next_leave = 0;
static bool     autonomy = false, minimal = false, attn = false;
static uint8_t  call_act = 0;          // wave, wave, point
static uint32_t seated_since = 0, idle_gap = 7000, back_at = 0;    // back_at: from a stroll
static const char* last_act = NULL;
static ClawdRng rng;

static const char* const ACTS_BY_RATE[4][4] = {        // as in the corner (mascot.cpp), and a stroll instead of lurking
    { "pointing", "stroll",  NULL,       NULL     },
    { "waving",   "stroll",  "pointing", NULL     },
    { "waving",   "dancing", "stroll",   NULL     },
    { "dancing",  "waving",  "dancing",  "stroll" },
};
static const uint16_t STILL_MS_BY_RATE[4] = { 10000, 7000, 5000, 3500 };
static const uint16_t HURRY_PCT = 250, FINISH_PCT = 300;
static const int TURN_CELLS = 15;                      // how far he goes when he only stretches his legs
static const uint32_t STROLL_MS = 1600;                // so long he is out of sight

// From here on none of him is seen, at any height he walks at.
static int out_dx(void) {
    const float up = LV_MAX(0, feet_y - walking->h * cell - middle_x), r = round_rim() + 2;
    const int half = (int)sqrtf(LV_MAX(r * r - up * up, 0));
    return half / cell + 1 + walking->w / 2;
}

// Some scenes reach up between the columns, which step aside for so long: in time
// for the first drawing that needs it, and until the last one that does. For a
// moment in between, when he begins again, they don't come back.
static bool needs_room(uint32_t now, bool already) {
    const RoomPlan& r = round_room(mode == ACT ? anim : NULL);
    if (r.first > r.last) return false;
    const bool again = act_left > 1 || (loop_ms && now - loop_since < loop_ms && frame <= anim->loop_end && anim->loop_start <= r.last);
    if (frame > r.last) return again;
    uint32_t ms = 0;
    for (int f = frame; f < r.first; f++) ms += clawd_hold(anim, f, speed);
    return ms <= now - frame_started + ROOM_MS * (already ? 2 : 1);
}

static void show(void) { pose(mode == AWAY ? NULL : anim, frame, facing < 0, dx); }
static void start(const ClawdAnim* a) {
    anim = a;
    frame = 0;
    from_loop = false;
    loop_ms = 0;
    frame_started = millis();
}
static void seat(void) {
    mode = SEATED;
    anim = walking;                    // its first drawing is the official still pose
    frame = 0;
    dx = 0;
    facing = +1;
    act_left = 0;
    next_act = NULL;
    next_leave = 0;
    seated_since = millis();
    int g = usage_rate_group();
    if (g < 0 || g > 3) g = 0;
    uint32_t still = (uint32_t)STILL_MS_BY_RATE[g] * clawd_tuning().idle_gap_pct / 100;
    if (still < 1500) still = 1500;
    idle_gap = clawd_jitter(still, &rng);
    show();
}
static void walk(int target, uint16_t pct, After then) {
    if (mode != WALK) start(walking);
    if (mode == AWAY) dx = out_dx();   // there may be another ring by now
    speed = pct;
    after = then;
    walk_dx = target;
    facing = target < dx ? -1 : +1;
    mode = WALK;
    show();
}
static void play(const ClawdAnim* a, uint8_t times, uint16_t pct, bool own) {
    start(a);
    speed = pct ? pct : 100;
    act_left = times ? times : 1;
    act_auto = own;
    mode = ACT;
    show();
}
static void finish(void) {
    act_left = 1;
    loop_ms = 0;
    speed = LV_MAX(speed, FINISH_PCT);
}
static void gone(void) {
    mode = AWAY;
    dx = out_dx();
    show();
}
static void call(void) {
    call_act = 0;
    start(clawd_anim("waving"));
    speed = 100;
    facing = +1;
    dx = 0;
    mode = CALLING;
    show();
}

lv_obj_t* line_create(lv_obj_t* scr, int x, int feet, int cell_px) {
    walking = clawd_anim("walking");
    if (!walking) return NULL;
    middle_x = x;
    feet_y = feet;
    cell = cell_px;
    clawd_rng_seed(&rng, millis() ^ 0xC1A3D);
    obj = lv_obj_create(scr);
    lv_obj_remove_style_all(obj);
    lv_obj_set_pos(obj, 0, 0);
    lv_obj_set_size(obj, 2 * x, 2 * x);
    lv_obj_clear_flag(obj, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    lv_obj_add_event_cb(obj, draw, LV_EVENT_DRAW_MAIN, NULL);
    shown = {};
    seat();
    return obj;
}
void line_destroy(void) {
    if (obj) lv_obj_del(obj);
    obj = NULL;
    shown = {};
    mode = SEATED;
    anim = NULL;
    attn = false;
}
#if ROUND_SCREEN
bool line_on(void)     { return obj != NULL; }
#endif
bool line_seated(void) { return mode == SEATED; }
bool line_away(void)   { return mode == AWAY && !back_at; }
bool line_busy(void)   { return mode != SEATED && mode != HELD && !line_away(); }
bool line_acting(void) { return mode == ACT; }
bool line_free(void)   { return !minimal && (mode == SEATED || (mode == ACT && act_auto)); }
bool line_out(void)    { return !minimal && (mode == AWAY || mode == WALK); }
bool line_in_attention(void) { return attn || mode == HELD || mode == CALLING; }

void line_autonomy(bool on) {
    autonomy = on;
    if (on && mode == SEATED) seated_since = millis();
}

bool line_act(const char* name, uint8_t times, bool snappy, uint16_t speed_pct) {
    if (!line_free()) return false;
    const ClawdAnim* a = clawd_anim(name);
    if (!a) return false;
    // Where he would hide a text with it he does something lower, as on the
    // other screens (TALL_FALLBACK in mascot.cpp).
    for (const char* low : {"dancing", "waving", "pointing"}) {
        if (round_fits(a)) break;
        a = clawd_anim(low);
    }
    if (mode == ACT && !snappy) {      // first what he has begun
        next_act = a;
        next_times = times;
        next_speed = speed_pct;
        act_auto = false;
        finish();
        return true;
    }
    play(a, times, speed_pct, false);
    if (snappy && a->frame_count > 1) { frame = 1; show(); }
    return true;
}
// The sail would hide the week's number for ten seconds, and where it hides
// nothing there is nothing to sail past.
bool line_fits(const char* name) {
    const ClawdAnim* a = clawd_anim(name);
    return a && strcmp(name, "sailing scene") && round_fits(a);
}
bool line_perform(const char* name, uint32_t ms) {
    const ClawdAnim* a = clawd_anim(name);
    if (!a || minimal || mode != SEATED) return false;
    if (a == walking) { walk(-TURN_CELLS, 100, TURN); return true; }
    play(a, 1, 100, false);
    loop_ms = ms;
    loop_since = millis();
    return true;
}

void line_leave(uint16_t pct) {
    if (minimal) return;
    if (mode == AWAY) { back_at = 0; return; }
    if (mode == ACT || mode == CALLING) {
        mode = ACT;
        next_leave = pct;
        finish();
        return;
    }
    walk(out_dx(), pct, STAY_AWAY);
}
void line_return(uint16_t pct) {
    back_at = 0;
    if (mode == AWAY || (mode == WALK && after != AT_HOME)) walk(0, pct, AT_HOME);
    if (mode == ACT) {
        next_leave = 0;
        finish();
    }
}
bool line_stroll(void) {
    if (minimal || mode != SEATED) return false;
    last_act = "stroll";
    walk(out_dx(), 100, STROLL);
    return true;
}
bool line_hurry_home(void) {
    if (minimal) return false;
    switch (mode) {
    case ACT:    finish(); return true;
    case SEATED: return true;
    case AWAY:   case WALK: back_at = 0; walk(0, HURRY_PCT, AT_HOME); return true;
    default:                return false;
    }
}
void line_place_away(void) {
    back_at = 0;
    attn = false;
    gone();
}
void line_reset(void) {
    attn = false;
    back_at = 0;
    seat();
}

MascotPlace line_place(void) {
    MascotPlace p = {};
    p.home = middle_x;
    p.home_feet = p.feet = feet_y;
    p.home_cell = p.cell = cell;
    p.x = middle_x + dx * cell;
    p.left = facing < 0;
    p.here = mode == AWAY ? MascotPlace::OUT : mode == WALK ? MascotPlace::WALKS : MascotPlace::SEAT;
    if (mode == ACT || mode == CALLING) {
        p.act = anim;
        p.frame = frame;
        p.ms = (uint16_t)LV_MIN(millis() - frame_started, 10000);
    }
    if (mode == ACT || mode == CALLING) while (p.up < anim->h) {
        bool any = false;
        uint8_t cells[CLAWD_ART_W];
        clawd_frame_row(anim, frame, anim->h - 1 - p.up, cells);
        for (int x = 0; x < anim->w; x++) any |= cells[x] != 0;
        if (any) break;
        p.up++;
    }
    return p;
}

void line_set_minimal(bool on) {
    minimal = on;
    line_reset();
}

void line_attention(bool on, bool to_seat) {
    if (on == attn) return;
    attn = on;
    if (minimal) {
        const ClawdAnim* p = clawd_anim("pointing");
        if (!on || !p) { seat(); return; }
        mode = HELD;
        anim = p;
        frame = p->frame_count > 16 ? 16 : p->frame_count - 1;     // the point
        dx = 0;
        facing = +1;
        show();
        return;
    }
    if (on) {
        if (mode == SEATED) call();
        else line_return(200);         // from wherever he is, and then he calls
        return;
    }
    if (!to_seat) { line_leave(200); return; }
    if (mode == CALLING) {             // he finishes what he is doing
        mode = ACT;
        act_left = 1;
        act_auto = true;
    }
}

void line_repaint(void) {
    if (obj) lv_obj_invalidate(obj);
}

// ---- Tick

static void seated_tick(uint32_t now) {
    if (!autonomy || minimal || now - seated_since < idle_gap) return;
    int g = usage_rate_group();
    if (g < 0 || g > 3) g = 0;
    const int pick = clawd_pick_no_repeat(ACTS_BY_RATE[g], 4, last_act, &rng);
    if (pick < 0) { seated_since = now; return; }
    const char* act = ACTS_BY_RATE[g][pick];
    if (!strcmp(act, "stroll")) { line_stroll(); return; }
    last_act = act;
    const ClawdAnim* a = clawd_anim(act);
    if (!a) { seated_since = now; return; }
    play(a, 1, 100, true);
}

static void act_tick(uint32_t now) {
    if (mode == SEATED) {
        if (attn && !minimal) call(); else seated_tick(now);
        return;
    }
    if (mode == AWAY && back_at && (int32_t)(now - back_at) >= 0) {
        back_at = 0;
        walk(0, 100, AT_HOME);
        return;
    }
    if (mode == AWAY || mode == HELD) return;

    if (now - frame_started < clawd_hold(anim, frame, speed)) return;
    frame_started = now;
    uint16_t next = frame + 1;
    if (mode == WALK && frame == anim->loop_end) next = anim->loop_start;
    if (mode == ACT && loop_ms) {
        if (frame == anim->loop_end && now - loop_since < loop_ms) next = anim->loop_start;
        else if (next == anim->loop_start) loop_since = now;
    }
    if (mode == ACT && next < anim->frame_count && !round_clear(next)) {
        frame_started = now - clawd_hold(anim, frame, speed);          // a moment yet: they are on their way
        return;
    }
    if (next >= anim->frame_count) {
        if (mode == CALLING) {
            call_act = (call_act + 1) % 3;
            start(clawd_anim(call_act == 2 ? "pointing" : "waving"));
            show();
            return;
        }
        if (mode == ACT && --act_left > 0) {
            frame = 0;
            show();
            return;
        }
        const ClawdAnim* const a = next_act;
        const uint16_t leave = next_leave;
        seat();                        // every act ends on the still pose
        if (leave) walk(out_dx(), leave, STAY_AWAY);
        else if (a && !attn) play(a, next_times, next_speed, false);
        return;
    }
    const bool was_loop = from_loop;
    frame = next;
    from_loop = mode == WALK && frame >= anim->loop_start && frame <= anim->loop_end;
    if (mode == WALK && from_loop) {
        if (after == STAY_AWAY || after == STROLL) walk_dx = out_dx();
        dx += facing * clawd_gait_cells(GAIT_WALK, frame, was_loop);
        if (facing < 0 ? dx <= walk_dx : dx >= walk_dx) {
            dx = walk_dx;
            if (after == AT_HOME) { seat(); return; }
            if (after == TURN) { walk(0, 100, AT_HOME); return; }
            const bool stroll = after == STROLL;
            gone();
            if (stroll) back_at = (now + STROLL_MS) | 1;
            return;
        }
    }
    show();
}
void line_tick(void) {
    if (!obj || !anim) return;
    const uint32_t now = millis();
    act_tick(now);
    static bool asked = false;
    asked = needs_room(now, asked);
    round_step_aside(asked);
}
