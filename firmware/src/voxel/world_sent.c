// Which strips of the picture the panel has already. Half of them by day are
// the same as in the picture before, and sending takes longer than painting.
//
// A panel can't be asked what it shows, so a mistake here would stay on it.
// Therefore whatever else reaches the panel is told here (vg_sending, vg_dirty),
// and one strip in turn goes with every picture anyway.
#include "world_internal.h"

typedef struct {
    uint64_t sum[VG_MAX_H / 2];        // of its pixels as they were sent, 0: nobody knows what is there
    int x, y, w, h, lines;             // how the picture was cut then
    int strips, turn;                  // and whose turn it is
} Sent;
static Sent* sent;

int sent_open(void) {
    if (!sent) sent = vg_alloc(sizeof(Sent), 0);
    if (sent) sent->lines = 0;         // nothing yet
    return sent != 0;
}
void sent_close(void) {
    if (sent) vg_release(sent);
    sent = 0;
}
static void forget(int from, int to) {
    for (int i = from < 0 ? 0 : from; i < to && i < sent->strips; i++) sent->sum[i] = 0;
}
void vg_sending(int everything) {
    int x, y, w, h;
    vg_window(&x, &y, &w, &h);
    if (x != sent->x || y != sent->y || w != sent->w || h != sent->h || strip_lines != sent->lines) {
        sent->x = x;
        sent->y = y;
        sent->w = w;
        sent->h = h;
        sent->lines = strip_lines;
        sent->strips = (h + strip_lines - 1) / strip_lines;
        everything = 1;
    }
    if (everything) forget(0, sent->strips);
    if (++sent->turn >= sent->strips) sent->turn = 0;
    forget(sent->turn, sent->turn + 1);
}
// Something else goes to this part of the panel.
void sent_over(int x, int y, int w, int h) {
    if (!sent->lines || x >= sent->x + sent->w || x + w <= sent->x || y + h <= sent->y || y >= sent->y + sent->h) return;
    forget((y - sent->y) / sent->lines, (y + h - 1 - sent->y) / sent->lines + 1);
}

// Two halves that both see every pixel: 32 bits alone took one picture in a
// thousand for the one before.
static inline uint64_t sum_of(const uint16_t* pixels, int n) {
    const uint32_t* p = (const uint32_t*)pixels;
    uint32_t a = 0x811c9dc5u, b = 0x9e3779b9u;
    for (const uint32_t* const end = p + (n >> 2) * 2; p < end; p += 2) {
        a = (a ^ p[0]) * 0x01000193u;
        a ^= a >> 15;
        b = (b ^ p[1] ^ a) * 0x85ebca6bu;
        b ^= b >> 13;
    }
    for (const uint16_t* q = (const uint16_t*)p; q < pixels + n; q++) {
        a = (a ^ *q) * 0x01000193u;
        b = (b ^ a) * 0x85ebca6bu;
    }
    const uint64_t sum = (uint64_t)a << 32 | b;
    return sum ? sum : 1;
}
int IRAM_ATTR vg_strip_due(int strip, const uint16_t* pixels, int n) {
    const uint64_t sum = sum_of(pixels, n);
    if (sent->sum[strip] == sum) return 0;
    sent->sum[strip] = sum;
    return 1;
}
