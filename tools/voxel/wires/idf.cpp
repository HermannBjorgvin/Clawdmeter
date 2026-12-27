// The Arduino core, ESP-IDF's spi_master and FreeRTOS on the laptop: as much as
// stub/ promises. The bus hands what it is given to the panel (panel.h), as late
// as it may, and holds everybody to the rules of the real one.
#include <Arduino.h>
#include "driver/spi_master.h"
#include <esp_lcd_panel_io.h>
#include <esp_rom_gpio.h>
#include <soc/gpio_sig_map.h>
#include "idf.h"
#include "panel.h"
#include "rgb.h"
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

// ---- Time, memory, tasks

uint64_t now_us = 1000000;
static void pass(double us) { if (rgb()) rgb_time(us); else now_us += us; }
void delay(uint32_t ms) { pass(ms * 1000.0); }
void delayMicroseconds(uint32_t us) { pass(us); }
uint32_t rgb_clock(void);
uint32_t micros(void) {
    if (!rgb()) return now_us;         // nothing there runs beside us
    if (rgb_clock()) return rgb_clock();
    pass(1);
    return now_us;
}
uint32_t millis(void) { return now_us / 1000; }
uint32_t esp_random(void) { return 4711; }

static size_t spare = 200 * 1024;
void leave_memory(size_t bytes) { spare = bytes; }
static size_t taken, taken_slow;       // of the fast memory and the other; a little ahead of each piece says how much it is
size_t slow_memory(void) { return taken_slow; }
static size_t most_slow = ~(size_t)0;
void no_more_than(size_t bytes) { most_slow = bytes; }
static int  asked, missing = -1;
static bool all_missing;
void run_out(int n, bool from_there_on) { missing = n; all_missing = from_there_on; asked = 0; }
int  asked_for(void) { return asked; }
static bool there_is_none(void) { const int n = asked++; return missing >= 0 && (n == missing || (all_missing && n > missing)); }
size_t fast_taken(void) { return taken; }
static void* second;
static void* get(size_t n, uint32_t caps) {
    if (there_is_none()) return nullptr;
    if (caps & MALLOC_CAP_SPIRAM && n > most_slow) return nullptr;
    uint8_t* p = (uint8_t*)aligned_alloc(64, (n + 64 + 63) & ~(size_t)63);
    memset(p, 0, 64 + n);
    if (caps & MALLOC_CAP_INTERNAL) { *(size_t*)p = n; taken += n; }
    if (caps & MALLOC_CAP_SPIRAM) { ((size_t*)p)[1] = n; taken_slow += n; }
    // A second picture, and a list behind it: voxel_wire.cpp's. The one of the glass is that size to the byte.
    if (rgb() && caps & MALLOC_CAP_SPIRAM && n > rgb_now().size() * 2 && n < rgb_now().size() * 2 + 8192) rgb_second(second = p + 64, n);
    return p + 64;
}
void* heap_caps_malloc(size_t n, uint32_t caps) { return get(n, caps); }
void* heap_caps_calloc(size_t n, size_t size, uint32_t caps) { return get(n * size, caps); }
void* heap_caps_aligned_alloc(size_t, size_t n, uint32_t caps) { return get(n, caps); }
void* heap_caps_aligned_calloc(size_t, size_t n, size_t size, uint32_t caps) { return get(n * size, caps); }
void heap_caps_free(void* p) { if (p) { if (p == second) rgb_second(second = nullptr, 0); taken -= *(size_t*)((uint8_t*)p - 64); taken_slow -= ((size_t*)((uint8_t*)p - 64))[1]; free((uint8_t*)p - 64); } }
size_t heap_caps_get_free_size(uint32_t) { return taken > spare ? 0 : spare - taken; }

// The renderer has one core on the laptop (world_internal.h, this_core), so the
// other task does what it is told before the first goes on.
struct Task { std::mutex m; std::condition_variable c; int given = 0; bool idle = false, over = false; size_t stack = 0; };
struct Over {};
static int others;
int tasks(void) { return others; }
static Task first;
static thread_local Task* self = &first;
BaseType_t xTaskCreatePinnedToCore(void (*run)(void*), const char*, uint32_t stack, void* arg, int, TaskHandle_t* out, int) {
    if (there_is_none()) return !pdPASS;
    static std::vector<Task*> all;     // kept, not freed: its thread may still be on its way out
    Task* t = new Task;
    all.push_back(t);
    *out = t;
    taken += t->stack = stack + sizeof(StaticTask_t);
    others++;
    std::thread([=] { self = t; try { run(arg); } catch (Over) {} }).detach();
    return pdPASS;
}
void vTaskDelete(TaskHandle_t t) {
    std::unique_lock<std::mutex> l(t->m);
    t->c.wait(l, [=] { return t->idle && !t->given; });
    t->over = true;
    taken -= t->stack;
    t->c.notify_all();
    others--;
}
TaskHandle_t xTaskGetCurrentTaskHandle(void) { return self; }
uint32_t ulTaskNotifyTake(BaseType_t, TickType_t) {
    std::unique_lock<std::mutex> l(self->m);
    self->idle = true;
    self->c.notify_all();
    self->c.wait(l, [] { return self->given > 0 || self->over; });
    if (self->over) throw Over();
    self->given = 0;
    self->idle = false;
    return 1;
}
static double pace = 1;
void work_takes(double times) { pace = times; }
void xTaskNotifyGive(TaskHandle_t t) {
    if (self == &first && rgb()) pass((700 + rand() % 1100) * pace);       // two strips or their like, 17 times a picture: about 21 ms
    std::unique_lock<std::mutex> l(t->m);
    t->given++;
    t->c.notify_all();
    if (self == &first) t->c.wait(l, [=] { return t->idle && !t->given; });
}
uint32_t uxTaskGetStackHighWaterMark(TaskHandle_t) { return 0; }
struct Semaphore { std::mutex m; std::condition_variable c; bool given = false; };
SemaphoreHandle_t xSemaphoreCreateBinaryStatic(StaticSemaphore_t*) {
    static Semaphore only;             // voxel_panel.cpp has one
    only.given = false;
    return &only;
}
BaseType_t xSemaphoreGive(SemaphoreHandle_t s) {
    std::unique_lock<std::mutex> l(s->m);
    s->given = true;
    s->c.notify_all();
    return pdTRUE;
}
BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t) {
    std::unique_lock<std::mutex> l(s->m);
    s->c.wait(l, [=] { return s->given; });
    s->given = false;
    return pdTRUE;
}

// ---- Pins

gpio_dev_t GPIO;
static int  cs = -1, dc = -1;
static bool low;                       // the panel listens
static bool begun;                     // it has begun to since the last order: a QSPI panel knows an order's start by that alone
static bool data = true;               // and takes it for data
void panel_on(int cs_pin, int dc_pin) { cs = cs_pin; dc = dc_pin; low = cs < 0; }
void pinMode(int, int) {}
void digitalWrite(int pin, int level) {
    if (pin < 0) return;
    const uint32_t bit = digitalPinToBitMask(pin);
    if (pin < 32) (level ? GPIO.out_w1ts : GPIO.out_w1tc) = bit;
    else (level ? GPIO.out1_w1ts.val : GPIO.out1_w1tc.val) = bit;
}
bool ledcAttach(uint8_t, uint32_t, uint8_t) { return true; }
bool ledcWrite(uint8_t, uint32_t) { return true; }

// What has been written to a pin since the last look: 1 up, 2 down, 3 both
static int written(int pin) {
    if (pin < 0) return 0;
    const uint32_t bit = digitalPinToBitMask(pin);
    const uint32_t up = pin < 32 ? GPIO.out_w1ts.bits : GPIO.out1_w1ts.val.bits, down = pin < 32 ? GPIO.out_w1tc.bits : GPIO.out1_w1tc.val.bits;
    return (up & bit ? 1 : 0) | (down & bit ? 2 : 0);
}
void look_at_pins(void) {
    const int c = written(cs), d = written(dc);
    // The chip select goes up at the end of a transfer and down before the next.
    if (c & 1) low = false;
    if (c & 2 && !low) { low = begun = true; panel.selected(); note("cs"); }
    if (d == 3) problem("D/C up and down between two transfers");
    if (d) data = d == 1;
    GPIO.out_w1ts.bits = GPIO.out_w1tc.bits = GPIO.out1_w1ts.val.bits = GPIO.out1_w1tc.val.bits = 0;
}
static uint32_t matrix[49];            // which signal each pin has
static bool rests;                     // SPI3 has sent something, so its clock is where its mode has it
void esp_rom_gpio_connect_out_signal(uint32_t pin, uint32_t signal, bool, bool) {
    look_at_pins();
    if (cs >= 0 && low) problem("a pin changes hands while the panel listens");
    if (signal == SPI3_CLK_OUT_IDX && !rests) problem("SPI3 gets the clock pin before its clock is where it rests");
    matrix[pin] = signal;
}

// ---- The log: everything that goes over the wire, in words

static FILE* out;
void log_to(const char* path) { out = fopen(path, "w"); }
void note(const char* form, ...) {
    if (!out) return;
    va_list a;
    va_start(a, form);
    vfprintf(out, form, a);
    va_end(a);
    fputc('\n', out);
}
static uint32_t sum(const uint8_t* d, size_t n) {
    uint32_t h = 2166136261u;
    while (n--) h = (h ^ *d++) * 16777619u;
    return h;
}

// ---- spi_master

struct Queued { spi_transaction_t* t; std::vector<uint8_t> bytes; bool sent; };
struct SpiDevice { spi_device_interface_config_t c; int host, number; std::deque<Queued> queue; spi_transaction_t* polled; };
static struct Host { bool up; int most; SpiDevice* holder; std::vector<SpiDevice*> devices; } hosts[3];
static double wire_us;
double wire_time(void) { const double t = wire_us; wire_us = 0; return t; }

esp_err_t spi_bus_initialize(spi_host_device_t host, const spi_bus_config_t* c, int) {
    if (hosts[host].up) problem("the bus was set up twice");
    hosts[host] = {true, c->max_transfer_sz, nullptr, {}};
    note("bus %d: %d %d %d %d %d, %d bytes", host, c->sclk_io_num, c->mosi_io_num, c->miso_io_num, c->quadwp_io_num, c->quadhd_io_num, c->max_transfer_sz);
    return ESP_OK;
}
esp_err_t spi_bus_add_device(spi_host_device_t host, const spi_device_interface_config_t* c, spi_device_handle_t* d) {
    if (!hosts[host].up) problem("a device on a bus that is not set up");
    if (there_is_none()) return ESP_ERR_NO_MEM;
    *d = new SpiDevice{*c, host, (int)hosts[host].devices.size(), {}, nullptr};
    hosts[host].devices.push_back(*d);
    note("device %d: %d + %d bits, mode %d, %d Hz", (*d)->number, c->command_bits, c->address_bits, c->mode, c->clock_speed_hz);
    return ESP_OK;
}
static std::vector<uint8_t> bytes_of(const spi_transaction_t* t) {
    const uint8_t* from = t->flags & SPI_TRANS_USE_TXDATA ? t->tx_data : (const uint8_t*)t->tx_buffer;
    if (t->length % 8) problem("%d bits", (int)t->length);
    return from ? std::vector<uint8_t>(from, from + t->length / 8) : std::vector<uint8_t>();
}
static struct { int sck, mosi, mode; uint32_t hz; } hand;
void by_hand_as(int sck, int mosi, int mode, uint32_t hz) { hand = {sck, mosi, mode, hz}; note("SPI2 by hand: mode %d, %u Hz", mode, hz); }
static void with_dc(const char* who, uint32_t hz, const uint8_t* d, size_t n) {
    note("%s %s, %d bytes %08X", who, data ? "data" : "command", (int)n, sum(d, n));
    wire_us += n * 8 * 1e6 / hz;
    if (data) panel.data(d, n);
    else for (size_t i = 0; i < n; i++) panel.command(d[i]);
}
void by_hand(const uint8_t* d, size_t n) {
    look_at_pins();
    if (cs < 0 && dc < 0 && board_rgb) { note("set up, %d bytes %08X", (int)n, sum(d, n)); return; }      // the start of an RGB panel; no pixel goes this way
    if (still_queued()) problem("the driver sends in between strips that are on their way");
    if (!low) problem("the driver sends while the panel doesn't listen");
    if (matrix[hand.sck] != FSPICLK_OUT_IDX || matrix[hand.mosi] != FSPID_OUT_IDX) problem("the driver sends, and the pins are somebody else's");
    with_dc("driver", hand.hz, d, n);
}
static void transfer(SpiDevice* d, spi_transaction_t* t, const std::vector<uint8_t>& b) {
    Host& h = hosts[d->host];
    if (h.holder && h.holder != d) problem("device %d waits forever: device %d has the bus", d->number, h.holder->number);
    if ((int)b.size() > h.most) problem("%d bytes at once, the bus takes %d", (int)b.size(), h.most);
    if (d->c.pre_cb) d->c.pre_cb(t);
    look_at_pins();
    if (d->host == SPI3_HOST) {
        const bool clock = matrix[hand.sck] == SPI3_CLK_OUT_IDX, line = matrix[hand.mosi] == SPI3_D_OUT_IDX;
        if (d->c.mode != hand.mode || d->c.clock_speed_hz != (int)hand.hz) problem("mode %d at %d Hz, the driver has mode %d at %u", d->c.mode, d->c.clock_speed_hz, hand.mode, hand.hz);
        rests = true;
        if (clock && line && low) with_dc("world", d->c.clock_speed_hz, b.data(), b.size());
        else if (clock || line || (cs >= 0 && low)) problem("sent, but the panel can't get it");
        if (d->c.post_cb) d->c.post_cb(t);
        look_at_pins();
        return;
    }
    if (!low) problem("sent while the panel doesn't listen");
    const bool goes_on = t->flags & SPI_TRANS_VARIABLE_CMD, four = t->flags & SPI_TRANS_MODE_QIO;
    note("%d%s %02X %06X, %d bytes %08X", d->number, goes_on ? " goes on" : "", goes_on ? 0 : t->cmd, goes_on ? 0 : (int)t->addr, (int)b.size(), sum(b.data(), b.size()));
    wire_us += ((goes_on ? 0 : d->c.command_bits + d->c.address_bits) + b.size() * 8 / (four ? 4 : 1)) * 1e6 / d->c.clock_speed_hz;
    // A QSPI panel: 0x02 and a command, everything on one line, or 0x32 and one,
    // its data on four.
    if (!goes_on) {
        if (!begun) problem("an order, and the chip select has not been up since the last: the panel takes it for more of that one");
        begun = false;
        if (t->cmd != 0x02 && t->cmd != 0x32) problem("order %02X", t->cmd);
        if ((t->cmd == 0x32) != four) problem("order %02X on %d lines", t->cmd, four ? 4 : 1);
        if (t->addr & 0xff) problem("address %06X", (int)t->addr);
        panel.command(t->addr >> 8);
    }
    panel.data(b.data(), b.size());
    if (d->c.post_cb) d->c.post_cb(t);
}
static void send_queued(Host& h) {
    for (SpiDevice* d : h.devices) for (Queued& q : d->queue) if (!q.sent) { q.sent = true; transfer(d, q.t, q.bytes); }
}
esp_err_t spi_device_acquire_bus(spi_device_handle_t d, TickType_t) {
    Host& h = hosts[d->host];
    if (h.holder) problem(h.holder == d ? "device %d takes the bus twice" : "device %d waits forever for the bus", d->number);
    send_queued(h);
    h.holder = d;
    note("%d has the bus", d->number);
    return ESP_OK;
}
void spi_device_release_bus(spi_device_handle_t d) {
    if (hosts[d->host].holder != d) problem("device %d gives back a bus it doesn't have", d->number);
    hosts[d->host].holder = nullptr;
    note("%d gives it back", d->number);
}
esp_err_t spi_device_polling_start(spi_device_handle_t d, spi_transaction_t* t, TickType_t) {
    if (!d->queue.empty()) problem("a polling transfer with others still queued");
    send_queued(hosts[d->host]);
    transfer(d, t, bytes_of(t));
    return ESP_OK;
}
esp_err_t spi_device_polling_end(spi_device_handle_t, TickType_t) { return ESP_OK; }
esp_err_t spi_device_polling_transmit(spi_device_handle_t d, spi_transaction_t* t) { return spi_device_polling_start(d, t, portMAX_DELAY); }
static int refused = -1;
void refuse(int n) { refused = n; }
esp_err_t spi_device_queue_trans(spi_device_handle_t d, spi_transaction_t* t, TickType_t) {
    if (refused >= 0 && refused-- == 0) return ESP_ERR_NO_MEM;
    if ((int)d->queue.size() >= d->c.queue_size) problem("more than %d transfers queued", d->c.queue_size);
    d->queue.push_back({t, bytes_of(t), false});
    return ESP_OK;
}
esp_err_t spi_device_get_trans_result(spi_device_handle_t d, spi_transaction_t** t, TickType_t) {
    if (d->queue.empty()) { stuck("waits forever for a transfer nobody queued"); }
    // Not before now: whoever paints into a strip on its way is found out.
    for (Queued& q : d->queue) { if (!q.sent) { q.sent = true; transfer(d, q.t, q.bytes); } break; }
    if (bytes_of(d->queue.front().t) != d->queue.front().bytes) problem("a strip was painted on while it was on its way");
    *t = d->queue.front().t;
    d->queue.pop_front();
    return ESP_OK;
}
esp_err_t spi_bus_free(spi_host_device_t host) { hosts[host].up = false; return ESP_OK; }

// ---- esp_lcd, 8 bits side by side

struct esp_lcd_i80_bus { size_t most; };
struct esp_lcd_panel_io { esp_lcd_i80_bus* bus; uint32_t hz; size_t depth; const void* own; };
struct Color { esp_lcd_panel_io_handle_t io; int command; const uint8_t* from; std::vector<uint8_t> bytes; };
static std::deque<Color> colors;

int esp_lcd_new_i80_bus(const esp_lcd_i80_bus_config_t* c, esp_lcd_i80_bus_handle_t* out) {
    *out = new esp_lcd_i80_bus{c->max_transfer_bytes};
    note("i80: D/C %d, WR %d, %d lines from %d, %d bytes", c->dc_gpio_num, c->wr_gpio_num, (int)c->bus_width, c->data_gpio_nums[0], (int)c->max_transfer_bytes);
    return ESP_OK;
}
int esp_lcd_new_panel_io_i80(esp_lcd_i80_bus_handle_t bus, const esp_lcd_panel_io_i80_config_t* c, esp_lcd_panel_io_handle_t* out) {
    *out = new esp_lcd_panel_io{bus, c->pclk_hz, c->trans_queue_depth, nullptr};
    note("i80 device: CS %d, %u Hz", c->cs_gpio_num, c->pclk_hz);
    return ESP_OK;
}
void* esp_lcd_i80_alloc_draw_buffer(esp_lcd_panel_io_handle_t io, size_t n, uint32_t caps) { return (void*)(io->own = get(n, caps)); }
static void side_by_side(esp_lcd_panel_io_handle_t io, int command, const uint8_t* d, size_t n) {
    note("i80 %02X, %d bytes %08X", command & 0xff, (int)n, sum(d, n));
    wire_us += ((command >= 0) + n) * 1e6 / io->hz;
    panel.selected();                  // its chip select frames every transfer
    if (command >= 0) panel.command(command);
    panel.data(d, n);
}
static void next_color(void) {
    const Color& c = colors.front();
    // The GFX driver refills its one buffer while it is being sent; that is not ours to judge.
    if (c.from != c.io->own && memcmp(c.from, c.bytes.data(), c.bytes.size())) problem("a strip was painted on while it was on its way");
    side_by_side(c.io, c.command, c.bytes.data(), c.bytes.size());
    colors.pop_front();
}
int esp_lcd_panel_io_tx_param(esp_lcd_panel_io_handle_t io, int command, const void* d, size_t n) {
    while (!colors.empty()) next_color();                  // it waits for all of them
    side_by_side(io, command, (const uint8_t*)d, n);
    return ESP_OK;
}
int esp_lcd_panel_io_tx_color(esp_lcd_panel_io_handle_t io, int command, const void* d, size_t n) {
    if (n > io->bus->most) problem("%d bytes at once, the bus takes %d", (int)n, (int)io->bus->most);
    if (refused >= 0 && refused-- == 0) return ESP_ERR_NO_MEM;
    if (colors.size() >= io->depth) next_color();
    colors.push_back({io, command, (const uint8_t*)d, std::vector<uint8_t>((const uint8_t*)d, (const uint8_t*)d + n)});
    return ESP_OK;
}

void arrive(void) { while (!colors.empty()) next_color(); if (rgb()) rgb_glass(); }
int whose_bus(void) { return (hosts[SPI2_HOST].holder ? hosts[SPI2_HOST].holder->number : -1) * 1000 + matrix[hand.sck] + 7 * matrix[hand.mosi]; }
int still_queued(void) { int n = 0; for (const Color& c : colors) n += c.from != c.io->own; for (Host& h : hosts) for (SpiDevice* d : h.devices) n += d->queue.size(); return n; }
