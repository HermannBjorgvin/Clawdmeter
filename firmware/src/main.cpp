#include <Arduino.h>
#include "hal/console.h"
#include <Wire.h>
#include <lvgl.h>
#include <ArduinoJson.h>
#include <esp_heap_caps.h>
#include <driver/gpio.h>

#include "data.h"
#include "ui.h"
#include "ble.h"
#include "performer.h"
#include "mascot.h"
#include "clawd_director.h"
#include "usage_rate.h"
#include "signals.h"
#include "payload.h"
#include "minimal_mode.h"
#include "build_info.h"
#ifdef ARDUINO
#include "profile_store.h"
#endif
#include "idle.h"
#include "idle_cfg.h"
#include "brightness.h"
#include "clawd_prefs.h"
#include "perf.h"
#include "finger.h"
#include "slow_log.h"
#include "pair_hold.h"
#include "ota.h"
#include "ota_ui.h"
#include "display_geometry.h"
#include "rotation_transition.h"
#include "voxel/voxel.h"

#include "hal/board_caps.h"
#include "hal/display_hal.h"
#include "hal/touch_hal.h"
#include "hal/input_hal.h"
#include "button_action.h"
#include "hal/power_hal.h"
#include "hal/imu_hal.h"
#include "hal/sound_hal.h"
#include "hal/board_info_hal.h"

static UsageData usage = {};

// ---- LVGL draw buffers (partial render mode) ----
// PSRAM-equipped boards (S3) can comfortably hold larger strips. PSRAM-free
// boards (e.g. ESP32-C6) allocate from internal SRAM, so we shrink the strip
// — 480×20 RGB565 = 19 KB × 2 buffers = 38 KB, fits beside everything else.
static bool has_psram() {
#ifdef ARDUINO
    return heap_caps_get_total_size(MALLOC_CAP_SPIRAM) != 0;
#else
    return true;   // simulator
#endif
}
// What kept a round of loop() too long (`slow`). Only where there is memory to spare.
static SlowClock slow;
static uint16_t* buf1 = nullptr;
static uint16_t* buf2 = nullptr;

static uint32_t my_tick(void) { return millis(); }

static void my_flush_cb(lv_display_t* disp, const lv_area_t* area, uint8_t* px_map) {
    int32_t w = area->x2 - area->x1 + 1;
    int32_t h = area->y2 - area->y1 + 1;
    display_hal_draw_bitmap(area->x1, area->y1, w, h, (uint16_t*)px_map);
    lv_display_flush_ready(disp);
}

static void rounder_cb(lv_event_t* e) {
    lv_area_t* area = (lv_area_t*)lv_event_get_param(e);
    display_hal_round_area(&area->x1, &area->y1, &area->x2, &area->y2);
}

// Touch policy is driven by IDLE_WAKE_ON_TOUCH:
//   true  → a press edge while asleep wakes the device and the first touch is
//           swallowed (mirrors the button wake-consumption); a press while
//           awake counts as activity.
//   false → touch never counts as activity and is fully swallowed while the
//           panel is dark, so pets/sleeves can't wake it overnight and the
//           director can't act on taps nobody can see.
// A finger is on the panel (after the wake filter below); read by the
// touch-hold re-pair on boards without a PWR button.
static bool touch_down = false;

// The panel's one reader: LVGL's input device while the meters are up, the
// voxel world while it is.
static bool touch_sample(uint16_t* px, uint16_t* py) {
    static Finger finger;
    uint16_t x, y;
    bool pressed;
    const uint32_t t = micros();
    touch_hal_read(&x, &y, &pressed);
    slow.within(SLOW_TOUCH, micros() - t);
    // Only while Voxel World is on. Without it a touch is what the chip says, as it always was.
    if (voxel_get()) pressed = finger.reading(pressed, x, y, millis());
    else finger = {pressed, x, y, millis()};
    const bool raw_pressed = pressed;

    if (IDLE_WAKE_ON_TOUCH) {
        static bool touch_was = false;
        static bool touch_wake_swallowed = false;
        if (raw_pressed && !touch_was) {
            // Press edge — consume as wake if asleep.
            if (idle_consume_wake_press()) {
                touch_wake_swallowed = true;
                pressed = false;
            }
        } else if (!raw_pressed && touch_was) {
            // Release edge.
            if (touch_wake_swallowed) {
                touch_wake_swallowed = false;
                pressed = false;
            }
        } else if (raw_pressed && touch_wake_swallowed) {
            // Held finger through wake — keep hiding until release.
            pressed = false;
        }
        touch_was = raw_pressed;
    } else if (idle_is_asleep()) {
        pressed = false;
    }

    touch_down = pressed;
    *px = finger.x;
    *py = finger.y;
    return pressed;
}

static void my_touch_cb(lv_indev_t* indev, lv_indev_data_t* data) {
    uint16_t x, y;
    if (touch_sample(&x, &y)) {
        data->point.x = x;
        data->point.y = y;
        data->state = LV_INDEV_STATE_PRESSED;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

// Parse a JSON line into UsageData (payload.cpp holds the pure parser).
static bool parse_json(const char* json, UsageData* out) {
    const char* err = nullptr;
    if (!payload_parse(json, out, &err)) {
        device_console().printf("JSON parse error: %s\n", err ? err : "?");
        return false;
    }
    return true;
}

// Forget every bonded host and advertise again, so another computer (or
// this one, after removing the device) can pair. The PWR hold gesture, the
// touch hold on boards without PWR, and the `unpair` serial command all end
// here.
static void clear_pairing(const char* why) {
    device_console().printf("Pair: clearing bonds (%s), advertising\n", why);
    ble_clear_bonds();
    voxel_unpaired();
    ui_set_pair_hint(PAIR_HINT_CLEARED);
}

// ---- Serial command buffer ----
#define CMD_BUF_SIZE 80   // fits `theme` + the 66-digit palette
static char cmd_buf[CMD_BUF_SIZE];
static int cmd_pos = 0;

// The rounds of loop() that took too long, and on what. "glass": what was on it.
static void slow_print() {
    if (!slow.log) { device_console().println("{\"slow\":null}"); return; }
    device_console().printf("{\"slow\":%lu,\"now_ms\":%lu}\n", (unsigned long)slow.log->count, (unsigned long)millis());
    const SlowRound* r;
    for (int i = 0; (r = slow_round(slow.log, i)); i++) {
        device_console().printf("{\"at_ms\":%lu,\"ms\":%.1f", (unsigned long)r->at_ms, r->us / 1000.0f);
        for (int p = 0; p < SLOW_PARTS; p++) if (r->part[p]) device_console().printf(",\"%s\":%.1f", SLOW_NAMES[p], r->part[p] * .064f);
        device_console().printf(",\"glass\":\"%s%s\"%s}\n", r->what & 4 ? "dark" : r->what & 2 ? "change" : r->what & 1 ? "world" : "meters", r->what & 4 && r->what & 1 ? " world" : "", r->what & 8 ? ",\"finger\":1" : "");
    }
}

static void send_screenshot() {
    if (!has_psram()) {
        device_console().println("SCREENSHOT_UNSUPPORTED");
        return;
    }
#if LV_USE_SNAPSHOT
    const DisplayGeometry g = display_geometry();
    const uint32_t w = g.width;
    const uint32_t h = g.height;
    const uint32_t row_bytes = w * 2;
    const uint32_t buf_size = row_bytes * h;
    uint8_t* sbuf = (uint8_t*)heap_caps_malloc(buf_size, MALLOC_CAP_SPIRAM);
    if (!sbuf) {
        device_console().println("SCREENSHOT_ERR");
        return;
    }

    lv_draw_buf_t draw_buf;
    lv_draw_buf_init(&draw_buf, w, h, LV_COLOR_FORMAT_RGB565, row_bytes, sbuf, buf_size);

    // LVGL doesn't know what the voxel world drew.
    bool drawn = voxel_shown() && w * h == (uint32_t)board_caps().width * board_caps().height &&
                 voxel_screenshot((uint16_t*)sbuf);

    // The update screen covers everything from the top layer, which a
    // snapshot of the active screen leaves out.
    lv_obj_t* shown = ota_ui_visible() ? lv_layer_top() : lv_screen_active();
    if (!drawn) drawn = lv_snapshot_take_to_draw_buf(shown, LV_COLOR_FORMAT_RGB565, &draw_buf) == LV_RESULT_OK;
    if (!drawn) {
        heap_caps_free(sbuf);
        device_console().println("SCREENSHOT_ERR");
        return;
    }

    device_console().printf("SCREENSHOT_START %lu %lu %lu\n",
        (unsigned long)w, (unsigned long)h, (unsigned long)buf_size);
    device_console().flush();
    // The USB console gives up a write when the computer doesn't read for a
    // tenth of a second; it goes on from there.
    uint32_t moved = millis();
    for (uint32_t sent = 0; sent < buf_size && millis() - moved < 3000;) {
        const size_t n = device_console().write(sbuf + sent, buf_size - sent > 4096 ? 4096 : buf_size - sent);
        if (n) moved = millis(); else delay(5);
        sent += n;
    }
    device_console().flush();
    device_console().println();
    device_console().println("SCREENSHOT_END");
    heap_caps_free(sbuf);
#endif
}

// One JSON line identifying this build, for the desktop flasher's first
// detection probe. Keys are fixed: env, ver, rev, link.
// `ro` (the orientation shown, -1 = auto) only on boards that turn; older
// apps ignore it.
static void send_info() {
    char ro[16] = "";
    if (board_caps().orient_turns) snprintf(ro, sizeof(ro), ",\"ro\":%d", (int)rotation_get());
    device_console().printf("{\"env\":\"%s\",\"ver\":\"%s\",\"rev\":\"%s\",\"link\":\"ble\"%s}\n",
                  CLAWD_ENV, CLAWD_VERSION, board_hal_rev(), ro);
}

static void check_serial_cmd() {
    while (device_console().available()) {
        char c = device_console().read();
        if (c == '\n' || c == '\r') {
            cmd_buf[cmd_pos] = '\0';
            if (strcmp(cmd_buf, "screenshot") == 0) send_screenshot();
            else if (strcmp(cmd_buf, "chime") == 0 || strcmp(cmd_buf, "buzz") == 0) sound_hal_chime();
            else if (strncmp(cmd_buf, "chime ", 6) == 0) {
                // Dev tool for tuning a board's speaker: `chime <gain> [volume]`,
                // e.g. `chime 0.6 70` (until reboot).
                float g = 0;
                int v = -1;
                if (sscanf(cmd_buf + 6, "%f %d", &g, &v) >= 1) {
                    sound_hal_tune(g, v);
                    device_console().printf("{\"chime\":{\"gain\":%.2f,\"volume\":%d}}\n", g, v);
                } else {
                    device_console().println("usage: chime [<gain 0..1> [<volume 0..100>]]");
                }
            }
            else if (strcmp(cmd_buf, "info") == 0)  send_info();
            else if (strcmp(cmd_buf, "perf") == 0)  perf_print();
            else if (strcmp(cmd_buf, "slow") == 0)  slow_print();
            else if (strcmp(cmd_buf, "slow clear") == 0) { if (slow.log) slow.log->count = 0; }
            else if (strcmp(cmd_buf, "ble") == 0) ble_print_status();
            else if (strcmp(cmd_buf, "disconnect") == 0) ble_disconnect_all();
            else if (strcmp(cmd_buf, "unpair") == 0) {
                clear_pairing("serial");
                device_console().println("{\"unpair\":true}");
            }
            else if (strcmp(cmd_buf, "liveliness") == 0 || strncmp(cmd_buf, "liveliness ", 11) == 0) {
                // QA: `liveliness [1-5]` (until the app sends its own).
                if (cmd_buf[10] == ' ') liveliness_set(atoi(cmd_buf + 11));
                device_console().printf("{\"liveliness\":%d}\n", liveliness_get());
            }
            else if (strcmp(cmd_buf, "attention_anim") == 0 || strncmp(cmd_buf, "attention_anim ", 15) == 0) {
                // QA: `attention_anim [seconds]` (0 = off; until the app sends its own).
                if (cmd_buf[14] == ' ') attn_anim_set(atoi(cmd_buf + 15));
                device_console().printf("{\"attention_anim\":%d}\n", attn_anim_get());
            }
            else if (strcmp(cmd_buf, "buttons") == 0) {
                // QA: what the primary, secondary and PWR buttons do (`k1`..`k3`).
                device_console().printf("{\"k1\":%ld,\"k2\":%ld,\"k3\":%ld}\n",
                              (long)button_action_get(BTN_SLOT_PRIMARY),
                              (long)button_action_get(BTN_SLOT_SECONDARY),
                              (long)button_action_get(BTN_SLOT_PWR));
            }
            else if (strcmp(cmd_buf, "pace_marker") == 0 || strncmp(cmd_buf, "pace_marker ", 12) == 0) {
                // QA: `pace_marker [0|1]` (until the app sends its own).
                if (cmd_buf[11] == ' ') pace_marker_set(atoi(cmd_buf + 12) != 0);
                device_console().printf("{\"pace_marker\":%s}\n", pace_marker_get() ? "true" : "false");
            }
            else if (strcmp(cmd_buf, "reset_time") == 0 || strncmp(cmd_buf, "reset_time ", 11) == 0) {
                // QA: `reset_time [0-2]` (reset_time.h; until the app sends its own).
                if (cmd_buf[10] == ' ') reset_time_set(reset_time_mode_clamp(atoi(cmd_buf + 11)));
                device_console().printf("{\"reset_time\":%d}\n", (int)reset_time_get());
            }
            else if (strcmp(cmd_buf, "screensaver") == 0 || strncmp(cmd_buf, "screensaver ", 12) == 0) {
                // QA: `screensaver [minutes]` (0 = never; until the app sends its own).
                if (cmd_buf[11] == ' ') screensaver_set(atoi(cmd_buf + 12));
                device_console().printf("{\"screensaver\":%d}\n", screensaver_get());
            }
            else if (strcmp(cmd_buf, "tap_face") == 0 || strncmp(cmd_buf, "tap_face ", 9) == 0) {
                // QA: `tap_face [0|1]` (until the app sends its own).
                if (cmd_buf[8] == ' ') tap_face_set(atoi(cmd_buf + 9) != 0);
                device_console().printf("{\"tap_face\":%s}\n", tap_face_get() ? "true" : "false");
            }
            else if (strcmp(cmd_buf, "display_sleep") == 0 || strncmp(cmd_buf, "display_sleep ", 14) == 0) {
                // QA: `display_sleep [0-2]` (display_sleep.h; until the app sends its own).
                if (cmd_buf[13] == ' ') display_sleep_set(display_sleep_mode_clamp(atoi(cmd_buf + 14)));
                device_console().printf("{\"display_sleep\":%d,\"quiet\":%s}\n", (int)display_sleep_get(),
                              idle_in_quiet_hours() ? "true" : "false");
            }
            else if (strncmp(cmd_buf, "quiet_hours ", 12) == 0) {
                // QA: `quiet_hours <begin> <end>`, the minutes until they next
                // begin and end (`qs`/`qe`; until the app sends its own).
                int begins = 0, ends = 0;
                sscanf(cmd_buf + 12, "%d %d", &begins, &ends);
                idle_set_quiet_hours(quiet_hours_clamp(begins, ends));
                device_console().printf("{\"quiet\":%s}\n", idle_in_quiet_hours() ? "true" : "false");
            }
            else if (strcmp(cmd_buf, "rotation") == 0 || strncmp(cmd_buf, "rotation ", 9) == 0) {
                // QA: `rotation [auto|0-3]`, the `ro` setting (until the app sends its own).
                if (cmd_buf[8] == ' ') {
                    const char* arg = cmd_buf + 9;
                    char* end = nullptr;
                    const long v = strtol(arg, &end, 10);
                    if (strcasecmp(arg, "auto") == 0) rotation_set(ROTATION_AUTO);
                    else if (end != arg && *end == '\0' && v >= 0 && v <= 3) rotation_set((int8_t)v);
                    else device_console().println("usage: rotation [auto|0-3]");
                }
                // Applied on the next loop (display_hal_tick); `size` and
                // `relayouts` are what the panel showed when this was read.
                const DisplayGeometry g = display_geometry();
                device_console().printf("{\"rotation\":%d,\"quadrant\":%u,\"turns\":%u,\"auto\":%u,"
                              "\"size\":\"%dx%d\",\"relayouts\":%lu,\"internal_free\":%lu}\n",
                              (int)rotation_get(), (unsigned)display_rotation_quadrant(),
                              (unsigned)board_caps().orient_turns, (unsigned)board_caps().orient_auto,
                              g.width, g.height, (unsigned long)display_geometry_relayouts(),
                              (unsigned long)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
            }
            else if (strcmp(cmd_buf, "theme") == 0 || strncmp(cmd_buf, "theme ", 6) == 0) {
                // QA: `theme [hex]`, the `th` string (theme_palette.h; until the app sends its own).
                uint32_t p[TH_COUNT];
                if (cmd_buf[5] == ' ' && theme_parse_hex(cmd_buf + 6, p)) theme_set(p);
                char hex[THEME_HEX_LEN + 1];
                for (int i = 0; i < TH_COUNT; i++) p[i] = theme_hex((ThemeColor)i);
                theme_format_hex(p, hex);
                device_console().printf("{\"theme\":\"%s\"}\n", hex);
            }
            else if (strncmp(cmd_buf, "ota_ui ", 7) == 0) {
                // QA: `ota_ui <0-100>` shows the firmware-update screen at that
                // percentage, `ota_ui off` hides it (only while no update runs).
                const bool off = strcmp(cmd_buf + 7, "off") == 0;
                const bool ask = strcmp(cmd_buf + 7, "confirm") == 0;
                if (!ota_active()) {
                    if (off) ota_ui_hide();
                    else if (ask) ota_ui_show(OTA_UI_CONFIRM, 24);
                    else ota_ui_show(OTA_UI_RECEIVING, atoi(cmd_buf + 7));
                }
                device_console().printf("{\"ota_ui\":%s}\n", ota_ui_visible() ? "true" : "false");
            }
            else if (strcmp(cmd_buf, "ota_allow") == 0) {
                // QA: allow a firmware update waiting on the board, as a tap
                // or a button press does (USB access can flash it anyway).
                device_console().printf("{\"ota_allow\":%s}\n", ota_allow() ? "true" : "false");
            }
            else if (strcmp(cmd_buf, "voxel") == 0 || strncmp(cmd_buf, "voxel ", 6) == 0) {
                // QA: `voxel [0|1|tap|stop [<s>]|go|slow <n>|next|fps|level <-2..2>|weather [<0..2>|<cover %> <fall %>]|town [<0..5999> [<wear 0..100>]|auto]|alert <text>]`
                // (the setting until the app sends its own), and how it runs.
                if (!voxel_command(cmd_buf[5] == ' ' ? cmd_buf + 6 : ""))
                    device_console().println("usage: voxel [0|1|tap|stop [<s>]|go|slow <n>|next|fps|level <-2..2>|weather [<0..2>|<cover %> <fall %>]|town [<0..5999> [<wear 0..100>]|auto]|alert <text>]");
                // As a finger: it has its effect before anything that comes after it.
                cmd_pos = 0;
                return;
            }
            else if (strncmp(cmd_buf, "clawd ", 6) == 0) {
                const bool ok = director_debug(cmd_buf + 6);
                device_console().printf("{\"clawd\":\"%s\",\"ok\":%s}\n", cmd_buf + 6, ok ? "true" : "false");
            }
            else if (cmd_pos > 0) board_serial_command(cmd_buf);
            cmd_pos = 0;
        } else if (cmd_pos < CMD_BUF_SIZE - 1) {
            cmd_buf[cmd_pos++] = c;
        }
    }
}

// The panel turned between portrait and landscape (display_geometry.h):
// rebuild everything laid out from the size, in place. BLE, the data and the
// settings are untouched.
static void relayout(void) {
    ui_relayout();          // meters, corner mascot, performer
    director_relayout();    // face, and every beat back to rest
    ota_ui_relayout();      // the update overlay, if built
    ui_update_ble_status(ble_get_state(), ble_get_device_name(), ble_get_mac_address());
}

// Each board provides this. Must bring up the shared I2C bus (Wire.begin
// with the board's SDA/SCL pins) and any board-private hardware that has
// to settle before display/touch (e.g. an IO expander gating the LCD
// reset line). Called exactly once at the start of setup().
extern "C" void board_init(void);

void setup() {
    // Install the GPIO ISR service first, before Serial and the drivers start
    // their interrupts. On dual-core chips the install runs esp_intr_alloc on
    // the ipc task, whose stack is 1 KB, and an interrupt landing mid-install
    // can overflow it (a boot panic, #264); this early, that is rare.
    // attachInterrupt() accepts the service already being installed.
    gpio_install_isr_service(ARDUINO_ISR_FLAG);

#ifdef ARDUINO
    profile_store_init();
#endif
    console_begin();
#ifdef ARDUINO
    device_console().println(profile_store_marker());
#endif
    delay(300);
    device_console().println("{\"ready\":true}");

    board_init();

    display_hal_init();
    display_hal_begin();
    idle_init();        // takes over panel brightness and starts the idle timer
    brightness_init();  // load the user's saved brightness level and apply via idle

    power_hal_init();
    imu_hal_init();
    sound_hal_init();
    touch_hal_init();

    // The saved orientation, before anything is sized: a board left in
    // landscape boots straight into it (the panel switches here, and LVGL
    // and the meters are built at the turned size).
    display_geometry_init();
    rotation_init();
    display_hal_tick();

    // ---- LVGL ----
    const DisplayGeometry geo = display_geometry();
    const int W = geo.width;
    const int H = geo.height;
    // Strips wide enough for any orientation the board supports, so a turn
    // never reallocates them (display_geometry.h).
    const int BUF_W = display_geometry_max_width();

    lv_init();
    lv_tick_set_cb(my_tick);

    const bool external = has_psram();
    if (external && (slow.log = (SlowLog*)heap_caps_malloc(sizeof(SlowLog), MALLOC_CAP_SPIRAM))) *slow.log = {};
    const uint32_t strip_bytes = BUF_W * (external ? 40 : 20) * sizeof(uint16_t);
    const uint32_t caps = external ? MALLOC_CAP_SPIRAM : (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    buf1 = (uint16_t*)heap_caps_malloc(strip_bytes, caps);
    buf2 = (uint16_t*)heap_caps_malloc(strip_bytes, caps);
    if (!buf1 || !buf2) abort();  // never accept a pending OTA without draw buffers

    lv_display_t* disp = lv_display_create(W, H);
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
    lv_display_set_flush_cb(disp, my_flush_cb);
    lv_display_set_buffers(disp, buf1, buf2, strip_bytes,
                           LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_add_event_cb(disp, rounder_cb, LV_EVENT_INVALIDATE_AREA, NULL);
    perf_attach(disp, LV_DEF_REFR_PERIOD);

    lv_indev_t* indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, my_touch_cb);

    ota_init();         // before ble_init: the INFO characteristic reports the update slot
    ble_init();
    input_hal_init();

    theme_prefs_load();  // the saved palette, so the meters are built in it
    ui_init();
    ui_update_ble_status(ble_get_state(), ble_get_device_name(), ble_get_mac_address());
    ui_update_battery(power_hal_battery_pct(), power_hal_is_charging(), power_hal_is_vbus_in());
    director_init();    // rooms + beats; boots on the meters (home)
    clawd_prefs_init();  // the saved device settings, before the app says otherwise
    voxel_init();
    display_geometry_attach(disp, relayout);   // from here a turn resizes live

    device_console().printf("Dashboard ready (%s, %dx%d) %lu ms after boot, waiting for data on BLE...\n",
        board_caps().name, W, H, (unsigned long)millis());
}

static ble_state_t last_ble_state = BLE_STATE_INIT;
static int shown_group = 0;   // mood group last logged

// Hold-to-pair gesture: hold the PWR button ~3s, then RELEASE → clear all BLE
// bonds and re-advertise. Clearing on *release* (not while held) is deliberate:
// holding to power the device OFF (AXP hardware shutdown at 8s) must not wipe
// the bond — a power-off hold never releases before shutdown. To stop a
// "chicken-out" release just before 8s from pairing, the gesture disarms at 6s.
//
//   ~1.5s long-press edge → PENDING
//   3.0s (+1500)          → ARMED   (release from here clears bonds)
//   6.0s (+4500)          → DISARMED (no clear; AXP powers off at 8s)
#define PAIR_ARM_AFTER_LONG_MS    1500   // 3.0s total
#define PAIR_DISARM_AFTER_LONG_MS 4500   // 6.0s total
enum pair_state_t { PAIR_IDLE, PAIR_PENDING, PAIR_ARMED };
static pair_state_t pair_state        = PAIR_IDLE;
static uint32_t     pair_long_seen_ms = 0;

static void pair_tick(void) {
    // The update screen takes the button: clearing the bonds under it would
    // end the update. Drain the edges so a hold doesn't arm once it's gone.
    if (ota_ui_visible()) {
        if (pair_state != PAIR_IDLE) device_console().println("Pair: cancelled, a firmware update is on screen");
        pair_state = PAIR_IDLE;
        (void)power_hal_pwr_long_pressed();
        (void)power_hal_pwr_released();
        return;
    }
    if (pair_state == PAIR_IDLE && power_hal_pwr_long_pressed()) {
        pair_state = PAIR_PENDING;
        pair_long_seen_ms = millis();
        (void)power_hal_pwr_released();  // drain any stale release edge
        device_console().println("PWR long-press: hold to ~3s then release to pair");
        return;
    }
    if (pair_state == PAIR_IDLE) return;

    if (power_hal_pwr_released()) {
        if (pair_state == PAIR_ARMED) {
            clear_pairing("PWR hold");
        } else {
            device_console().println("Pair: released too early — cancelled");
        }
        pair_state = PAIR_IDLE;
        return;
    }

    uint32_t held = millis() - pair_long_seen_ms;
    if (pair_state == PAIR_PENDING && held >= PAIR_ARM_AFTER_LONG_MS) {
        pair_state = PAIR_ARMED;
        device_console().println("Pair: armed — release to pair");
    } else if (pair_state == PAIR_ARMED && held >= PAIR_DISARM_AFTER_LONG_MS) {
        pair_state = PAIR_IDLE;  // power-off territory; don't pair
        device_console().println("Pair: disarmed (holding toward power-off)");
    }
}

// Boards without a PWR button: a 5 s touch hold on the pairing hint clears
// the bonds (pair_hold.h). Only counts while the hint is what you see.
static PairHold touch_hold = { PAIR_HOLD_UP, false, 0 };

static void touch_pair_tick(void) {
    if (board_caps().has_pwr_button) return;
    // Taps on the hint don't make Clawd peek (the face would cover it).
    director_set_pairing_touch(ui_pair_hint_visible());
    const bool enabled = pair_hint_seen({.hint = ui_pair_hint_visible(), .meters = director_room() == ROOM_METERS, .asleep = idle_is_asleep(),
                                         .update = ota_ui_visible(), .world = voxel_shown()});
    switch (pair_hold_step(&touch_hold, enabled, touch_down, millis())) {
    case PAIR_HOLD_HOLDING:
        device_console().println("Pair: touch hold, keep holding to clear the pairing");
        ui_set_pair_hint(PAIR_HINT_HOLDING);
        break;
    case PAIR_HOLD_CANCEL:
        device_console().println("Pair: touch hold released early, cancelled");
        ui_set_pair_hint(PAIR_HINT_NORMAL);
        break;
    case PAIR_HOLD_FIRE:
        clear_pairing("touch hold");
        break;
    case PAIR_HOLD_NONE:
        break;
    }
}

// A button's configured action (button_action.h). On press it taps the keys,
// or keeps them down until release (`hold`), or taps a volume key now and
// again while held (`repeat`); brightness fires once. Held keys live in
// `kb_held` per button, so every report carries all of them.
struct ButtonRun {
    uint16_t repeat_usage;    // consumer usage being repeated, 0 = none
    uint32_t next_repeat_ms;
};

static KeyboardHeld kb_held = {};

static void kb_send(uint8_t extra_mods, uint8_t extra_key) {
    uint8_t report[8];
    keyboard_report(&kb_held, extra_mods, extra_key, report);
    ble_keyboard_report(report);
}

static void button_run_press(ButtonSlot slot, ButtonRun* r, int32_t action, bool can_hold) {
    const ButtonBinding b = button_action_decode(action);
    switch (b.kind) {
    case BTN_KIND_KEY:
        // Modifiers first, then the key: some hosts miss a modifier that
        // arrives in the same report as the key.
        if (b.modifiers) kb_send(b.modifiers, 0);
        if (b.hold && can_hold) {
            kb_held.mods[slot] = b.modifiers;
            kb_held.keys[slot] = b.key;
            kb_send(0, 0);
        } else {
            kb_send(b.modifiers, b.key);
            if (b.modifiers) kb_send(b.modifiers, 0);
            kb_send(0, 0);
        }
        break;
    case BTN_KIND_CONSUMER:
        ble_consumer_press(b.consumer);
        ble_consumer_release();
        if (b.repeat && can_hold) {
            r->repeat_usage = b.consumer;
            r->next_repeat_ms = millis() + BTN_REPEAT_DELAY_MS;
        }
        break;
    case BTN_KIND_BRIGHTNESS:
        brightness_cycle();
        break;
    case BTN_KIND_NEXT_ACCOUNT:
        // The app picks the account and sends its numbers (and name, `an`).
        ble_send_next_account();
        break;
    case BTN_KIND_WORLD_METERS:
        voxel_swap();
        break;
    default:
        break;
    }
}

static void button_run_tick(ButtonRun* r) {
    if (!r->repeat_usage || (int32_t)(millis() - r->next_repeat_ms) < 0) return;
    ble_consumer_press(r->repeat_usage);
    ble_consumer_release();
    r->next_repeat_ms = millis() + BTN_REPEAT_INTERVAL_MS;
}

static void button_run_release(ButtonSlot slot, ButtonRun* r) {
    if (kb_held.keys[slot]) {
        // The key first, then its modifiers.
        kb_held.keys[slot] = 0;
        if (kb_held.mods[slot]) kb_send(0, 0);
        kb_held.mods[slot] = 0;
        kb_send(0, 0);
    }
    *r = ButtonRun{};
}

// The button nearest to a tap on a board without touch: BOOT, or the PWR key
// where that is the only one.
static ButtonSlot main_button(void) { return board_caps().button_count ? BTN_SLOT_PRIMARY : BTN_SLOT_PWR; }
static MainPress main_presses = {};

// What comes before a button's action. True: it took the press, which does
// nothing else then. A dark panel wakes; an update's question takes it, and the
// rest of the update screen swallows it (no key, no alert dismissed behind it);
// on a board without touch the main button dismisses an alert. Any press also
// tells the director you're here.
static bool press_taken(ButtonSlot slot) {
    const bool main = slot == main_button() || slot == BTN_SLOT_PRIMARY;
    const bool taken = idle_consume_wake_press() || ota_button_press() || ota_ui_visible() ||
                       (main && !board_caps().has_touch && voxel_dismiss()) || director_button(main);
    if (taken && main) main_press_taken(&main_presses);
    return taken;
}

// A press nothing else took: the button's action, or, the second of two on a
// main button that stands in for the tap, over to Voxel World or back. True:
// it was that one, and its release has nothing to do.
static bool button_press(ButtonSlot slot, ButtonRun* r, int32_t action, bool can_hold) {
    if (slot == main_button()) {
        const bool swaps = !board_caps().has_touch && voxel_can_swap();
        switch (main_press(&main_presses, swaps, button_action_decode(action), can_hold, millis())) {
        case MAIN_PRESS_WAIT: return false;
        case MAIN_PRESS_SWAP: voxel_swap(); return true;
        case MAIN_PRESS_RUN:  break;
        }
    }
    button_run_press(slot, r, action, can_hold);
    return false;
}

void loop() {
    slow.begin(micros());
    idle_tick();
    ota_ui_tick();   // before drawing: back over anything raised since (the screensaver face)
    // Either the voxel world has the panel or the meters do, never both: the
    // widgets, the corner Clawd and the director stand still behind it.
    static bool voxel_was = false;
    const bool voxel = voxel_tick();
    if (voxel != voxel_was) {
        voxel_was = voxel;
        if (voxel) {
            director_alert_clear();
            if (!voxel_changing()) relayout();      // at rest behind it, for the way back
        } else {
            // A finger that is still down has had its effect.
            if (lv_indev_t* touch = lv_indev_get_next(NULL)) lv_indev_wait_release(touch);
            if (!voxel_handed_over()) relayout();
            lv_obj_invalidate(lv_screen_active());
            if (voxel_alert_text()[0]) director_alert(voxel_alert_text());
        }
    }
    if (voxel) {
        uint16_t tx, ty;
        const bool down = touch_sample(&tx, &ty);
        voxel_touch(down, tx);
    } else {
        lv_timer_handler();
        ui_tick_anim();
    }
    slow.done(SLOW_DRAW, micros());
    ble_tick();
    ota_tick();
    slow.done(SLOW_BLE, micros());
    power_hal_tick();
    slow.done(SLOW_POWER, micros());
    imu_hal_tick();
    slow.done(SLOW_IMU, micros());
    sound_hal_tick();
    slow.done(SLOW_SOUND, micros());
    if (!voxel) {
        performer_tick();
        mascot_tick();
        director_tick();
    }
    // Both asked every time: one that was given up during a change of screens
    // must not come out as a dismissal later.
    const bool ended_there = director_take_dismissed(), ended_here = voxel_take_dismissed();
    if (voxel ? ended_here : ended_there) ble_send_dismiss();
    if (!voxel && ended_there) voxel_alert_clear();   // seen on the meters: nothing left to tell there either
    // Rotation transition (blank + ramp) would fight the idle fade — skip
    // ticks while the panel is dark. A rotation that happens during sleep
    // is detected by the next tick after wake and ramped in then.
    // A turn waits for the change to or from the voxel world to end; one that
    // has begun goes on.
    if (!idle_is_asleep() && !(voxel_changing() && !rotation_transition_state.ramp_step)) display_hal_tick();
    slow.done(SLOW_DISPLAY, micros());

    // ---- Physical buttons ----
    //   PRIMARY   → its configured action (`k1`; default HID Space held,
    //               Claude Code voice-mode PTT)
    //   SECONDARY → its configured action (`k2`; default HID Shift+Tab; only
    //               if the board has one)
    //   PWR       → short press: its configured action (`k3`; default cycle
    //               brightness; always a tap, as the press registers on
    //               release); hold ~3s + release: pairing mode
    // Any press also tells the director you're here (wakes the screensaver).
    // First press from sleep is consumed as a wake-only event by
    // idle_consume_wake_press(); the normal action fires from the second
    // press. Activity bookkeeping happens inside idle_consume_wake_press
    // so no separate idle_note_activity() call is needed here.
    // Without a touchscreen the main button stands in for the tap: it
    // dismisses an alert first, and pressed twice it goes between Voxel World
    // and the meters. An update's question comes before both.
    {
        static bool primary_was = false;
        static bool primary_wake_swallowed = false;
        static ButtonRun primary_run = {};
        bool primary_now = input_hal_is_held(INPUT_BTN_PRIMARY);
        // No second press came: the first one's action runs now, held if the
        // button still is. A press an alert took since is not that one.
        if (main_press_due(&main_presses, millis()) && !ota_ui_visible())
            button_run_press(main_button(), &primary_run, button_action_get(main_button()),
                             primary_was && primary_now && !primary_wake_swallowed);
        if (primary_now != primary_was) {
            if (primary_now) {
                primary_wake_swallowed = press_taken(BTN_SLOT_PRIMARY) ||
                    button_press(BTN_SLOT_PRIMARY, &primary_run, button_action_get(BTN_SLOT_PRIMARY), true);
            } else {
                if (primary_wake_swallowed) primary_wake_swallowed = false;
                else                        button_run_release(BTN_SLOT_PRIMARY, &primary_run);
            }
            primary_was = primary_now;
        } else if (primary_now) {
            button_run_tick(&primary_run);
        }

        if (board_caps().button_count >= 2) {
            static bool secondary_was = false;
            static bool secondary_wake_swallowed = false;
            static ButtonRun secondary_run = {};
            bool secondary_now = input_hal_is_held(INPUT_BTN_SECONDARY);
            if (secondary_now != secondary_was) {
                if (secondary_now) {
                    secondary_wake_swallowed = press_taken(BTN_SLOT_SECONDARY) ||
                        button_press(BTN_SLOT_SECONDARY, &secondary_run, button_action_get(BTN_SLOT_SECONDARY), true);
                } else {
                    if (secondary_wake_swallowed) secondary_wake_swallowed = false;
                    else                          button_run_release(BTN_SLOT_SECONDARY, &secondary_run);
                }
                secondary_was = secondary_now;
            } else if (secondary_now) {
                button_run_tick(&secondary_run);
            }
        }

        // The press registers on release, so its action runs once. A board
        // without a PWR button may still report a press (the T4-S3 makes one
        // from a long BOOT hold): that stays brightness, as the app offers no
        // PWR field there.
        if (power_hal_pwr_pressed() && !press_taken(BTN_SLOT_PWR)) {
            ButtonRun pwr_run = {};
            const int32_t action = board_caps().has_pwr_button ? button_action_get(BTN_SLOT_PWR)
                                                               : (int32_t)BTN_ACT_BRIGHTNESS;
            button_press(BTN_SLOT_PWR, &pwr_run, action, false);
        }

        pair_tick();
        touch_pair_tick();
    }

    ble_state_t bs = ble_get_state();
    if (bs != last_ble_state) {
        last_ble_state = bs;
        idle_set_computer_linked(bs == BLE_STATE_CONNECTED);
        ui_update_ble_status(bs, ble_get_device_name(), ble_get_mac_address());
    }

    static int  last_pct      = -2;
    static bool last_charging = false;
    static bool last_vbus     = false;
    int  pct      = power_hal_battery_pct();
    bool charging = power_hal_is_charging();
    bool vbus     = power_hal_is_vbus_in();
    if (pct != last_pct || charging != last_charging || vbus != last_vbus) {
        if (pct != last_pct) ble_set_battery_level(pct);
        last_pct = pct;
        last_charging = charging;
        last_vbus = vbus;
        ui_update_battery(pct, charging, vbus);
    }

    check_serial_cmd();

    if (ble_has_data()) {
        if (parse_json(ble_get_data(), &usage)) {
            long& told = usage.clock_epoch > 0 ? usage.clock_epoch : usage.reset_epoch;
            if (told > 0) {
                static long     at;
                static uint32_t at_ms;
                if (at > 0) told = clock_steady(told, at + (long)((millis() - at_ms) / 1000));
                at = told;
                at_ms = millis();
            }
            // Fast + slow clock bookkeeping: rate sample (replays skipped),
            // hook activity lift, event dedupe. See signals.h.
            const SignalsUpdate sig = signals_ingest(&usage);
            // The account on the device; another one (a button, the app's
            // choice, its most recent account changing) is named for a moment.
            ui_set_account(usage.account, usage.account_auto, sig.account_switched);
            const bool session_reset = sig.session_reset;
            const int g_before = sig.group_before;
            const int g_after  = sig.group_after;
            shown_group = g_after;
            if (sig.event_fired)
                device_console().printf("[%lu] hook event '%c' (#%lu)\n", (unsigned long)millis(),
                              sig.event ? sig.event : '?', (unsigned long)sig.event_seq);
            // Display sleep first: the quiet hours this payload brings also
            // decide whether its own chimes sound.
            if (usage.display_sleep >= 0) display_sleep_set((DisplaySleepMode)usage.display_sleep);
            if (usage.quiet_hours.begins_in_min) idle_set_quiet_hours(usage.quiet_hours);
            // 5-hour session limit refilled → ding so the user knows they can
            // use Claude again (no-op on boards without sound). Gated on the
            // app's opt-in `c` (reset_chime); the `chime` serial cmd ignores it.
            if (session_reset && usage.chime && !idle_in_quiet_hours()) {
                device_console().println("session reset detected — chime");
                sound_hal_chime();
            }
            // Claude Code hook fired on the host: the same ding. Not gated on
            // `c`: the app only sets `b` when its alert chime is on.
            if (usage.beep && !idle_in_quiet_hours()) {
                device_console().println("attention — chime");
                sound_hal_chime();
            }
            if (usage.pace_marker >= 0) pace_marker_set(usage.pace_marker != 0);
            if (usage.reset_time >= 0)  reset_time_set((ResetTimeMode)usage.reset_time);
            if (usage.screensaver >= 0) screensaver_set(usage.screensaver);
            if (usage.tap_face >= 0)    tap_face_set(usage.tap_face != 0);
            if (usage.voxel_world >= 0) voxel_set(usage.voxel_world != 0);
            if (usage.voxel_weather >= 0) voxel_weather_set(usage.voxel_weather);
            if (usage.town >= 0)          voxel_town_set(usage.town, usage.wear);
            if (usage.rotation >= -1)     rotation_set(usage.rotation);
            if (usage.btn_primary >= 0)   button_action_set(BTN_SLOT_PRIMARY, usage.btn_primary);
            if (usage.btn_secondary >= 0) button_action_set(BTN_SLOT_SECONDARY, usage.btn_secondary);
            if (usage.btn_pwr >= 0)       button_action_set(BTN_SLOT_PWR, usage.btn_pwr);
            if (usage.has_theme) theme_set(usage.theme);
            if (usage.has_fable_color) fable_color_set(usage.fable_color);
            ui_update(&usage);
            // A prompt (or you're back after a gap): you're at the computer,
            // so a dimmed or dark panel wakes before Clawd notices you. A
            // Stop or tool activity doesn't: Claude working alone isn't you.
            // Display sleep keeps the panel dark through it (display_sleep.h).
            if (sig.event_fired && (sig.event == 'p' || sig.event == 'b'))
                idle_note_activity();
            if (usage.liveliness > 0) liveliness_set(usage.liveliness);
            if (usage.attn_anim_s >= 0) attn_anim_set(usage.attn_anim_s);
            voxel_on_payload(&usage, &sig);
            if (!voxel) director_on_payload(&usage, &sig);
            if (usage.alert_msg[0]) {
                device_console().println("attention — mascot");
                idle_note_activity();
                if (!voxel) director_alert(usage.alert_msg);
                voxel_alert(usage.alert_msg);
            }
            if (usage.alert_clear) {
                if (!voxel) director_alert_clear();
                voxel_alert_clear();
            }
            if (g_after != g_before)
                device_console().printf("usage rate: group %d -> %d (s=%.2f%%)\n",
                    g_before, g_after, usage.session_pct);
            ble_send_ack();
        } else {
            ble_send_nack();
        }
    }

    // The mood group also moves without a payload: the 15-min window decays
    // to Idle on its own and a hook activity lift expires. Nothing needs to
    // react (the corner and the performer read the group when they pick), but log
    // it so the serial trace matches what Clawd does.
    {
        static uint32_t last_check = 0;
        if (millis() - last_check >= 1000) {
            last_check = millis();
            const int g = usage_rate_group();
            if (g != shown_group) {
                device_console().printf("usage rate: group %d -> %d (decay)\n", shown_group, g);
                shown_group = g;
            }
        }
    }

    slow.end(micros(), millis(), (voxel ? 1 : 0) | (voxel_changing() ? 2 : 0) | (idle_is_asleep() ? 4 : 0) | (touch_down ? 8 : 0));
    delay(voxel && !idle_is_asleep() ? 0 : board_loop_ms(board_caps()));   // a frame of the world is a wait of its own; asleep it draws none
}
