// Controller mode: a host process (tools/simgrid) drives this sim over the
// socket in SIM_CTRL_FD, so many sims (one per panel size) can share one
// clock, one payload stream and one set of inputs.
//
// Time is virtual (arduino_shim.cpp): nothing runs between requests, and
// `advance` runs loop() until the clock has moved on, so a script of
// requests gives the same frames every time.
//
// One request per line; one reply line each ("ok ..." or "err ..."), and
// `frame` follows its line with the pixels:
//   hello                    ok <w> <h> <round> <buttons> <pwr> <minimal>
//   advance <ms>             ok <now_ms> <frame_version>
//   frame                    frame <w> <h> <brightness> <version> <bytes>\n + RGB565 LE
//   change <numbers>         frame, as above: the meters as the change to Voxel World draws them (ui_measure); err: no world on this panel
//                            numbers, for the rings of a round panel: both used, both paces, both levels, Fable, none, stale (VgNow)
//   payload <json>           ok      (delivered as the app's next BLE write)
//   link <0|1>               ok      (BLE connected / disconnected)
//   cmd <serial line>        ok      (typed into the serial console)
//   touch <x> <y> <0|1>      ok      (finger down at x,y / up)
//   button <boot|secondary|pwr> <0|1>   ok
//   battery <pct> <charging 0|1> <usb_only 0|1>   ok
//   quit                     ok, then exit
#include "board.h"
#include "sim_platform.h"
#include "../../hal/board_caps.h"
#include "../../hal/input_hal.h"
#include "../../display_geometry.h"
#include "../../fable.h"
#include "../../theme_palette.h"
#include "../../ui.h"
#include "../../voxel/world.h"
#include <lvgl.h>
#include <Arduino.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>

static int ctrl_fd = -2;

bool sim_ctrl_active(void) {
    if (ctrl_fd == -2) {
        const char* v = getenv("SIM_CTRL_FD");
        ctrl_fd = v && *v ? atoi(v) : -1;
    }
    return ctrl_fd >= 0;
}

static bool     touch_down = false;
static uint16_t touch_x = 0, touch_y = 0;
static bool     held[2] = { false, false };   // INPUT_BTN_PRIMARY, INPUT_BTN_SECONDARY

bool sim_ctrl_touch(uint16_t* x, uint16_t* y) {
    *x = touch_x;
    *y = touch_y;
    return touch_down;
}

bool sim_ctrl_button(int btn) { return btn >= 0 && btn < 2 && held[btn]; }

static void write_all(const void* buf, size_t len) {
    const uint8_t* p = (const uint8_t*)buf;
    while (len) {
        const ssize_t n = write(ctrl_fd, p, len);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) exit(0);   // host gone
        p += n;
        len -= (size_t)n;
    }
}

static void reply(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
static void reply(const char* fmt, ...) {
    char line[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(line, sizeof(line) - 1, fmt, ap);
    va_end(ap);
    if (n < 0) n = 0;
    if (n > (int)sizeof(line) - 2) n = sizeof(line) - 2;
    line[n++] = '\n';
    write_all(line, (size_t)n);
}

// One request line into `buf` (without the newline); false at EOF.
static bool read_line(char* buf, size_t cap) {
    static char   in[8192];
    static size_t have = 0;
    for (;;) {
        char* nl = (char*)memchr(in, '\n', have);
        if (nl) {
            size_t len = (size_t)(nl - in);
            if (len >= cap) len = cap - 1;
            memcpy(buf, in, len);
            buf[len] = 0;
            const size_t used = (size_t)(nl - in) + 1;
            memmove(in, in + used, have - used);
            have -= used;
            return true;
        }
        if (have == sizeof(in)) have = 0;   // overlong line: drop it
        const ssize_t n = read(ctrl_fd, in + have, sizeof(in) - have);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        have += (size_t)n;
    }
}

static void step_until(unsigned long target) {
    while ((long)(target - millis()) > 0 && !sim_should_quit()) {
        sim_pump();
        loop();
    }
}

static void* zeroed(unsigned n, int) { return calloc(1, n); }
// The first picture of the change, drawn from what is on the glass now.
static bool change_picture(uint16_t* to, int w, int h, const char* numbers) {
    static uint16_t* background;
    free(background);
    background = (uint16_t*)calloc((size_t)w * h, 2);
    vg_alloc = zeroed;
    vg_release = free;
    if (!vg_glass(w, h, board_caps().round_panel ? VG_ROUND : board_caps().corner_px) || !vg_init(background)) return false;
    static VgMeters m;
    VgNow n = {};
    lv_refr_now(NULL);
    ui_measure(&m);
    snprintf(n.clock, sizeof(n.clock), "%s%s%s", m.clock.s, m.half.s[0] ? " " : "", m.half.s);
    int used[2] = {}, level[2] = {1, 1}, fable = -1, none = m.count < 2, stale = 0;
    if (numbers) sscanf(numbers, "%d %d %f %f %d %d %d %d %d", &used[0], &used[1], &n.pace[0], &n.pace[1], &level[0], &level[1], &fable, &none, &stale);
    for (int r = 0; r < 2; r++) { n.used[r] = used[r]; n.level[r] = level[r]; }
    n.fable = fable;
    n.none = none;
    n.stale = stale;
    const uint32_t c[6] = {board_caps().round_panel ? theme_ring_track() : theme_hex(TH_BAR_BG), theme_hex(TH_GREEN), theme_hex(TH_AMBER), theme_hex(TH_RED), theme_fable_hex(), theme_hex(TH_TEXT)};     // as in voxel.cpp
    vg_colours(c);
    n.hour = -1;
    vg_now(&n);
    if (!vg_change(&m, 0)) return false;
    vg_step(0);
    vg_blocks_share();
    vg_prep();
    vg_shapes(0);
    vg_shapes(1);
    for (int y = 0; y < h; y += 16) vg_rows(y, y + 16 < h ? y + 16 : h, to + y * w, 0, w);
    for (int i = 0; i < w * h; i++) to[i] = (uint16_t)(to[i] << 8 | to[i] >> 8);      // as LVGL has it
    vg_change_end();
    vg_quit();
    return true;
}

static void handle(char* req) {
    char* arg = strchr(req, ' ');
    if (arg) *arg++ = 0;
    else arg = req + strlen(req);

    if (!strcmp(req, "hello")) {
        const BoardCaps& c = board_caps();
        const DisplayGeometry g = display_geometry();
        reply("ok %d %d %d %d %d %d", g.width, g.height, c.round_panel, c.button_count,
              c.has_pwr_button, c.minimal_ui);
    } else if (!strcmp(req, "advance")) {
        step_until(millis() + strtoul(arg, NULL, 10));
        uint8_t b;
        uint32_t v;
        sim_display_pixels(&b, &v);
        reply("ok %lu %u", millis(), (unsigned)v);
    } else if (!strcmp(req, "frame")) {
        uint8_t b;
        uint32_t v;
        const uint16_t* px = sim_display_pixels(&b, &v);
        const DisplayGeometry g = display_geometry();   // the turned size (SIM_TURNS)
        const size_t bytes = (size_t)g.width * g.height * 2;
        reply("frame %d %d %u %u %zu", g.width, g.height, b, (unsigned)v, bytes);
        write_all(px, bytes);
    } else if (!strcmp(req, "change")) {
        const DisplayGeometry g = display_geometry();
        const size_t bytes = (size_t)g.width * g.height * 2;
        uint16_t* const px = (uint16_t*)malloc(bytes);
        if (change_picture(px, g.width, g.height, arg)) {
            reply("frame %d %d 255 0 %zu", g.width, g.height, bytes);
            write_all(px, bytes);
        } else reply("err no world here");
        free(px);
    } else if (!strcmp(req, "payload")) {
        sim_ble_push(arg);
        reply("ok");
    } else if (!strcmp(req, "link")) {
        sim_ble_set_link(atoi(arg) != 0);
        reply("ok");
    } else if (!strcmp(req, "cmd")) {
        Serial.feed(arg);
        reply("ok");
    } else if (!strcmp(req, "touch")) {
        int x = 0, y = 0, down = 0;
        sscanf(arg, "%d %d %d", &x, &y, &down);
        const DisplayGeometry g = display_geometry();
        touch_x = (uint16_t)(x < 0 ? 0 : x >= g.width ? g.width - 1 : x);
        touch_y = (uint16_t)(y < 0 ? 0 : y >= g.height ? g.height - 1 : y);
        touch_down = down != 0;
        reply("ok");
    } else if (!strcmp(req, "button")) {
        char name[16] = "";
        int down = 0;
        sscanf(arg, "%15s %d", name, &down);
        if (!strcmp(name, "boot"))           held[INPUT_BTN_PRIMARY] = down != 0;
        else if (!strcmp(name, "secondary")) held[INPUT_BTN_SECONDARY] = down != 0;
        else if (!strcmp(name, "pwr"))       sim_set_pwr(down != 0);
        else { reply("err unknown button %s", name); return; }
        reply("ok");
    } else if (!strcmp(req, "battery")) {
        int pct = 87, chg = 0, usb = 0;
        sscanf(arg, "%d %d %d", &pct, &chg, &usb);
        sim_set_battery(pct, chg != 0, usb != 0);
        reply("ok");
    } else if (!strcmp(req, "quit")) {
        reply("ok");
        exit(0);
    } else {
        reply("err unknown request %s", req);
    }
}

void sim_ctrl_run(void) {
    setup();
    char req[4096];
    while (read_line(req, sizeof(req))) handle(req);
}
