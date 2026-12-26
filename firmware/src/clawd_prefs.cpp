#include "clawd_prefs.h"
#include "clawd_director.h"
#include "clawd_policy.h"
#include "ui.h"
#include "face.h"
#include "clawd_anim.h"
#include "mascot.h"
#include "performer.h"
#include "button_action.h"
#include "idle.h"
#include "hal/board_caps.h"
#include "hal/imu_hal.h"
#include "orientation.h"
#include <Preferences.h>
#include <Arduino.h>
#include "hal/console.h"

// Per ButtonSlot: its NVS key and default (`k1`..`k3`).
static const char* const BTN_KEYS[BTN_SLOT_COUNT] = { "btn_k1", "btn_k2", "btn_k3" };
static const int32_t BTN_DEFAULTS[BTN_SLOT_COUNT] = {
    BTN_ACT_PRIMARY_DEFAULT, BTN_ACT_SECONDARY_DEFAULT, BTN_ACT_PWR_DEFAULT,
};
static int32_t btn_actions[BTN_SLOT_COUNT] = {
    BTN_ACT_PRIMARY_DEFAULT, BTN_ACT_SECONDARY_DEFAULT, BTN_ACT_PWR_DEFAULT,
};
static DisplaySleepMode display_sleep = DISPLAY_SLEEP_OFF;
static ResetTimeMode reset_time = RESET_TIME_COUNTDOWN;

// E-paper holds its picture: there is nothing to darken, so it keeps off.
static bool display_sleep_apply(DisplaySleepMode mode) {
    if (board_caps().mono_panel || mode == display_sleep) return false;
    display_sleep = mode;
    idle_set_sleep_mode(mode);
    return true;
}

void clawd_prefs_init(void) {
    Preferences prefs;
    prefs.begin("clawdmeter", true);
    const int lively = prefs.getUChar("lively", CLAWD_LIVELINESS_DEFAULT);
    const int attn = prefs.getUChar("attn_anim", CLAWD_ATTN_ANIM_DEFAULT_S);
    const bool pace = prefs.getUChar("pace_mark", 0) != 0;
    const ResetTimeMode reset = reset_time_mode_clamp(prefs.getUChar("reset_time", RESET_TIME_COUNTDOWN));
    const int saver = prefs.getUChar("ss_min", CLAWD_SCREENSAVER_DEFAULT_MIN);
    const bool tap = prefs.getUChar("tap_face", 1) != 0;
    const DisplaySleepMode sleep = display_sleep_mode_clamp(prefs.getUChar("disp_sleep", DISPLAY_SLEEP_OFF));
    for (int i = 0; i < BTN_SLOT_COUNT; i++)
        btn_actions[i] = button_action_clamp(prefs.getInt(BTN_KEYS[i], BTN_DEFAULTS[i]), BTN_DEFAULTS[i]);
    prefs.end();
    director_set_liveliness(clawd_liveliness_clamp(lively));
    director_set_attn_anim(clawd_attn_anim_clamp(attn));
    pace_marker_set(pace);
    reset_time = reset;
    ui_set_reset_time(reset);
    director_set_screensaver(clawd_screensaver_clamp(saver));
    director_set_tap_face(tap);
    display_sleep_apply(sleep);
    device_console().printf("Device prefs init: liveliness %d, attention animation %d s, pace marker %s, reset time %d, screensaver %d min, "
                  "face on tap %s, display sleep %d, rotation %d, buttons 0x%lx 0x%lx 0x%lx\n",
                  clawd_liveliness(), clawd_attn_anim(), pace ? "on" : "off", (int)reset, clawd_screensaver(), tap ? "on" : "off",
                  (int)display_sleep_get(), (int)rotation_get(),
                  (unsigned long)btn_actions[0], (unsigned long)btn_actions[1], (unsigned long)btn_actions[2]);
}

// The palette is kept as its `th` hex string.
void theme_prefs_load(void) {
    if (board_caps().mono_panel) return;   // 1-bit: the default palette only
    Preferences prefs;
    prefs.begin("clawdmeter", true);
    char hex[THEME_HEX_LEN + 1] = {};
    const size_t n = prefs.isKey("theme") ? prefs.getBytes("theme", hex, THEME_HEX_LEN) : 0;
    prefs.end();
    uint32_t p[TH_COUNT];
    if (n == THEME_HEX_LEN && theme_parse_hex(hex, p)) {
        theme_palette_set(p);
        clawd_anim_recolor();
        device_console().printf("Theme: %s (saved)\n", hex);
    }
    prefs.begin("clawdmeter", true);
    if (prefs.isKey("fable_col")) theme_fable_set((uint32_t)prefs.getInt("fable_col", (int32_t)theme_fable_hex()));
    prefs.end();
}

static void save(const char* key, uint8_t v) {
    Preferences prefs;
    prefs.begin("clawdmeter", false);
    prefs.putUChar(key, v);
    prefs.end();
}

void liveliness_set(int level) {
    level = clawd_liveliness_clamp(level);
    if (level == clawd_liveliness()) return;
    save("lively", (uint8_t)level);
    director_set_liveliness(level);
    device_console().printf("Liveliness: %d\n", level);
}

int liveliness_get(void) { return clawd_liveliness(); }

void attn_anim_set(int seconds) {
    seconds = clawd_attn_anim_clamp(seconds);
    if (seconds == clawd_attn_anim()) return;
    save("attn_anim", (uint8_t)seconds);
    director_set_attn_anim(seconds);
    device_console().printf("Attention animation: %d s\n", seconds);
}

int attn_anim_get(void) { return clawd_attn_anim(); }

static bool pace_marker = false;

void pace_marker_set(bool on) {
    ui_set_pace_marker(on);
    if (on == pace_marker) return;
    pace_marker = on;
    save("pace_mark", on ? 1 : 0);
    device_console().printf("Pace marker: %s\n", on ? "on" : "off");
}

bool pace_marker_get(void) { return pace_marker; }

void reset_time_set(ResetTimeMode mode) {
    mode = reset_time_mode_clamp(mode);
    if (mode == reset_time) return;
    reset_time = mode;
    ui_set_reset_time(mode);
    save("reset_time", (uint8_t)mode);
    device_console().printf("Reset time: %d\n", (int)mode);
}

ResetTimeMode reset_time_get(void) { return reset_time; }

void screensaver_set(int minutes) {
    minutes = clawd_screensaver_clamp(minutes);
    if (minutes == clawd_screensaver()) return;
    director_set_screensaver(minutes);
    save("ss_min", (uint8_t)minutes);
    device_console().printf("Screensaver: %d min\n", minutes);
}

int screensaver_get(void) { return clawd_screensaver(); }

void tap_face_set(bool on) {
    if (on == clawd_tap_face()) return;
    director_set_tap_face(on);
    save("tap_face", on ? 1 : 0);
    device_console().printf("Face on tap: %s\n", on ? "on" : "off");
}

bool tap_face_get(void) { return clawd_tap_face(); }

void display_sleep_set(DisplaySleepMode mode) {
    if (!display_sleep_apply(mode)) return;
    save("disp_sleep", (uint8_t)mode);
    device_console().printf("Display sleep: %d\n", (int)mode);
}

DisplaySleepMode display_sleep_get(void) { return display_sleep; }

// Volatile: the flush and touch paths read it while the serial and payload
// paths write it. A single byte, so no tearing. Set from NVS by
// rotation_init(), early in setup(), before the panel or LVGL size is fixed.
static volatile int8_t rotation = 0;

static bool rotation_ok(int ro) {
    const BoardCaps& c = board_caps();
    return orient_supported(c.orient_turns, c.orient_auto, ro);
}

void rotation_init(void) {
    const BoardCaps& c = board_caps();
    if (!c.orient_turns) { rotation = 0; return; }
    Preferences prefs;
    prefs.begin("clawdmeter", true);
    const int stored = prefs.isKey("rotation") ? prefs.getChar("rotation", -2) : -2;
    prefs.end();
    // Absent (never set, or erased by a full flash) or something this board
    // can't show (NVS from other firmware): its default. Not written back, so
    // the app's next explicit `ro` is what gets saved.
    rotation = (int8_t)orient_resolve(c.orient_turns, c.orient_auto, stored);
    if (stored != -2 && stored != rotation)
        device_console().printf("Rotation: saved %d isn't supported here, using %d\n", stored, (int)rotation);
}

bool rotation_set(int8_t ro) {
    if (!rotation_ok(ro)) {
        // Never clamp to something else: a value meant for another board, or
        // auto on a board without a sensor, leaves the current one alone.
        // `ro` rides on every payload once the app has a choice: say it once.
        static int last_refused = -99;
        if (ro != last_refused)
            device_console().printf("Rotation: %d not supported on this board, keeping %d\n", (int)ro, (int)rotation);
        last_refused = ro;
        return false;
    }
    if (ro == rotation) return true;
    rotation = ro;
    Preferences prefs;
    prefs.begin("clawdmeter", false);
    prefs.putChar("rotation", ro);
    prefs.end();
    if (ro == ROTATION_AUTO) device_console().println("Rotation: auto");
    else device_console().printf("Rotation: fixed %d deg\n", ro * 90);
    return true;
}

int8_t rotation_get(void) { return rotation; }

uint8_t display_rotation_quadrant(void) {
    const int8_t ro = rotation;
    return ro == ROTATION_AUTO ? (uint8_t)(imu_hal_rotation_quadrant() & 3)
                               : (uint8_t)(imu_hal_fixed_quadrant((uint8_t)ro) & 3);
}

uint8_t display_turn_of_quadrant(uint8_t q) {
    for (uint8_t t = 0; t < 4; t++)
        if ((imu_hal_fixed_quadrant(t) & 3) == (q & 3)) return t;
    return q & 3;
}

// Boards whose quadrant 0 is upright and whose quadrants count clockwise.
__attribute__((weak)) uint8_t imu_hal_fixed_quadrant(uint8_t turns_cw) { return turns_cw; }

void button_action_set(ButtonSlot slot, int32_t action) {
    if (slot < 0 || slot >= BTN_SLOT_COUNT) return;
    action = button_action_clamp(action, BTN_DEFAULTS[slot]);
    if (action == btn_actions[slot]) return;
    btn_actions[slot] = action;
    Preferences prefs;
    prefs.begin("clawdmeter", false);
    prefs.putInt(BTN_KEYS[slot], action);
    prefs.end();
    device_console().printf("Button %d action: 0x%lx\n", (int)slot + 1, (unsigned long)action);
}

int32_t button_action_get(ButtonSlot slot) {
    return (slot >= 0 && slot < BTN_SLOT_COUNT) ? btn_actions[slot] : BTN_ACT_NONE;
}

// Kept apart from the palette, as its own `fc`.
void fable_color_set(uint32_t rgb) {
    if (board_caps().mono_panel) return;   // 1-bit: no overlay to colour
    if (!theme_fable_set(rgb)) return;
    Preferences prefs;
    prefs.begin("clawdmeter", false);
    prefs.putInt("fable_col", (int32_t)theme_fable_hex());
    prefs.end();
    ui_apply_theme();
    device_console().printf("Fable colour: %06lx\n", (unsigned long)theme_fable_hex());
}

void theme_set(const uint32_t p[TH_COUNT]) {
    if (board_caps().mono_panel) return;   // 1-bit: the default palette only
    if (!theme_palette_set(p)) return;
    char hex[THEME_HEX_LEN + 1];
    theme_format_hex(p, hex);
    Preferences prefs;
    prefs.begin("clawdmeter", false);
    prefs.putBytes("theme", hex, THEME_HEX_LEN);
    prefs.end();
    ui_apply_theme();
    face_apply_theme();
    clawd_anim_recolor();
    mascot_repaint();
    performer_repaint();
    device_console().printf("Theme: %s\n", hex);
}
