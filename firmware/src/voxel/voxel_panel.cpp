#include "voxel_panel.h"
#include <Arduino.h>
#include <sdkconfig.h>

#if CONFIG_IDF_TARGET_ESP32S3
#include "voxel_wire.h"
#include "world.h"
#include "../rotation_transition.h"
#include <esp_heap_caps.h>

// The picture is painted in strips of `rows` lines, two at a time, one on each
// core, while the two before them are still on their way: four strips, all in
// DMA memory. Lying on its side two of them are only painted in, and turned
// into the other two once those are out. An RGB panel takes them at once, so
// there are only two; such a board has 19 KB of bounce buffers to pay for already.
static uint16_t* strip[4];
static int buffers = 4;
static uint16_t* glass;                // the bars and everything around the world; only repainted where it changes
static int rows, strips, width, height;     // of a strip, how many, and the picture, upright
static int wx, wy, ww, wh;             // where the world is on the glass (vg_window)
static int capacity;                   // of a strip, in pixels
static bool all = true;                // the whole glass is due
static uint8_t turn;                   // how each strip has to be turned for it

// ---- The panel. The turn that is ours to do: none of it if the panel does it itself
static PanelStream panel;
static VoxelWire* wire;
static PanelStream::Offset offset;
static uint8_t shown;                  // rotation_transition_shown() when we last looked
static void look_at_turn(void) {
    shown = rotation_transition_shown();
    turn = panel.turns ? 0 : (shown + panel.mounted) & 3;
    if (buffers < 4) turn &= 2;        // no room to turn a strip on its side
    offset = panel.at[panel.turns ? shown & 3 : 0];
}

// The board's driver keeps the bus to itself, but while the world is on.
static bool lent;
static void finish(void) { voxel_panel_join(); wire->settle(); }
static void lend(bool away) {
    if (away == lent) return;
    lent = away;
    if (panel.lend) panel.lend(away ? finish : nullptr);
}

// Where the next pixels go. Only between strips.
static void window(int x, int y, int w, int h) { wire->window(x + offset.col, y + offset.row, w, h); }
// Strip `b` with a window of its own, but only in one direction: columns
// (0x2A) or rows (0x2B) from `from` to `to`. The other stays as it is.
static void send_at(int b, int n, uint8_t direction, int from, int to) {
    const int o = direction == 0x2A ? offset.col : offset.row;
    wire->edge(b, direction, from + o, to + o);
    wire->pixels(b, strip[b], n, true);
}

// ---- Turning, as the boards' rotate_strip: 1 a quarter clockwise, 2 upside down, 3 a quarter the other way
static void place(int x, int y, int w, int h, int* X, int* Y, int* W, int* H) {
    *W = turn & 1 ? h : w;
    *H = turn & 1 ? w : h;
    *X = turn == 1 ? height - y - h : turn == 2 ? width - x - w : turn == 3 ? y : x;
    *Y = turn == 1 ? x : turn == 2 ? height - y - h : turn == 3 ? width - x - w : y;
}
static void IRAM_ATTR turned(const uint16_t* s, uint16_t* d, int w, int h) {
    if (turn == 1) {
        for (int x = 0; x < w; x++) for (const uint16_t* p = s + (h - 1) * w + x; p >= s; p -= w) *d++ = *p;
    } else if (turn == 3) {
        for (int x = w - 1; x >= 0; x--) for (const uint16_t* p = s + x, * e = s + w * h; p < e; p += w) *d++ = *p;
    } else {
        for (const uint16_t* p = s + w * h; p > s;) *d++ = *--p;
    }
}
static void IRAM_ATTR reversed(uint16_t* s, int n) {
    for (uint16_t* e = s + n - 1; s < e; s++, e--) { const uint16_t t = *s; *s = *e; *e = t; }
}

// The window has another size, the strips are the same: wider ones have fewer
// lines. After a change what is around the world is due.
static void look_at_window(void) {
    static bool was_change;
    int x, y, w, h;
    const bool change = vg_window(&x, &y, &w, &h);
    if (was_change && !change) all = true;
    was_change = change;
    if (x == wx && y == wy && w == ww && h == wh) return;
    wx = x; wy = y; ww = w; wh = h;
    rows = min(16, (capacity / ww) & ~1);
    strips = (wh + rows - 1) / rows;
    vg_strips(wy, rows);
}

// ---- Two cores
enum Job { JOB_BLOCKS, JOB_SHAPES, JOB_PAINT, JOB_TURN, JOB_REST };
static TaskHandle_t helper;
static SemaphoreHandle_t done;         // the job is. Not the caller's notification, which others wait for too
static volatile Job job;
static volatile int job_strip, job_buf;
static volatile bool job_due;          // what paint() said over there

static inline int line(int i) { return i >= strips ? wy + wh : wy + i * rows; }

// Strip i into buffer b. False: the panel has it already.
static bool IRAM_ATTR paint(int i, int b) {
    const int y = line(i), n = line(i + 1) - y;
    vg_rows(y, y + n, strip[b], wx, ww);
    if (!vg_strip_due(i, strip[b], ww * n)) return false;
    if (turn == 2) reversed(strip[b], ww * n);
    return true;
}
static void IRAM_ATTR turn_strip(int i, int b) { turned(strip[b + 2], strip[b], ww, line(i + 1) - line(i)); }
static void paint_rest(void);
static void help(void*) {
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (job == JOB_BLOCKS) vg_blocks_share();
        else if (job == JOB_SHAPES) vg_shapes(0);
        else if (job == JOB_PAINT) job_due = paint(job_strip, job_buf);
        else if (job == JOB_REST) paint_rest();
        else turn_strip(job_strip, job_buf);
        xSemaphoreGive(done);
    }
}
static inline void other_core(Job j) { job = j; xTaskNotifyGive(helper); }
static inline void join(void) { xSemaphoreTake(done, portMAX_DELAY); }

// One core paints about as fast as the cable takes the strips. So the last ones
// of a picture are the other core's alone, and this one goes back to loop() and
// does what else there is to do on the device.
static const int REST = 9;             // the best on both AMOLEDs: with more of them this one waits
static int rest_from, rest_buf;        // the first of them, and the buffer that is free next
static bool resting;                   // it is at them
void voxel_panel_join(void) {
    if (resting) join();
    resting = false;
}

// ---- Memory
static void* fast_memory(size_t n) { return heap_caps_aligned_calloc(16, 1, n, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL); }
static void* world_memory(unsigned n, int fast) {
    // Only what every strip looks at has to be in fast memory; the shapes and
    // blocks themselves are fine outside it.
    return heap_caps_calloc(1, n, fast >= 2 ? MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT : MALLOC_CAP_SPIRAM);
}
static bool world_ready;
bool voxel_panel_ready(void) { return world_ready; }

void voxel_panel_close(void) {
    voxel_panel_join();
    if (wire) { wire->settle(); wire->close(); }
    lend(false);
    for (auto& s : strip) { heap_caps_free(s); s = nullptr; }
    vg_fast(0);
}
void voxel_panel_mend(void) { if (wire) wire->mend(); }
void voxel_panel_quit(void) {
    voxel_panel_close();
    if (helper) vTaskDelete(helper);   // it waits for a job, and there is none now
    helper = nullptr;
    vg_quit();
    heap_caps_free(glass);
    glass = nullptr;
    world_ready = false;
}

// What has to stay free for Bluetooth and everything else that comes and goes:
// 28 KB, and some more, because two lines more in a strip win only half a
// millisecond a picture and take 8 KB. The helper's task isn't in that when it is asked
// for, but may be there already: it stays while the panel is with the meters.
static const size_t SPARE = 34 * 1024;
static const uint32_t STACK = 5120;
static size_t helper_takes(void) { return helper ? STACK + sizeof(StaticTask_t) : 0; }

bool voxel_panel_open(const PanelStream* p, int w, int h, int corner, bool (*may)(void)) {
    if (!p) return false;
    panel = *p;
    buffers = panel.wire == PanelStream::RGB && !(panel.mounted & 1) ? 2 : 4;
    if (world_ready && (w != width || h != height)) voxel_panel_quit();        // it lies the other way now
    width = w;
    height = h;
    if (!world_ready) {
        glass = (uint16_t*)heap_caps_malloc(w * h * 2, MALLOC_CAP_SPIRAM);
        vg_alloc = world_memory;
        vg_release = heap_caps_free;
        if (!glass || !vg_glass(w, h, corner) || !vg_init(glass)) { voxel_panel_quit(); return false; }
        vg_seed = esp_random() & 0xffff;
        world_ready = true;
    }
    wx = wy = ww = wh = 0;
    int x, y, room, tall;
    vg_window(&x, &y, &room, &tall);           // at rest: it is never narrower,
    room = min(room + 2, w);                   // but where it has wandered to an odd pixel it is wider
    // Taller strips are a little faster; an even number of lines, because the
    // panel only takes even windows and a strip may be a column of it.
    // Under 8 they are slower, but a 480 px wide panel with 64 KB free gets no other.
    bool ok = false;
    for (rows = 16; rows >= 4; rows -= 2) {
        const size_t bytes = room * rows * 2;
        ok = vg_fast(1);
        for (int i = 0; i < buffers; i++) ok = ok && (strip[i] = (uint16_t*)fast_memory(bytes));
        ok = ok && heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) + helper_takes() >= SPARE;
        if (ok) break;
        voxel_panel_close();
    }
    if (ok && !helper) {
        static StaticSemaphore_t box;
        done = xSemaphoreCreateBinaryStatic(&box);
        ok = xTaskCreatePinnedToCore(help, "voxel", STACK, nullptr, 2, &helper, 0) == pdPASS;
    }
    ok = ok && (!may || may());
    ok = ok && (wire = voxel_wire_open(panel));
    if (!ok) { voxel_panel_quit(); return false; }
    lend(true);
    look_at_turn();
    capacity = room * rows;
    look_at_window();
    all = true;
    return true;
}

void voxel_panel_background(void) { all = true; }

// A piece of the glass outside the world, at most `rows` lines of its width.
static void piece(int x, int y, int w, int h) {
    int X, Y, W, H;
    place(x, y, w, h, &X, &Y, &W, &H);
    window(X, Y, W, H);
    uint16_t* s = turn & 1 ? strip[2] : strip[0];
    for (int j = 0; j < h; j++) memcpy(s + j * w, glass + (y + j) * width + x, w * 2);
    if (turn & 1) turned(s, strip[0], w, h);
    else if (turn == 2) reversed(s, w * h);
    wire->pixels(0, strip[0], w * h, true);
}

// All of it but the world's window, which is painted next.
static void surroundings(void) {
    const int x1 = wx + ww, y1 = wy + wh;
    const int part[4][4] = {{0, 0, width, wy}, {0, wy, wx, wh}, {x1, wy, width - x1, wh}, {0, y1, width, height - y1}};
    for (const auto& p : part) {
        if (p[2] <= 0 || p[3] <= 0) continue;
        const int lines = max(2, min(p[3], capacity / p[2]) & ~1);
        for (int i = 0; i < p[3]; i += lines) piece(p[0], p[1] + i, p[2], min(lines, p[3] - i));
    }
}

static VoxelStats stats;
static uint32_t stats_since, left_us;  // left_us: when the last picture was done

// Until strips p and p + 1 are out.
static void wait_for(int p) {
    if (wire->out(p) && wire->out(p + 1)) return;
    const uint32_t t = micros();
    wire->wait(p);
    wire->wait(p + 1);
    stats.wait_us += micros() - t;
}

// Strip i, painted and turned in buffer b, to the panel. `next`: the one that
// goes on where the last one sent stopped.
static void strip_out(int i, int b, int* next) {
    int X, Y, W, H;
    place(wx, line(i), ww, line(i + 1) - line(i), &X, &Y, &W, &H);
    if (turn & 1) send_at(b, W * H, 0x2A, X, X + W - 1);       // the strips are columns of the panel, each a window of its own
    else if (i == *next && panel.carries_on) wire->pixels(b, strip[b], W * H, false);
    else send_at(b, W * H, 0x2B, Y, (turn ? height - wy : wy + wh) - 1);           // down to the end, for all that follow it
    *next = turn == 2 ? i - 1 : i + 1;
    stats.sent++;
}

// Each with a window of its own: the driver may set the brightness in between.
static void paint_rest(void) {
    for (int i = rest_from, b = rest_buf; i < strips; i++) {
        const int s = turn == 2 ? strips - 1 - i : i;
        int next = -1;
        wire->wait(b);
        if (!paint(s, b)) continue;
        strip_out(s, b, &next);
        b = (b + 1) % buffers;
    }
}

void voxel_panel_frame(float dt) {
    voxel_panel_join();
    const uint32_t a = micros();
    if (a - left_us < 500000) stats.outside_us += a - left_us;                 // else nobody looked in between
    if (shown != rotation_transition_shown()) { look_at_turn(); all = true; }
    vg_step(dt);
    look_at_window();
    other_core(JOB_BLOCKS);
    vg_blocks_share();
    join();
    const uint32_t b = micros();
    vg_prep();
    other_core(JOB_SHAPES);
    vg_shapes(1);
    join();
    const uint32_t c = micros(), waited = stats.wait_us;

    int x, y, w, h;
    vg_sending(all);
    wire->begin();
    if (all) {
        while (vg_dirty(&x, &y, &w, &h)) {}
        surroundings();
        all = false;
    } else {
        while (vg_dirty(&x, &y, &w, &h)) {
            const int lines = max(2, (capacity / w) & ~1);
            for (int i = 0; i < h; i += lines) piece(x, y + i, w, min(lines, h - i));
        }
    }

    { int X, Y, W, H; place(wx, wy, ww, wh, &X, &Y, &W, &H); window(X, Y, W, H); }
    const bool lying = turn & 1;
    wire->strips(!lying);
    // An RGB panel has no cable to wait for.
    const int ours = lying || panel.wire == PanelStream::RGB ? strips : max(0, strips - REST + 1) & ~1;
    int i = 0, p = 0;
    for (int next = -1; i < ours; i += 2) {
        // Upside down the last strip goes first.
        const int s0 = turn == 2 ? strips - 1 - i : i, s1 = turn == 2 ? s0 - 1 : s0 + 1;
        const bool two = i + 1 < strips;
        if (!lying) wait_for(p);
        if (two) { job_strip = s1; job_buf = p + (lying ? 3 : 1); other_core(JOB_PAINT); }
        const bool due0 = paint(s0, p + (lying ? 2 : 0));
        bool due1 = false;
        if (lying) {
            if (two) { join(); due1 = job_due; }
            if (due0 || due1) wait_for(p);
            if (due1) { job_buf = p + 1; other_core(JOB_TURN); }
            if (due0) turn_strip(s0, p);
        }
        if (due0) strip_out(s0, p, &next);
        if (lying ? due1 : two) join();
        if (!lying) due1 = two && job_due;
        if (due1) strip_out(s1, p + 1, &next);
        if (!lying && (due0 || due1)) p = (p + 2) % buffers;      // else these two are free already
    }
    wire->end();
    stats.wait_us += wire->waited_us;
    stats.torn += wire->torn;
    stats.slipped += wire->slipped;
    wire->waited_us = wire->torn = wire->slipped = 0;
    const uint32_t d = micros();
    left_us = d;
    stats.frames++;
    stats.strips += strips;
    stats.last[0] = b - a;
    stats.last[1] = c - b;
    stats.last[2] = d - c;
    stats.last[3] = stats.wait_us - waited;
    stats.blocks_us += b - a;
    stats.shapes_us += c - b;
    stats.paint_us += d - c;
    if (d - a > stats.worst_us) stats.worst_us = d - a;
    if (i >= strips) return;
    rest_from = i;
    rest_buf = p;
    resting = true;
    other_core(JOB_REST);
}

VoxelStats voxel_panel_stats(bool reset) {
    VoxelStats s = stats;
    s.ms = millis() - stats_since;
    s.rows = rows;
    s.stack_left = helper ? uxTaskGetStackHighWaterMark(helper) : 0;
    if (reset) { stats = {}; stats_since = millis(); }
    return s;
}

bool voxel_panel_copy(uint16_t* out) {
    voxel_panel_join();
    if (!world_ready || !strip[0]) return false;
    wire->settle();
    const int lines = max(2, (capacity / width) & ~1);
    for (int y = 0; y < height; y += lines) {
        const int n = min(lines, height - y);
        vg_rows(y, y + n, strip[0], 0, width);
        for (int i = 0; i < n * width; i++) out[y * width + i] = (uint16_t)(strip[0][i] << 8 | strip[0][i] >> 8);
    }
    return true;
}

#else   // no other family has the two fast cores and the memory
bool voxel_panel_open(const PanelStream*, int, int, int, bool (*)(void)) { return false; }
void voxel_panel_close(void) {}
void voxel_panel_mend(void) {}
void voxel_panel_quit(void) {}
bool voxel_panel_ready(void) { return false; }
void voxel_panel_background(void) {}
void voxel_panel_frame(float) {}
void voxel_panel_join(void) {}
bool voxel_panel_copy(uint16_t*) { return false; }
VoxelStats voxel_panel_stats(bool) { return {}; }
#endif
