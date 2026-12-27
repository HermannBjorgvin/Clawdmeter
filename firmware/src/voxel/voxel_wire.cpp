#include "voxel_wire.h"
#include <Arduino.h>
#include <sdkconfig.h>

#if CONFIG_IDF_TARGET_ESP32S3
#include <driver/spi_master.h>
#include <esp_heap_caps.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_rgb.h>
#include <soc/gpio_struct.h>

namespace {

struct Pin {                           // set from an interrupt: two registers and a bit
    decltype(&GPIO.out_w1ts) up = &GPIO.out_w1ts, down = &GPIO.out_w1tc;
    uint32_t bit = 0;                  // none: nothing happens
    void is(int8_t n) {
        if (n < 0) return;
        bit = 1u << (n & 31);
        if (n < 32) return;
        up = &GPIO.out1_w1ts.val;
        down = &GPIO.out1_w1tc.val;
    }
};
Pin cs, dc;

// What a transfer carries in its `user`: the buffer it empties, or NOBODY, and for SPI
enum { NOBODY = 4, BUFFER = 7, DATA = 8, MORE = 16, UNSEEN = 32 };      // it is data; the chip select stays down for the next; the panel must not notice

// ---- What both kinds of SPI have in common: ESP-IDF's queue
class Spi : public VoxelWire {
public:
    bool out(int b) override    { return !busy[b]; }
    void wait(int b) override   { while (busy[b]) reap(); }
    void settle(void) override  { while (in_flight) reap(); }

protected:
    spi_device_handle_t dev = nullptr;
    volatile bool busy[4] = {};
    int in_flight = 0;

    bool device(spi_host_device_t host, spi_device_interface_config_t d, int queue) {
        d.spics_io_num = -1;
        d.flags = SPI_DEVICE_HALFDUPLEX;
        d.queue_size = queue;
        return spi_bus_add_device(host, &d, &dev) == ESP_OK;
    }
    // False: it was refused, for want of memory. Nobody may wait for that one.
    bool queue(spi_transaction_t* t) {
        if (spi_device_queue_trans(dev, t, portMAX_DELAY) != ESP_OK) return false;
        in_flight++;
        return true;
    }
    void reap(void) {
        spi_transaction_t* r;
        if (spi_device_get_trans_result(dev, &r, portMAX_DELAY) != ESP_OK) return;
        const int b = (int)(intptr_t)r->user & BUFFER;
        if (b < 4) busy[b] = false;
        in_flight--;
    }
};

void range(spi_transaction_t* t, int from, int to) {
    t->flags = SPI_TRANS_USE_TXDATA;
    t->length = 32;
    t->tx_data[0] = from >> 8; t->tx_data[1] = from;
    t->tx_data[2] = to >> 8;   t->tx_data[3] = to;
}

// ---- QSPI: a second device beside the GFX driver's. The command is in the
// address of each transfer, and the chip select goes up after every one.
void IRAM_ATTR cs_low(spi_transaction_t*)  { *cs.down = cs.bit; }
void IRAM_ATTR cs_high(spi_transaction_t*) { *cs.up = cs.bit; }

class Qspi final : public Spi {
    spi_transaction_t strips[4], edges[4];

    void command(uint8_t c, int from, int to) {
        spi_transaction_t t = {};
        range(&t, from, to);
        t.cmd = 0x02;
        t.addr = (uint32_t)c << 8;
        spi_device_polling_transmit(dev, &t);
    }

public:
    bool open(const PanelStream& p) override {
        if (dev) return true;
        if (p.cs < 0) return false;
        cs.is(p.cs);
        spi_device_interface_config_t d = {};
        d.command_bits = 8;
        d.address_bits = 24;
        d.clock_speed_hz = 40000000;
        d.pre_cb = cs_low;
        d.post_cb = cs_high;
        return device(SPI2_HOST, d, 8);
    }
    void window(int x, int y, int w, int h) override {
        settle();
        command(0x2A, x, x + w - 1);
        command(0x2B, y, y + h - 1);
    }
    void edge(int b, uint8_t direction, int from, int to) override {
        spi_transaction_t* t = &edges[b];
        memset(t, 0, sizeof(*t));
        range(t, from, to);
        t->cmd = 0x02;
        t->addr = (uint32_t)direction << 8;
        t->user = (void*)NOBODY;
        queue(t);
    }
    void pixels(int b, const uint16_t* px, int n, bool first) override {
        spi_transaction_t* t = &strips[b];
        memset(t, 0, sizeof(*t));
        t->flags = SPI_TRANS_MODE_QIO;
        t->cmd = 0x32;
        t->addr = first ? 0x002C00 : 0x003C00;
        t->tx_buffer = px;
        t->length = n * 16;
        t->user = (void*)(intptr_t)b;
        busy[b] = queue(t);
    }
};

// ---- SPI with a D/C pin: the GFX driver works the registers of SPI2 by hand,
// which ESP-IDF's driver can't share. So the world has SPI3 for itself, without
// any pins: lend() connects them to the one or the other (lent_bus.h).
void IRAM_ATTR before(spi_transaction_t* t) {
    const uint32_t u = (uint32_t)(uintptr_t)t->user;
    if (u & UNSEEN) return;
    *(u & DATA ? dc.up : dc.down) = dc.bit;
    *cs.down = cs.bit;
}
void IRAM_ATTR after(spi_transaction_t* t) {
    if (!((uint32_t)(uintptr_t)t->user & (MORE | UNSEEN))) *cs.up = cs.bit;
}

class SpiDc final : public Spi {
    spi_transaction_t strips[4][4];    // for each buffer: a command, its range, 0x2C, the pixels

    static void byte(spi_transaction_t* t, uint8_t c, uint32_t user) {
        memset(t, 0, sizeof(*t));
        t->flags = SPI_TRANS_USE_TXDATA;
        t->length = 8;
        t->tx_data[0] = c;
        t->user = (void*)(uintptr_t)user;
    }
    static void data(spi_transaction_t* t, int from, int to, uint32_t user) {
        memset(t, 0, sizeof(*t));
        range(t, from, to);
        t->user = (void*)(uintptr_t)user;
    }

public:
    bool open(const PanelStream& p) override {
        if (dev) return true;
        cs.is(p.cs);
        dc.is(p.dc);
        spi_bus_config_t bus = {};
        bus.mosi_io_num = bus.miso_io_num = bus.sclk_io_num = bus.quadwp_io_num = bus.quadhd_io_num = -1;
        bus.data4_io_num = bus.data5_io_num = bus.data6_io_num = bus.data7_io_num = -1;
        bus.max_transfer_sz = 480 * 16 * 2;                // the widest panel, the tallest strip
        bus.flags = SPICOMMON_BUSFLAG_MASTER | SPICOMMON_BUSFLAG_GPIO_PINS;
        if (spi_bus_initialize(SPI3_HOST, &bus, SPI_DMA_CH_AUTO) != ESP_OK) return false;
        spi_device_interface_config_t d = {};
        d.mode = p.mode;
        d.clock_speed_hz = p.hz;
        d.pre_cb = before;
        d.post_cb = after;
        if (!device(SPI3_HOST, d, 16)) { spi_bus_free(SPI3_HOST); return false; }
        // The clock rests where the mode wants it only from the first transfer
        // on. This one goes nowhere: without it the panel would take the
        // difference for a bit when it gets this clock.
        spi_transaction_t t;
        byte(&t, 0, NOBODY | UNSEEN);
        spi_device_polling_transmit(dev, &t);
        return true;
    }
    void window(int x, int y, int w, int h) override {
        settle();
        const int part[2][3] = {{0x2A, x, x + w - 1}, {0x2B, y, y + h - 1}};
        for (const auto& p : part) {
            spi_transaction_t t;
            byte(&t, p[0], NOBODY | MORE);
            spi_device_polling_transmit(dev, &t);
            data(&t, p[1], p[2], NOBODY | DATA);
            spi_device_polling_transmit(dev, &t);
        }
    }
    void edge(int b, uint8_t direction, int from, int to) override {
        byte(&strips[b][0], direction, NOBODY | MORE);
        data(&strips[b][1], from, to, NOBODY | DATA | MORE);
        queue(&strips[b][0]);
        queue(&strips[b][1]);
    }
    void pixels(int b, const uint16_t* px, int n, bool first) override {
        byte(&strips[b][2], first ? 0x2C : 0x3C, NOBODY | MORE);
        spi_transaction_t* t = &strips[b][3];
        memset(t, 0, sizeof(*t));
        t->tx_buffer = px;
        t->length = n * 16;
        t->user = (void*)(uintptr_t)(b | DATA);
        busy[b] = queue(&strips[b][2]) && queue(t);
    }
};

// ---- 8 bits side by side: through the GFX driver's own esp_lcd device. It
// waits by itself for the pixels on their way before it takes a command, so no
// more than one strip ever is. A strip takes a few tenths of a millisecond.
class I80 final : public VoxelWire {
    static const int AT_ONCE = 4092;   // bytes, as the GFX driver set up its bus
    esp_lcd_panel_io_handle_t io = nullptr;
    bool busy[4] = {};

    void command(uint8_t c, int from, int to) {
        const uint8_t d[4] = {(uint8_t)(from >> 8), (uint8_t)from, (uint8_t)(to >> 8), (uint8_t)to};
        esp_lcd_panel_io_tx_param(io, c, d, 4);
        for (bool& b : busy) b = false;
    }

public:
    bool open(const PanelStream& p) override { io = (esp_lcd_panel_io_handle_t)p.io; return io; }
    void window(int x, int y, int w, int h) override {
        command(0x2A, x, x + w - 1);
        command(0x2B, y, y + h - 1);
    }
    void edge(int, uint8_t direction, int from, int to) override { command(direction, from, to); }
    void pixels(int b, const uint16_t* px, int n, bool first) override {
        const uint8_t* d = (const uint8_t*)px;
        int c = first ? 0x2C : 0x3C;
        for (int left = n * 2; left > 0; left -= AT_ONCE, d += AT_ONCE, c = -1) esp_lcd_panel_io_tx_color(io, c, d, min(left, AT_ONCE));
        busy[b] = true;
    }
    bool out(int b) override  { return !busy[b]; }
    void wait(int b) override { if (busy[b]) settle(); }
    void settle(void) override {
        if (!(busy[0] | busy[1] | busy[2] | busy[3])) return;
        esp_lcd_panel_io_tx_param(io, 0x00, nullptr, 0);   // NOP
        for (bool& b : busy) b = false;
    }
};

// ---- An RGB panel: no orders and no memory of its own. ESP-IDF reads the frame
// buffer out of PSRAM all the time, ten lines at once (BLOCK), and we write into
// it. Rows that are read while half a picture is in them show a tear. So a
// picture is written from top to foot behind the reading, and is through before
// that comes round again. What can't go yet waits in a copy, `spare`: the strips
// the reading hasn't passed, and what is around the world, which comes in any order.
// A picture that takes too long for that waits there as a whole.
// It is read and written through the same cache, so nothing has to be written back.
class Rgb final : public VoxelWire {
    static const int BLOCK = 10;       // of the bounce buffers
    static const int32_t SLACK = 500;  // us: an interrupt that comes late, a block that takes its time
    struct Rect { int16_t x, y, w, h; };

    uint16_t* fb = nullptr;
    uint16_t* spare = nullptr;         // none: what is around the world goes at once, and a strip has to wait
    int wide = 0, high = 0;
    esp_lcd_panel_handle_t io = nullptr;
    bool used = false;                 // the world has it
    Rect at = {};                      // where the next pixels go
    static const int WAITING = 256;
    Rect* waiting = nullptr;           // in the spare, and kept behind it. The change to and from the meters has close to 200
    int  many = 0;
    int  done_to = 0;                  // the rows above are written
    int  world_y = 0, world = 1;       // the first row of its window, and how many there are
    bool in_world = false, painted = false;        // now come its strips; those were all
    bool whole = false, columns = false;           // nothing goes before that; because they are columns

    // ---- Where the reading is
    volatile uint32_t read_us = 0, round_us = 0, rounds = 0;      // when it was last through, how long it takes, how often it was
    uint32_t called_us = 0, last_took = 0;
    int32_t  round_16 = 0;             // sixteenths of a us
    int      alike = 0;                // and the mean of so many
    bool     on_time = false;          // the last call
    int      odd = 0;                  // so many in a row that take as long as each other, and not as long as a round
    static bool near(uint32_t a, uint32_t b) { return (uint32_t)abs((int32_t)(a - b)) < 2000; }
    static bool read_through(esp_lcd_panel_handle_t, const esp_lcd_rgb_panel_event_data_t*, void* wire) { return ((Rgb*)wire)->through(); }
    bool through(void) {
        keep_step();
        const uint32_t now = micros(), took = now - called_us;
        if (!rounds) read_us = now;
        else if (rounds > 1 && near(took, round_us)) {
            // Always the same, but the interrupt comes when it can: late, never early.
            // So the round is a mean of many, and one that is later than the others counts little.
            const int32_t late_us = now - read_us - round_us;
            read_us = late_us < 0 || late_us > 2000 ? now : now - late_us + late_us / min(alike, 8);
            const bool was = on_time;
            on_time = late_us < 700;
            if (on_time && was) {      // else it is too long, or as much too short as the last came too late
                if (alike < 64) alike++;
                round_16 += ((int32_t)(took * 16) - round_16) / alike;
                round_us = round_16 / 16;
            }
            odd = 0;
        // What was measured first was wrong. Lost calls make a round look longer, but hardly four times the same.
        } else if (rounds == 1 || (odd = near(took, last_took) ? odd + 1 : 0) > (took < round_us ? 0 : 3)) {
            read_us = now;
            round_us = took;
            round_16 = took * 16;
            alike = 1;
            on_time = true;
            odd = 0;
        // Held off, by a page of flash that is erased: this call is late or some didn't come. The reading went on as ever.
        } else {
            read_us = read_us + max((uint32_t)1, (took + round_us / 2) / round_us) * round_us;
            on_time = false;
        }
        called_us = now;
        last_took = took;
        rounds = rounds + 1;
        return false;
    }

    // ESP-IDF picks the bounce buffer to fill by the lowest bit of a count of its
    // interrupts. If an odd number of them is lost it fills the one that is going
    // out, and the picture stays ten rows too high until the next start: with
    // CONFIG_LCD_RGB_RESTART_IN_VSYNC, 5.5 starts each round with the first buffer but
    // doesn't set the count back (fixed later: espressif/esp-idf c0fb05b37e). It is private, so it
    // is looked for beside what we have just handed in, and left alone if it isn't there.
    // The last block belongs in the second buffer: then the count is even.
    struct Count { int next_px; size_t blocks, each_round; const void* sent; decltype(&read_through) through; const void *vsync, *empty; void* wire; };
    Count* volatile count = nullptr;
    void look_for_count(void) {
        const uint8_t* p = (const uint8_t*)io;
        for (const uint8_t* const end = p + heap_caps_get_allocated_size(io); p + sizeof(Count) <= end; p += alignof(Count)) {
            Count* c = (Count*)p;
            if (c->through == read_through && c->wire == this && !c->sent && !c->vsync && !c->empty && c->each_round == (size_t)(high / BLOCK) && !(c->each_round & 1)) count = c;
        }
    }
    void keep_step(void) {
        Count* c = count;
        if (c && !c->next_px && c->blocks & 1) { c->blocks++; slipped++; }
    }

    void listen(bool on) {
        esp_lcd_rgb_panel_event_callbacks_t c = {};
        count = nullptr;
        esp_lcd_rgb_panel_register_event_callbacks(io, &c, this);          // the driver takes the function before the pointer to us
        if (!on) return;
        c.on_frame_buf_complete = read_through;
        esp_lcd_rgb_panel_register_event_callbacks(io, &c, this);
        look_for_count();
    }

    // This picture's round: the reading was through at `base`, passes each row
    // once more by itself, and then has to find it written before it comes again.
    bool     begun = false, late = false;
    bool     blind = false, still = false;         // nobody knows where the reading is; it doesn't move at all
    uint32_t base = 0;
    int32_t  round = 0;
    uint32_t since = 0;                // when the painting began; what was waited doesn't count
    static const int32_t UNKNOWN = 1000000;
    int32_t  painting = UNKNOWN;       // us, what the world takes at most, copying and all; it forgets a slow picture within a second

    // After it was through: row y isn't read before this, and all above y have been after that.
    // The rows of the panel's own pause aren't known, but there are fewer than one in ten.
    int32_t earliest(int y) const { return round * y / high - SLACK; }
    int32_t latest(int y) const   { return round - (int64_t)round * 9 * (high - BLOCK + 1 - y) / (10 * high) + SLACK; }
    int32_t writing(int rows) const { return max(0, rows) * wide / 16; }    // us, taking 32 bytes a us
    bool    passed(int y) const { return blind || (int32_t)(micros() - base) >= latest(y); }

    // How much too early (us) a picture is through whose rows from y0 on go out from
    // now on, in the round of b; below 0 too late. The world's have to be painted
    // yet, the others wait already.
    int32_t room(uint32_t now, uint32_t b, int y0, int y1) const {
        float t = (int32_t)(now - b) + writing(y1 - y0) - round;
        float least = earliest(y0) - t;
        const int top = painted ? high : max(y0, world_y), end = max(top, world_y + world);
        t += writing(top - y0);
        least = min(least, earliest(max(top, 1) - 1) - t);
        if (end > top) t += painting * 1.1f * (end - top) / world + 2500;
        least = min(least, earliest(max(end, 1) - 1) - t);
        if (many && end < high) least = min(least, earliest(high - 1) - t - writing(high - end));
        return least;
    }
    void set_out(int y0, int y1) {
        begun = true;
        late = false;
        // Just opened: it is through twice within 46 ms, and then we know. Unless it stands still.
        const uint32_t from = micros();
        while (rounds < 2 && !still) { delay(1); still = micros() - from > 100000; }
        uint32_t n, last;
        do { n = rounds; last = read_us; round = round_us; } while (n != rounds);
        const uint32_t now = micros();
        waited_us += now - from;
        since += now - from;
        blind = n < 2 || round < 5000 || round > 60000 || (int32_t)(now - last) > 8 * round;
        if (blind) return;
        while ((int32_t)(now - last) > round * 3 / 2) last += round;       // no interrupt gets through while flash is erased, but the reading goes on
        // Still ahead of this round, behind it, or behind the next.
        int32_t best = INT32_MIN;
        for (int i = -1; i <= 1 && best < 0; i++) {
            const int32_t r = room(now, last + i * round, y0, y1);
            if (r > best) { best = r; base = last + i * round; }
        }
        // Too slow for all three: all at once when it is painted. Without a spare it tears, as far down as may be.
        if (best < 0 && !painted && spare) { whole = true; begun = false; }
    }
    void await(int y) {
        const uint32_t from = micros();
        while (!passed(y)) {
            const int32_t left = base + latest(y) - micros();
            if (left > 2 * round) blind = true;            // can't be
            else if (left > 2000) delay(left / 1000 - 1);
            else delayMicroseconds(max((int32_t)1, min(left, (int32_t)200)));
        }
        waited_us += micros() - from;
        since += micros() - from;
    }
    // Rows y0 to y1 may be written now. If they mustn't yet: false, or wait until they may.
    bool may_write(int y0, int y1, bool patient) {
        if (!whole && !begun) set_out(y0, y1);
        if (whole && !painted) return false;
        if (!begun) set_out(y0, y1);
        if (!passed(y1)) { if (!patient) return false; await(y1); }
        if (!blind && !late && (int32_t)(micros() - base) + writing(y1 - y0) > round + earliest(y0) + SLACK) { late = true; torn++; }
        return true;
    }

    // What waits, down to row y. False: it has to wait on.
    bool hand_over(int y, bool patient) {
        while (done_to < y) {
            const int from = done_to, to = min(y, from + 16);
            bool any = false;
            for (int i = 0; i < many; i++) {
                const Rect& r = waiting[i];
                const int y0 = max(from, (int)r.y), y1 = min(to, r.y + r.h);
                if (y0 >= y1) continue;
                if (!any && !may_write(from, to, patient)) return false;
                any = true;
                for (int row = y0; row < y1; row++) memcpy(fb + row * wide + r.x, spare + row * wide + r.x, r.w * 2);
            }
            done_to = to;
        }
        return true;
    }
    void write(uint16_t* to, const uint16_t* px, int rows) const {
        for (int j = 0; j < rows; j++) {
            // Two pixels at a time: whatever the world sends begins and ends at an even one (frames.c).
            uint16_t* d = to + (at.y + j) * wide + at.x;
            for (int n = at.w; n > 0; n -= 2, d += 2, px += 2) {
                const uint32_t p = *(const uint32_t*)px;
                *(uint32_t*)d = (p & 0x00ff00ff) << 8 | (p >> 8 & 0x00ff00ff);
            }
        }
    }
    void put_by(const uint16_t* px, int rows) {
        if (spare) write(spare, px, rows);
        if (spare && columns) return;  // all of it goes at the end
        if (spare && many) {
            Rect& r = waiting[many - 1];
            if (r.x == at.x && r.w == at.w && r.y + r.h == at.y) { r.h += rows; return; }
        }
        if (spare && many < WAITING) waiting[many++] = {at.x, at.y, at.w, (int16_t)rows};
        else write(fb, px, rows);
    }

public:
    bool open(const PanelStream& p) override {
        const PanelStream::Frame f = p.frame();
        fb = f.px;
        io = (esp_lcd_panel_handle_t)f.panel;
        wide = f.wide;
        high = f.high;
        if (!spare) spare = (uint16_t*)heap_caps_malloc(wide * high * 2 + WAITING * sizeof(Rect), MALLOC_CAP_SPIRAM);
        if (spare) waiting = (Rect*)(spare + wide * high);
        rounds = 0;
        still = false;
        painting = UNKNOWN;
        used = true;
        listen(true);
        return true;
    }
    void close(void) override {
        if (!used) return;
        used = false;
        listen(false);
        heap_caps_free(spare);
        spare = nullptr;
    }
    // Three rounds, for the first of them may have begun without its interrupts.
    void mend(void) override {
        if (used) return;
        rounds = 0;
        listen(true);
        for (const uint32_t from = micros(); rounds < 3 && micros() - from < 100000;) delay(1);
        listen(false);
    }
    void begin(void) override { many = done_to = 0; in_world = painted = whole = columns = begun = false; }
    void strips(bool down) override {
        in_world = true;
        columns = !down;
        whole = columns && spare;
        world_y = at.y;
        world = at.h;
        since = micros();
        if (columns && !spare) torn++;                     // each across all rows at once: it can't be helped
        if (!whole) return;
        waiting[0] = {0, 0, (int16_t)wide, (int16_t)high};
        many = 1;
    }
    void end(void) override {
        painted = true;
        hand_over(high, true);
        if (!begun) return;
        const int32_t now = micros() - since;
        painting = painting == UNKNOWN || now > painting ? now : painting + (now - painting) / 16;
    }

    void window(int x, int y, int w, int h) override { at = {(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h}; }
    void edge(int, uint8_t direction, int from, int to) override {
        if (direction == 0x2A) { at.x = from; at.w = to - from + 1; } else { at.y = from; at.h = to - from + 1; }
    }
    void pixels(int, const uint16_t* px, int n, bool) override {
        const int rows = n / at.w, foot = at.y + rows;
        if (!in_world || columns || !hand_over(foot, !spare) || !may_write(at.y, foot, !spare)) {
            put_by(px, rows);
            done_to = min(done_to, (int)at.y);
            return;
        }
        write(fb, px, rows);
        done_to = foot;
    }
    // The pixels are copied, so a strip is free at once.
    bool out(int) override   { return true; }
    void wait(int) override  {}
    void settle(void) override {}
};

template <class Wire> VoxelWire* ready(const PanelStream& p) {
    Wire* w = new Wire();
    if (w->open(p)) return w;
    delete w;
    return nullptr;
}

}  // namespace

VoxelWire* voxel_wire_open(const PanelStream& p) {
    static VoxelWire* wire;            // one for good, 1 to 3 KB, and only where somebody has the world on
    if (wire) return wire->open(p) ? wire : nullptr;
    switch (p.wire) {
        case PanelStream::QSPI: wire = ready<Qspi>(p); break;
        case PanelStream::SPI:  wire = ready<SpiDc>(p); break;
        case PanelStream::I80:  wire = ready<I80>(p); break;
        case PanelStream::RGB:  wire = ready<Rgb>(p); break;
    }
    return wire;
}
#endif
