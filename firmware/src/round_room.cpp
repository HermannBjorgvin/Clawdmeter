#include "round_room.h"
#include <math.h>
#include <string.h>

#define AIR      3                     // px between him and a text at least,
#define MORE_AIR 3                     // and so many more if the ring leaves them
#define RING_AIR 4                     // and between a text and the ring,
#define ROUNDING 3                     // whose letters have round corners
#define LEAST    8                     // less than that looks like a tremble
#define LEAN     18                    // the reset line, where the ring is widest, may go so much further than what is above it

static int larger(int a, int b) { return a > b ? a : b; }
static int smaller(int a, int b) { return a < b ? a : b; }

// From where to where he reaches in the rows y0 to y1. False: not at all.
static bool reach(const RoomGlass& g, const ClawdAnim* a, uint16_t frame, int y0, int y1, int* from, int* to) {
    int x0 = a->w, x1 = 0;
    for (int row = 0; row < a->h; row++) {
        const int foot = g.feet - row * g.cell;        // row 0 stands on the line
        if (foot <= y0 - 1 || foot - g.cell >= y1 + 1) continue;
        uint8_t c[CLAWD_ART_W];
        clawd_frame_row(a, frame, a->h - 1 - row, c);
        for (int x = 0; x < x0; x++) if (c[x]) { x0 = x; break; }
        for (int x = a->w; x > x1; x--) if (c[x - 1]) { x1 = x; break; }
    }
    if (x1 <= x0) return false;
    *from = (a->ox - CLAWD_ART_MIDDLE + x0) * g.cell;
    *to = (a->ox - CLAWD_ART_MIDDLE + x1) * g.cell;
    return true;
}
static bool nothing(const RoomText& t) { return t.x1 <= t.x0; }
static bool reaches(const RoomGlass& g, const ClawdAnim* a, uint16_t frame, const RoomText& t, int air) {
    int from, to;
    return !nothing(t) && reach(g, a, frame, t.y0, t.y1, &from, &to) && from < t.x1 + air && to > t.x0 - air;
}

// How far out this text can go until it is at the ring.
static int room_to_ring(const RoomGlass& g, const RoomText& t, bool left) {
    const float r = g.rim - RING_AIR, dy = larger(0, larger(-t.y0, t.y1) - ROUNDING);
    if (dy >= r) return 0;
    return (int)floorf(sqrtf(r * r - dy * dy)) - (left ? -t.x0 : t.x1);
}

RoomPlan room_plan(const RoomGlass& g, const ClawdAnim* a) {
    RoomPlan p = {true, {}, 1, 0};
    int need[ROOM_ROWS] = {0, 0, 0}, room[ROOM_ROWS] = {999, 999, 999};
    for (int f = 0; f < a->frame_count; f++) {
        bool here = reaches(g, a, f, g.middle, AIR);
        if (here) p.step[ROOM_MIDDLE] = 100;
        for (int c = 0; c < g.columns; c++) for (int r = 0; r < ROOM_ROWS; r++) {
            const RoomText& t = g.text[c][r];
            if (g.columns == 1) {
                if (reaches(g, a, f, t, AIR)) p.fits = false;
                continue;
            }
            int from, to;
            if (nothing(t) || !reach(g, a, f, t.y0, t.y1, &from, &to)) continue;
            const int by = c ? to + AIR - t.x0 : t.x1 + AIR - from;
            if (by <= 0) continue;
            here = true;
            need[r] = larger(need[r], by);
        }
        if (!here) continue;
        if (p.first > p.last) p.first = f;
        p.last = f;
    }
    if (!need[ROOM_LABEL] && !need[ROOM_NUMBER] && !need[ROOM_UNDER]) return p;

    for (int c = 0; c < 2; c++) for (int r = 0; r < ROOM_ROWS; r++)
        if (!nothing(g.text[c][r])) room[r] = smaller(room[r], larger(0, room_to_ring(g, g.text[c][r], c == 0)));
    // The label and the number stay above one another, and the two columns are
    // always equally far out.
    const int want = larger(LEAST, MORE_AIR + larger(need[ROOM_LABEL], larger(need[ROOM_NUMBER], need[ROOM_UNDER])));
    const int upper = smaller(want, smaller(room[ROOM_LABEL], room[ROOM_NUMBER])), under = smaller(want, smaller(room[ROOM_UNDER], upper + LEAN));
    p.step[ROOM_LABEL] = p.step[ROOM_NUMBER] = upper;
    p.step[ROOM_UNDER] = under;
    for (int r = 0; r < ROOM_ROWS; r++) if (p.step[r] < need[r]) p.fits = false;
    return p;
}

bool room_clear(const RoomGlass& g, const int16_t out[ROOM_STEPS], const ClawdAnim* a, uint16_t frame) {
    if (out[ROOM_MIDDLE] < 100 && reaches(g, a, frame, g.middle, 0)) return false;
    for (int c = 0; c < g.columns; c++) for (int r = 0; r < ROOM_ROWS; r++) {
        const RoomText& t = g.text[c][r];
        const int dx = c ? out[r] : -out[r];
        int from, to;
        if (!nothing(t) && reach(g, a, frame, t.y0, t.y1, &from, &to) && from < t.x1 + dx && to > t.x0 + dx) return false;
    }
    return true;
}

void room_at(const RoomMove* m, uint32_t now, int16_t out[ROOM_STEPS]) {
    const float t = (now - m->since) / (float)ROOM_MS, k = t >= 1 ? 1 : t * t * (3 - 2 * t);
    for (int r = 0; r < ROOM_STEPS; r++) out[r] = (int16_t)floorf(m->from[r] + (m->to[r] - m->from[r]) * k + .5f);
}
void room_go(RoomMove* m, const int16_t to[ROOM_STEPS], uint32_t now) {
    if (!memcmp(m->to, to, sizeof(m->to))) return;
    int16_t at[ROOM_STEPS];
    room_at(m, now, at);
    memcpy(m->from, at, sizeof(at));
    memcpy(m->to, to, sizeof(m->to));
    m->since = now;
}
