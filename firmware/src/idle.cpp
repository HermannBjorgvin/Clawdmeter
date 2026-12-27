#include <Arduino.h>
#include "idle.h"
#include "idle_cfg.h"
#include "ota_ui.h"
#include "hal/display_hal.h"
#include "hal/power_hal.h"

enum IdleState {
    STATE_AWAKE,
    STATE_FADING_OUT,
    STATE_ASLEEP,
    STATE_FADING_IN,
};

static IdleState state = STATE_AWAKE;
static uint32_t last_activity_ms = 0;   // any sign of you (idle_note_activity included)
static uint32_t last_input_ms    = 0;   // a touch or a press on the device itself
static uint32_t fade_started_ms  = 0;
static uint32_t fade_last_step_ms = 0;
static uint8_t  fade_from = DISPLAY_DEFAULT_BRIGHTNESS;
static uint8_t  fade_to   = 0;
static uint8_t  awake_brightness = DISPLAY_DEFAULT_BRIGHTNESS;  // user-set "full" level (brightness.cpp)

// Display sleep (display_sleep.h).
#define DAY_MS (QUIET_DAY_MIN * 60UL * 1000UL)
static DisplaySleepMode sleep_mode = DISPLAY_SLEEP_OFF;
static QuietHours quiet_hours = { 0, 0 };
static uint32_t   quiet_hours_set_ms = 0;
static bool       computer_linked = false;
static uint32_t   computer_gone_since_ms = 0;

static uint8_t panel_level = DISPLAY_DEFAULT_BRIGHTNESS;   // what idle last set, before idle_dim
static float   dimmed = 1;

uint8_t idle_panel_brightness(void) {
    const uint8_t level = (uint8_t)(panel_level * dimmed + 0.5f);
    return panel_level && !level ? 1 : level;   // dimmed is never dark
}

static void apply_brightness(uint8_t b) {
    panel_level = b;
    display_hal_set_brightness(idle_panel_brightness());
}

void idle_dim(float part) {
    const uint8_t was = idle_panel_brightness();
    dimmed = part;
    if (idle_panel_brightness() != was) display_hal_set_brightness(idle_panel_brightness());
}

uint32_t idle_input_ago_ms(void) { return millis() - last_input_ms; }

static void begin_fade(uint8_t to, uint32_t now) {
    fade_from = (to == 0) ? awake_brightness : 0;
    fade_to   = to;
    fade_started_ms = now;
    fade_last_step_ms = now;
}

void idle_init(void) {
    state = STATE_AWAKE;
    last_activity_ms = last_input_ms = computer_gone_since_ms = millis();
    apply_brightness(awake_brightness);
}

void idle_set_sleep_mode(DisplaySleepMode mode) {
    sleep_mode = mode;
}

void idle_set_quiet_hours(QuietHours q) {
    quiet_hours = q;
    quiet_hours_set_ms = millis();
}

void idle_set_computer_linked(bool linked) {
    if (computer_linked && !linked) computer_gone_since_ms = millis();
    computer_linked = linked;
}

bool idle_quiet_hours_next(int* begins_in_min, int* ends_in_min) {
    return sleep_mode == DISPLAY_SLEEP_QUIET_HOURS &&
           quiet_hours_next(quiet_hours, (millis() - quiet_hours_set_ms) / 60000UL, begins_in_min, ends_in_min);
}

bool idle_in_quiet_hours(void) {
    return sleep_mode == DISPLAY_SLEEP_QUIET_HOURS &&
           quiet_hours_running(quiet_hours, (millis() - quiet_hours_set_ms) / 60000UL);
}

void idle_set_awake_brightness(uint8_t level) {
    awake_brightness = level;
    // Apply now if fully awake so a button press is visible immediately;
    // during fades/sleep the next fade-in picks it up.
    if (state == STATE_AWAKE) apply_brightness(level);
}

void idle_note_activity(void) {
    last_activity_ms = millis();   // idle_tick wakes the panel if this ends its sleep
}

bool idle_consume_wake_press(void) {
    const uint32_t now = millis();
    last_activity_ms = last_input_ms = now;
    if (state == STATE_ASLEEP || state == STATE_FADING_OUT) {
        begin_fade(awake_brightness, now);
        state = STATE_FADING_IN;
        return true;
    }
    // Mid-wake: still swallow this press; the user shouldn't get a
    // half-wake half-action surprise.
    return state == STATE_FADING_IN;
}

bool idle_is_asleep(void) {
    return state == STATE_ASLEEP || state == STATE_FADING_OUT;
}

void idle_tick(void) {
    uint32_t now = millis();

    // While on USB power (if configured) the idle timeout doesn't run: USB-in
    // counts as continuous activity, so unplugging starts it afresh.
    const bool idle_timeout_applies = IDLE_SLEEP_WHEN_CHARGING || !power_hal_is_vbus_in();
    if (!idle_timeout_applies) last_activity_ms = now;

    // The quiet hours repeat daily; moving their start along keeps the
    // countdown clear of millis() wrapping.
    if (now - quiet_hours_set_ms >= DAY_MS) quiet_hours_set_ms += DAY_MS;

    const DisplaySleepInputs in = {
        sleep_mode,
        idle_timeout_applies,
        now - last_activity_ms,
        now - last_input_ms,
        idle_in_quiet_hours(),
        computer_linked,
        now - computer_gone_since_ms,
        ota_ui_visible(),
    };
    const bool want_dark = display_sleep_wanted(&in);

    if (want_dark && state == STATE_AWAKE) {
        begin_fade(0, now);
        state = STATE_FADING_OUT;
    } else if (!want_dark && idle_is_asleep()) {
        begin_fade(awake_brightness, now);
        state = STATE_FADING_IN;
    }

    if (state != STATE_FADING_OUT && state != STATE_FADING_IN) return;
    if (now - fade_last_step_ms < IDLE_FADE_STEP_MS) return;
    fade_last_step_ms = now;
    uint32_t dur = (state == STATE_FADING_OUT) ? IDLE_FADE_OUT_MS : IDLE_FADE_IN_MS;
    uint32_t elapsed = now - fade_started_ms;
    if (elapsed >= dur) {
        apply_brightness(fade_to);
        state = (state == STATE_FADING_OUT) ? STATE_ASLEEP : STATE_AWAKE;
    } else {
        // Linear interpolation fade_from -> fade_to over dur ms.
        int32_t span = (int32_t)fade_to - (int32_t)fade_from;
        int32_t b = (int32_t)fade_from + (span * (int32_t)elapsed) / (int32_t)dur;
        if (b < 0) b = 0;
        if (b > 255) b = 255;
        apply_brightness((uint8_t)b);
    }
}
