#include "rgb.h"
#include "idf.h"
#include "panel.h"
#include <esp_lcd_panel_rgb.h>

struct esp_lcd_panel {
    esp_lcd_rgb_panel_config_t c;
    Refresh fb, was;                   // the frame buffer, and as it was when we last looked
    int w, h, lines, blocks;
    // The driver's: two bounce buffers, and in the order of its own struct the
    // next pixel to be read, how many blocks have gone out, how many a round has,
    // and who wants to be told. voxel_wire.cpp looks for them.
    Refresh bounce[2];
    struct { int next_px; size_t gone, each_round; const void* sent; esp_lcd_rgb_panel_frame_buf_complete_cb_t through; const void *vsync, *empty; void* ctx; } d = {};
    // The DMA's: this round's first line went out at `active`, and this block is going out.
    double line_us, active;
    int slot = 0;
    double late = 0;                   // the next interrupt, this time
    bool block_due = false, round_due = false;     // interrupts that wait; a second one of a kind is lost
    Refresh glass;                     // of this refresh so far
    std::vector<Refresh> seen;
    int holds[2] = {-1, -1};           // the first row in each bounce buffer
    bool wrong = false;                // of this refresh: not the rows that belong there
    std::vector<bool> spoilt;          // of those seen
};
static esp_lcd_panel* p;
static double stands_since = -1, held_until;
static double inside;                  // the interrupt has a clock of its own
static const uint16_t* second;         // where the world puts by what can't go yet
static size_t second_px;
static Refresh second_was;
static long detoured;

bool rgb(void) { return p; }
bool rgb_listened(void) { return p && p->d.through; }
void rgb_stands(bool still) {
    if (still) stands_since = now_us;
    else if (stands_since >= 0) { p->active += now_us - stands_since; stands_since = -1; }
}
void rgb_hold(double us) { held_until = now_us + us; }
void rgb_second(const void* px, size_t bytes) { second = (const uint16_t*)px; second_px = px ? min(bytes / 2, p->fb.size()) : 0; second_was.assign(second, second + second_px); }
static long changed;
long rgb_changed(void) { const long n = changed; changed = 0; return n; }
long rgb_detoured(void) { const long n = detoured; detoured = 0; return n; }
size_t heap_caps_get_allocated_size(void* q) { return q == p ? sizeof(*p) : 0; }
Refresh rgb_now(void) { return p->fb; }
static double blank(void) { const auto& t = p->c.timings; return (t.vsync_pulse_width + t.vsync_back_porch + t.vsync_front_porch) * p->line_us; }
static std::vector<bool> spoilt;
std::vector<Refresh> rgb_seen(void) { std::vector<Refresh> s; spoilt.clear(); if (p) s.swap(p->seen), spoilt.swap(p->spoilt); return s; }
std::vector<bool> rgb_spoilt(void) { return spoilt; }
double rgb_to_through(void) {          // two blocks ahead of the glass
    const double round = p->h * p->line_us + blank(), t = p->active + (p->blocks - 2) * p->lines * p->line_us - now_us;
    return t > 0 ? t : t + round;
}
void rgb_glass(void) { panel.w = p->w; panel.h = p->h; panel.glass = p->fb; }

esp_err_t esp_lcd_new_rgb_panel(const esp_lcd_rgb_panel_config_t* c, esp_lcd_panel_handle_t* out) {
    if (p) problem("the panel is set up twice");
    const auto& t = c->timings;
    if (c->num_fbs != 1 || !c->flags.fb_in_psram || c->flags.refresh_on_demand || c->bits_per_pixel != 16) problem("not the frame buffer this was written for");
    if (c->bounce_buffer_size_px != t.h_res * 10) problem("bounce buffers of %d pixels, and voxel_wire.cpp counts on ten lines", (int)c->bounce_buffer_size_px);
    p = new esp_lcd_panel;
    p->c = *c;
    p->w = t.h_res; p->h = t.v_res;
    p->lines = 10; p->blocks = p->d.each_round = p->h / 10;
    for (auto& b : p->bounce) b.assign(p->w * p->lines, 0);
    p->d.next_px = 2 * p->lines * p->w;
    p->line_us = (t.h_res + t.hsync_pulse_width + t.hsync_back_porch + t.hsync_front_porch) * 1e6 / t.pclk_hz;
    p->active = now_us;
    p->fb.assign(p->w * p->h, 0);
    p->was = p->glass = p->fb;
    note("rgb: %d x %d at %u Hz, %d %d %d, %d %d %d, %d", p->w, p->h, t.pclk_hz, t.hsync_pulse_width, t.hsync_back_porch, t.hsync_front_porch, t.vsync_pulse_width, t.vsync_back_porch, t.vsync_front_porch, (int)c->bounce_buffer_size_px);
    for (int g : c->data_gpio_nums) note("rgb data %d", g);
    *out = p;
    return ESP_OK;
}
esp_err_t esp_lcd_rgb_panel_get_frame_buffer(esp_lcd_panel_handle_t h, uint32_t, void** fb) { *fb = h->fb.data(); return ESP_OK; }
esp_err_t esp_lcd_rgb_panel_register_event_callbacks(esp_lcd_panel_handle_t h, const esp_lcd_rgb_panel_event_callbacks_t* c, void* ctx) {
    note("rgb: callbacks");
    // An interrupt can come between any two of these.
    h->d.through = c->on_frame_buf_complete;
    if (h->d.through && !h->d.ctx) problem("the panel can call before it knows whom");
    h->d.ctx = ctx;
    return ESP_OK;
}
extern "C" int Cache_WriteBack_Addr(uint32_t, uint32_t size) {
    uint32_t s = 2166136261u;
    if (p) for (uint16_t v : p->fb) s = (s ^ v) * 16777619u;
    note("rgb: %u bytes written back, the buffer is %08X", size, s);
    return 0;
}

// lcd_rgb_panel_fill_bounce_buffer(). While rows a to b are being written, part
// of the way (0 to 1), those above have it already.
static struct { int a, b; double part; } writing;
static void fill(int buffer, double at) {
    p->holds[buffer] = p->d.next_px / p->w;
    const int first = p->d.next_px / p->w, edge = writing.a + (int)((writing.b - writing.a) * writing.part);
    for (int i = 0; i < p->lines; i++) {
        const int y = first + i;
        const Refresh& from = y >= writing.a && y < writing.b && y >= edge ? p->was : p->fb;
        std::copy_n(from.begin() + y * p->w, p->w, p->bounce[buffer].begin() + i * p->w);
    }
    p->d.next_px += p->lines * p->w;
    if (p->d.next_px < p->w * p->h) return;
    p->d.next_px = 0;
    if (p->d.through) { inside = at + 5; p->d.through(p, nullptr, p->d.ctx); inside = 0; }
}
// lcd_rgb_panel_eof_handler() and lcd_rgb_panel_try_restart_transmission(), with CONFIG_LCD_RGB_RESTART_IN_VSYNC
static void block_out(double at) { const int buffer = p->d.gone % 2; p->d.gone++; fill(buffer, at); }
static void round_out(double at) {
    const int block = p->lines * p->w;
    if (p->d.next_px > 2 * block) p->d.next_px = 0;
    if (p->d.next_px < block) fill(0, at);
    if (p->d.next_px < 2 * block) fill(1, at);
}

// What comes next: a block has gone out, or the round has; or an interrupt gets its turn.
static double next_out(void) { return p->active + (p->slot < p->blocks ? (p->slot + 1) * p->lines * p->line_us : p->h * p->line_us + blank() / 2); }
static double next_call(void) { return max(p->late, held_until); }
static void until(double t) {
    for (;;) {
        const double out = next_out(), call = p->block_due || p->round_due ? next_call() : 1e300;
        if (min(out, call) > t) return;
        if (call <= out) {
            if (p->block_due) { p->block_due = false; block_out(call); }
            if (p->round_due) { p->round_due = false; round_out(call); }
            continue;
        }
        if (!p->block_due && !p->round_due) p->late = out + 20 + rand() % 280;
        if (p->slot < p->blocks) {
            const Refresh& b = p->bounce[p->slot % 2];
            std::copy(b.begin(), b.end(), p->glass.begin() + p->slot * p->lines * p->w);
            p->wrong |= p->holds[p->slot % 2] != p->slot * p->lines;
            p->block_due = true;
            if (++p->slot < p->blocks) continue;
            p->seen.push_back(p->glass);
            p->spoilt.push_back(p->wrong);
            p->wrong = false;
            if (p->seen.size() > 40) p->seen.erase(p->seen.begin()), p->spoilt.erase(p->spoilt.begin());
        } else {
            p->round_due = true;
            p->slot = 0;
            p->active += p->h * p->line_us + blank();
        }
    }
}
void rgb_time(double us) {
    if (inside) return;
    int a = p->h, b = 0;
    long n = 0, m = 0;
    for (int y = 0; y < p->h; y++) if (memcmp(&p->fb[y * p->w], &p->was[y * p->w], p->w * 2)) { a = min(a, y); b = y + 1; n += p->w; }
    // There and back: its lines are fetched, written back and fetched again.
    for (size_t i = 0; i + 32 <= second_px; i += 32) if (memcmp(second + i, &second_was[i], 64)) { std::copy_n(second + i, 32, &second_was[i]); m += 32; }
    detoured += m;
    static double t = now_us;
    if (t < now_us - 1) t = now_us;
    const double from = t, takes = n * 2 / 32.0;
    if (n) panel.pixels += n, changed += n;
    if (stands_since < 0 && n) for (double to = t + takes, step = takes / 64; t < to; t += step) {
        writing = {a, b, min(1.0, (t - from) / takes)};
        until(t);
    }
    writing = {0, 0, 1};
    if (n) std::copy(p->fb.begin() + a * p->w, p->fb.begin() + b * p->w, p->was.begin() + a * p->w);
    t = from + takes + m * 0.085 + us;
    if (stands_since < 0) until(t);
    now_us = (uint64_t)t;
}
uint32_t rgb_clock(void) { return (uint32_t)inside; }
