#include "voxel.h"

#if defined(ARDUINO) && __has_include(<sdkconfig.h>)
#include <sdkconfig.h>
#endif

#if CONFIG_IDF_TARGET_ESP32S3
#include "voxel_link.h"
#include "voxel_panel.h"
#include "voxel_town.h"
#include "voxel_trial.h"
#include "world.h"
#include "../ble.h"
#include "../clawd_policy.h"
#include "../clawd_prefs.h"
#include "../clawd_director.h"
#include "../orientation.h"
#include "../display_geometry.h"
#include "../fable.h"
#include "../hal/board_caps.h"
#include "../hal/console.h"
#include "../hal/display_hal.h"
#include "../idle.h"
#include "../minimal_mode.h"
#include "../ota_ui.h"
#include "../pace.h"
#include "../rotation_transition.h"
#include "../theme_palette.h"
#include "../ui.h"
#include "../usage_rate.h"
#include <Arduino.h>
#include <Preferences.h>
#include <lvgl.h>
#include <esp_heap_caps.h>

static bool     on;                    // the setting
static uint8_t  weather;               // and that of the weather over his home (`wx`)
static TownKeeper town;                // the town there (`tn`, `wn`)
static bool     shown;                 // the world has the panel
static uint32_t retry_ms;              // no memory for it: not before this
static bool     no_memory;

static UsageData* last;                // the last numbers that were any; not in fast memory
static uint32_t  last_ms;
static bool      have;

static char     alert[ALERT_LEN];      // "" = none
static uint32_t alert_ms;
static bool     dismissed;
static bool     on_the_way;            // it came during a change: the line at the foot says it

// The change to the meters and back
static bool      view_world = true;    // while the setting is on: which of the two you want to see
static bool      asked;                // you did something for it: then it moves, otherwise it is just there
static uint32_t  asked_ms, asked_us;   // when
static bool      setting_out;
static bool      handed_over;
static bool      finger = true;        // it is down, and has had its effect
struct Held {                          // everything as it was when the change set out: what is new waits until it has ended
    VgMeters  meters;
    UsageData usage;
    uint32_t  usage_ms, ms;
    bool      live;
};
static Held* held;
static float     slow = 1;             // `voxel slow`
struct Trip {                          // the last one, each way
    uint32_t pictures, us, worst_us, ready_us;
    uint32_t worst[4];                 // of that picture: blocks, shapes, paint, and of that waiting
    float    worst_at;                 // the moment, in seconds from the meters
};
static Trip trips[2];                  // to the meters, to the world

static const uint32_t PICTURE_US = 33000;     // about what one takes
static uint32_t frame_us, told_ms;
static uint8_t  ramp;                  // 1..4: coming up from black
static uint32_t ramp_ms;
static bool     oled;                  // the panel dims when nothing has happened for a while (light)
static int      forced_level = -2;     // `voxel level`
static bool     show_fps;

// ---- The setting, and the way out of it on a board nobody has seen it on

static VoxelTrial trial;
static bool gave_up;                   // the last start ended in the trial, so this one switched it off
static bool keep_setting(bool v) {
    Preferences prefs;
    prefs.begin("clawdmeter", false);
    const bool kept = prefs.putUChar("voxel", v ? 1 : 0);
    prefs.end();
    return kept;
}
static bool keep_mark(bool there) {
    Preferences prefs;
    prefs.begin("clawdmeter", false);
    const bool kept = there ? prefs.putUChar("voxel_try", 1) : prefs.remove("voxel_try");
    prefs.end();
    return kept;
}
static void tell_gave_up(void) {
    if (gave_up) device_console().println("Voxel World: switched off, because the board restarted before it had been shown for 10 s: a crash, a hang, a restart or a power cut. `voxel 1` tries again");
}

VoxelSupport voxel_support(void) { return board_caps().voxel_world; }
bool voxel_supported(void) { return voxel_support() != VOXEL_NONE && display_hal_stream(); }
bool voxel_get(void) { return on; }
bool voxel_shown(void) { return shown; }
void voxel_init(void) {
    Preferences prefs;
    prefs.begin("clawdmeter", true);
    on = prefs.getUChar("voxel", 0) != 0;
    weather = voxel_weather_clamp(prefs.getUChar("voxel_wx", 0));
    const bool untried = voxel_supported() && voxel_support() == VOXEL_UNTRIED, marked = untried && prefs.getUChar("voxel_try", 0);
    town.begin(prefs.getUInt("voxel_town", TOWN_UNKNOWN), prefs.getUInt("voxel_most", 0), millis());
    prefs.end();
    vg_weather = weather;
    vg_town = town.town;
    vg_wear = town.wear;
    vg_town_most = town.most;
    if (untried) {
        gave_up = on && marked;
        on = trial.start({keep_setting, keep_mark}, on, marked);
        tell_gave_up();
    }
    if (voxel_supported() && (on || voxel_support() == VOXEL_SEEN)) device_console().printf("Voxel World: %s\n", on ? "on" : "off");
}
static void ask(bool world) {
    view_world = world;
    asked = true;
    asked_ms = millis();
    asked_us = micros();
}
void voxel_set(bool v) {
    if (v == on) return;
    on = v;
    no_memory = false;
    gave_up = false;
    ask(v ? true : view_world);
    keep_setting(v);
    if (!v && !shown) voxel_panel_quit();        // it waits behind the meters; else give_back() does it
    device_console().printf("Voxel World: %s\n", v ? "on" : "off");
}

void voxel_weather_set(int v) {
    v = voxel_weather_clamp(v);
    if (v == weather) return;
    vg_weather = weather = v;
    Preferences prefs;
    prefs.begin("clawdmeter", false);
    prefs.putUChar("voxel_wx", weather);
    prefs.end();
    device_console().printf("Voxel World weather: %u\n", weather);
}
int voxel_weather_get(void) { return weather; }
// `voxel weather`: 0, 1 or 2 as the app would set it, or how much lies and how
// much comes down, in percent, for as long as somebody tries it.
static bool weather_command(const char* arg) {
    static const char* const names[VOXEL_WEATHERS] = {"off", "random", "snow"};
    int cover, fall;
    const int n = sscanf(arg, "%d %d", &cover, &fall);
    if (n == 2) {
        vg_snow(constrain(cover, 0, 100) / 100.0f, constrain(fall, 0, 100) / 100.0f);
        return true;
    }
    int which = n == 1 && cover >= 0 && cover < VOXEL_WEATHERS ? cover : -1;
    for (int i = 0; i < VOXEL_WEATHERS; i++) if (!strcmp(arg, names[i])) which = i;
    if (which < 0) return !arg[0];
    voxel_weather_set(which);
    vg_snow(-1, -1);                   // over with trying: that is how it is now
    return true;
}

// What tell() shows from the next picture on, so never in the middle of a change.
void voxel_town_set(int t, int wear) {
    if (!town.tell(t, wear, millis())) return;
    Preferences prefs;
    prefs.begin("clawdmeter", false);
    prefs.putUInt("voxel_town", town.packed());
    if (prefs.getUInt("voxel_most", 0) != town.kept_most()) prefs.putUInt("voxel_most", town.kept_most());
    prefs.end();
}
// `voxel town`: one to look at, until `auto` or a restart.
static bool town_command(const char* arg) {
    int t, wear = 0, end = 0;
    if (!strcmp(arg, "auto")) { town.follow(); return true; }
    const int n = sscanf(arg, "%d%n %d%n", &t, &end, &wear, &end);
    if (n < 1) return !arg[0];
    if (arg[end] || t < 0 || t > TOWN_LAST || wear < 0 || wear > WEAR_LAST) return false;
    town.attempt(t, wear);
    return true;
}

// ---- What the glass has to tell

static uint32_t told_at(void) { return vg_changing() ? held->ms : millis(); }
static uint32_t told_from(void) { return vg_changing() ? held->usage_ms : last_ms; }
static int minutes_left(int mins) {    // counted on since the last payload
    if (mins < 0) return -1;
    const int left = mins - (int)((told_at() - told_from()) / 60000);
    return left < 0 ? 0 : left;
}

// The colour of a fill, 1 green to 3 red: against the pace when the marker is
// on, else by how full it is (ui.cpp bar_color).
static uint8_t fill_level(int used, float elapsed) {
    if (pace_marker_get()) {
        switch (pace_level(used, elapsed)) {
        case PACE_ON:    return 1;
        case PACE_AHEAD: return 2;
        case PACE_LIMIT: return 3;
        case PACE_UNKNOWN: break;
        }
    }
    return used >= 80 ? 3 : used >= 50 ? 2 : 1;
}

static void tell(void) {
    VgNow n = {};
    const bool changing = vg_changing();
    const UsageData& d = changing ? held->usage : *last;
    const long base = d.clock_epoch > 0 ? d.clock_epoch : d.reset_epoch;
    const long now = base > 0 ? base + (long)((told_at() - told_from()) / 1000) : 0;
    n.hour = now ? (now % 86400) / 3600.0f : -1;
    n.epoch = now;
    if (d.clock_epoch > 0) {
        const int m = now / 60 % 60, h = now / 3600 % 24;
        if (d.clock_fmt == 12) snprintf(n.clock, sizeof(n.clock), "%d:%02d %s", h % 12 ? h % 12 : 12, m, h < 12 ? "AM" : "PM");
        else                   snprintf(n.clock, sizeof(n.clock), "%d:%02d", h, m);
    }

    n.none = d.weekly_only ? 1 : 0;
    n.used[0] = d.weekly_only ? -1 : (int)(d.session_pct + 0.5f);
    n.used[1] = (int)(d.weekly_pct + 0.5f);
    n.fable = d.fable_pct;
    const int mins[2]  = {minutes_left(d.session_reset_mins), minutes_left(d.weekly_reset_mins)};
    for (int r = 0; r < 2; r++) {
        const float el = pace_elapsed_pct(mins[r], r ? PACE_WEEK_MINS : PACE_SESSION_MINS);
        n.pace[r] = pace_marker_get() ? el : -1;
        n.level[r] = fill_level(n.used[r], el);
    }

    n.stale = !(changing ? held->live : ui_meters_live());
    n.plain = alert[0] && on_the_way;
    if (n.plain) snprintf(n.word, sizeof(n.word), "%s", alert);
    else n.name = ui_status_line(n.word, sizeof(n.word));
    vg_now(&n);
    // His night (world_night.c), also while the meters are up. The quiet hours are it if the panel goes dark
    // for them, and by then he has been in bed for a while.
    static uint32_t worked_ms = millis();
    if (usage_rate_group() > 0 || forced_level > 0) worked_ms = millis();
    vg_idle = millis() - worked_ms;
    int begins, ends;
    const bool quiet = n.hour >= 0 && idle_quiet_hours_next(&begins, &ends);
    vg_night[0] = quiet ? fmodf(n.hour + begins / 60.0f + 23.75f, 24) : 23;
    vg_night[1] = quiet ? fmodf(n.hour + ends / 60.0f, 24) : 7;
    if (changing) return;
    vg_town = town.town;
    vg_wear = town.wear;
    vg_town_most = town.most;

    const uint32_t text = theme_hex(TH_TEXT), c[6] = {board_caps().round_panel ? theme_ring_track() : theme_hex(TH_BAR_BG), theme_hex(TH_GREEN), theme_hex(TH_AMBER), theme_hex(TH_RED), theme_fable_hex(), text};
    // On the way to the Codex screen of a round panel: its rings are these.
    const uint32_t codex[6] = {c[0], text, text, text, c[4], theme_hex(TH_DIM)};
    vg_colours(d.codex && board_caps().round_panel ? codex : c);

    // He lives at home. The harder Claude works, the more he is out and about;
    // at No-nonsense he stays in.
    const int lively = clawd_liveliness(), group = n.stale ? 0 : usage_rate_group();
    vg_level = forced_level > -2 ? forced_level : lively <= 1 || group <= 0 ? 0 : group >= 3 ? 2 : 1;
    static const float often[6] = {1, 1, 2, 1, .6f, .35f};
    vg_gap = (group <= 1 ? 240000.0f : 45000.0f) * often[lively < 0 || lively > 5 ? 3 : lively];
}

// ---- Who has the panel

static bool linked(void) {
    static LinkGrace grace;
    return grace.step(ble_get_state() == BLE_STATE_CONNECTED, millis());
}

// The panel has to go this moment. For Codex' two cards there is time to walk back.
static bool must_go(void) {
    const bool link = linked();
    return !have || !link || !voxel_supported() || minimal_mode() || last->enterprise || (last->codex && last->weekly_only) || ota_ui_visible();
}

// It couldn't be shown: again in a minute, or once something has given its memory back
// (at boot the chime still has some of it). A try that got as far as the panel
// has written to the flash on a board on trial, so after each of those twice as long, up to a day.
static uint32_t pause_ms = 60000;
static bool tried;
static const size_t GIVEN_BACK = 2 * 1024;
static const uint32_t SETTLE_MS = 2000;
static size_t free_then;               // when it failed, 0: only the pause counts
static uint32_t failed_ms;
static size_t fast_free(void) { return heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT); }
static bool not_now(void) {
    if (tried) pause_ms = min(pause_ms * 2, (uint32_t)24 * 3600 * 1000);
    free_then = tried ? 0 : fast_free();
    tried = false;
    no_memory = true;
    failed_ms = millis();
    retry_ms = failed_ms + pause_ms;
    return false;
}
static bool pausing(void) {
    if (!no_memory || (int32_t)(millis() - retry_ms) >= 0) return false;
    return !free_then || millis() - failed_ms < SETTLE_MS || fast_free() < free_then + GIVEN_BACK;
}
static bool possible(void) { return !must_go() && !last->codex && !pausing(); }

static bool open_panel(void) {
    tried = false;
    const BoardCaps& caps = board_caps();
    const DisplayGeometry g = display_geometry();
    const bool open = voxel_panel_open(display_hal_stream(), g.width, g.height, caps.round_panel ? VG_ROUND : caps.corner_px, [] {
        tried = voxel_support() == VOXEL_UNTRIED;
        if (trial.begins()) return true;
        device_console().println("Voxel World: the settings can't be written");
        return false;
    });
    if (!open) {
        trial.rests();
        device_console().printf("Voxel World: not shown, not enough memory, or no layout for %d x %d (%u free, largest %u)\n", g.width, g.height,
                                (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA));
        return not_now();
    }
    no_memory = false;
    oled = display_hal_stream()->wire == PanelStream::QSPI;
    vg_wanders = oled;
    shown = finger = true;
    handed_over = false;
    return true;
}

// Just like that, up from black.
static void take_panel(void) {
    if (!open_panel()) return;
    display_hal_set_brightness(0);
    voxel_panel_background();
    frame_us = micros();
    told_ms = 0;
    ramp = 1;
    ramp_ms = millis();
    on_the_way = false;
    if (alert[0]) voxel_alert(alert);
    voxel_panel_stats(true);
    device_console().printf("Voxel World: shown, %u bytes of fast memory left\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
}

// An OLED that shows the world goes down to half its light when nothing has happened for a while
// (vg_light). While it comes up from black, or back from a turn, that is left alone.
static void light(float dt) {
    if (!oled || ramp || rotation_transition_state.ramp_step || idle_is_asleep()) return;
    const float quiet = alert[0] ? 0 : min(vg_idle, (float)idle_input_ago_ms());
    idle_dim(vg_light(quiet, dt));
}
static void give_back(void) {
    shown = false;
    if (vg_changing()) { vg_change_end(); handed_over = false; }
    vg_calm();
    if (on) voxel_panel_close(); else voxel_panel_quit();
    if (trial.rests()) voxel_panel_mend();
    idle_dim(1);
    display_hal_set_brightness(idle_panel_brightness());
    device_console().println("Voxel World: put away");
}

// ---- From one to the other in one movement

static void trip_begins(int to_world, uint32_t since) {
    trips[to_world] = {};
    trips[to_world].ready_us = micros() - since;
}

static bool can_change(void) {
    if (idle_is_asleep() || ui_pair_hint_visible()) return false;         // nobody looks, or at something else
    if (!held) held = (Held*)heap_caps_calloc(1, sizeof(Held), MALLOC_CAP_SPIRAM);
    return held != nullptr;
}
static void hold(void) {
    ui_measure(&held->meters);
    held->usage = *last;
    held->usage_ms = last_ms;
    held->ms = millis();
    held->live = ui_meters_live();
}
static void tell_change(void) {
    tell();
    if (ui_pair_hint_visible()) return;   // the link is gone: as it was
    ui_tick_anim();
    ui_measure_word(&held->meters);
    vg_change_meters(&held->meters);
}
static bool leave_meters(void) {
    if (!can_change() || director_may_leave() != LEAVE_NOW) return false;
    if (!open_panel()) return true;       // nothing to show it with: the meters stay
    on_the_way = alert[0];                // it came with the tap, or the setting while it is up
    setting_out = true;
    tell();
    setting_out = false;
    lv_refr_now(NULL);                    // what is measured is what is on the glass
    hold();
    if (!vg_change(&held->meters, 0)) { give_back(); not_now(); return true; }
    director_rest();
    told_ms = millis() | 1;
    trip_begins(1, asked_us);
    frame_us = micros() - PICTURE_US;     // the first picture is an answer already
    return true;
}
static bool leave_world(void) {
    if (!can_change() || (alert[0] && board_caps().round_panel)) return false;      // while an alert is up those meters have no numbers to go to
    on_the_way = alert[0];                // from the glass, too
    const uint32_t since = asked ? asked_us : micros();
    if (ramp) display_hal_set_brightness(idle_panel_brightness());
    ramp = 0;
    setting_out = true;
    tell();
    setting_out = false;
    ui_tick_anim();
    hold();
    if (!vg_change(&held->meters, 1)) return false;
    trip_begins(0, since);
    return true;
}
static void arrive_at_meters(void) {
    char word[40];
    voxel_panel_join();                // the other core is still painting from it
    vg_change_end();
    const float ms = vg_spinner(word, sizeof(word));
    ui_resume_word(word, ms);
    director_rest();
    give_back();
    handed_over = !ui_pair_hint_visible();
}
// All of the way there. What came on the way is his to tell now.
static void arrive_in_world(void) {
    told_ms = 0;
    on_the_way = false;
    if (alert[0]) voxel_alert(alert);
}
static void count(int to_world, float at, uint32_t us) {
    Trip& t = trips[to_world];
    t.pictures++;
    t.us += us;
    if (us <= t.worst_us) return;
    t.worst_us = us;
    t.worst_at = at;
    memcpy(t.worst, voxel_panel_stats(false).last, sizeof(t.worst));
}

bool voxel_can_swap(void) { return on && possible() && (shown || !ui_pair_hint_visible()); }
bool voxel_tap(void) {
    if (!voxel_can_swap()) return false;
    if (!asked || !view_world) ask(true);      // tapped again while he is still leaving: the wait doesn't begin anew
    return true;
}
bool voxel_changing(void) { return shown && vg_changing(); }
bool voxel_handed_over(void) { return handed_over; }

// The meters are up, and the world's bars go on with them: a few pieces at a
// time, so that the next change doesn't begin with all of them.
static void keep_up(void) {
    if (!on || !voxel_panel_ready() || !possible()) return;
    if (!told_ms || millis() - told_ms >= 1000) {
        told_ms = millis() | 1;
        setting_out = true;            // an alert isn't his while the meters have it
        tell();
        setting_out = false;
    }
    vg_keep_up(2);
}

bool voxel_tick(void) {
    voxel_panel_join();
    const bool can = possible(), want = can && on && view_world;
    static DisplayGeometry had;            // turned from upright to lying: another glass, another layout
    const DisplayGeometry now_has = display_geometry();
    if (shown && (must_go() || now_has.width != had.width || now_has.height != had.height)) give_back();
    had = now_has;
    if (shown && vg_changing()) {
        if (vg_change_to_world() != want) {
            vg_change_turn(want);
            trip_begins(want, micros());
        }
    } else if (shown && !want && !leave_world()) give_back();
    if (want && !shown) {
        // A round panel has no numbers to begin with while an alert is on it
        // (ui_measure), so that goes first; the world shows it later.
        if (asked && can_change() && alert[0] && board_caps().round_panel) director_alert_clear();
        // His face or the performer still has to leave: the tap isn't lost.
        if (asked && can_change() && director_may_leave() == LEAVE_SOON && millis() - asked_ms < 5000) return false;
        if (!(asked && leave_meters())) take_panel();
    }
    asked = false;
    if (!shown) { keep_up(); return false; }

    if (alert[0] && millis() - alert_ms >= clawd_tuning().alert_timeout_ms) { voxel_alert_clear(); dismissed = true; }
    if (idle_is_asleep()) {            // the panel is dark: he sleeps too, and what was under way is over
        trial.rests();
        frame_us = micros();
        told_ms = 0;
        if (vg_changing()) {
            vg_change_jump();
            if (!vg_changing()) arrive_in_world();
        }
        if (vg_changing() != 2) return true;
        arrive_at_meters();
        return false;
    }

    if (!told_ms || millis() - told_ms >= 250) { told_ms = millis() | 1; if (vg_changing()) tell_change(); else tell(); }
    vg_fps = show_fps ? vg_fps : 0;

    const uint32_t now = micros();
    float dt = (now - frame_us) / 1000.0f;
    frame_us = now;
    const int changing = vg_changing(), to_world = vg_change_to_world();
    const float at = vg_change_at();
    trial.begins();
    voxel_panel_frame(changing ? min(dt, 400.0f) / slow : min(dt, 100.0f));
    trial.picture(dt);
    pause_ms = 60000;
    if (changing) {
        count(to_world, at, micros() - now);
        // The first one takes longer when all of the glass is new: nothing jumps after it.
        if (trips[to_world].pictures == 1 && micros() - frame_us > PICTURE_US) frame_us = micros() - PICTURE_US;
        const int state = vg_changing();
        if (state == 2) { arrive_at_meters(); return false; }
        if (!state) arrive_in_world();
    }
    light(dt);
    if (ramp && millis() - ramp_ms >= 20) {
        ramp_ms = millis();
        display_hal_set_brightness((uint8_t)(idle_panel_brightness() * ramp / 4));
        ramp = ramp >= 4 ? 0 : ramp + 1;
    }
    if (show_fps) {
        static uint32_t n, since;
        n++;
        if (millis() - since >= 1000) { vg_fps = max(1, (int)(n * 1000 / (millis() - since))); n = 0; since = millis(); }
    }
    return true;
}

// ---- What happens

void voxel_on_payload(const UsageData* d, const SignalsUpdate* sig) {
    if (!last) last = (UsageData*)heap_caps_calloc(1, sizeof(UsageData), MALLOC_CAP_SPIRAM);
    if (last && d->valid && d->ok) {
        *last = *d;
        last_ms = millis();
        have = true;
    }
    if (sig->session_reset) vg_cheer();
    told_ms = 0;
}

void voxel_alert(const char* message) {
    if (message != alert) {
        snprintf(alert, sizeof(alert), "%s", message);
        on_the_way = (shown && vg_changing()) || asked;
    }
    alert_ms = millis();
    told_ms = 0;
    const int s = attn_anim_get();
    if (shown && s > 0 && !vg_changing() && !asked) vg_call(s * 1000.0f);
}
void voxel_alert_clear(void) {
    if (!alert[0]) return;
    alert[0] = 0;
    told_ms = 0;
    if (shown) vg_calm();
}
const char* voxel_alert_text(void) { return alert; }
bool voxel_take_dismissed(void) {
    const bool was = dismissed;
    dismissed = false;
    return was;
}

bool voxel_dismiss(void) {
    if (!shown || !alert[0]) return false;
    voxel_alert_clear();               // you have seen it
    dismissed = true;
    return true;
}
static void press(void) {
    if (voxel_dismiss()) return;
    if (!vg_changing()) ask(false);    // one tap, one trip: while he is on his way another one does nothing
}
void voxel_touch(bool down, int x) {
    const bool pressed = down && !finger;
    finger = down;
    if (pressed && shown) press();
}
void voxel_swap(void) {
    if (!on || !voxel_supported()) return;
    if (shown) press(); else director_swap();
}

void voxel_unpaired(void) { have = false; }

bool voxel_screenshot(uint16_t* out) { return shown && voxel_panel_copy(out); }

bool voxel_command(const char* arg) {
    if (!strcmp(arg, "1") && !voxel_supported()) device_console().println("Voxel World: this firmware can't draw it on this board's panel");
    else if (!strcmp(arg, "1") || !strcmp(arg, "0")) voxel_set(arg[0] == '1');
    else if (!strcmp(arg, "tap")) {
        const int x = display_geometry().width / 2;
        if (shown) { voxel_touch(false, 0); voxel_touch(true, x); voxel_touch(false, 0); }
        else director_press(x);
    }
    else if (!strcmp(arg, "stop")) vg_change_stop = vg_change_at();
    else if (!strncmp(arg, "stop ", 5)) vg_change_stop = atof(arg + 5);
    else if (!strcmp(arg, "go")) { vg_change_stop = -1; slow = 1; }
    else if (!strncmp(arg, "slow ", 5)) slow = constrain(atof(arg + 5), 1, 100);
    else if (!strcmp(arg, "next")) vg_leave();
    else if (!strcmp(arg, "fps")) show_fps = !show_fps;
    else if (!strncmp(arg, "level ", 6)) forced_level = constrain(atoi(arg + 6), -2, 2);
    else if (!strcmp(arg, "weather") || !strncmp(arg, "weather ", 8)) {
        if (!weather_command(arg[7] ? arg + 8 : "")) return false;
    }
    else if (!strcmp(arg, "town") || !strncmp(arg, "town ", 5)) {
        if (!town_command(arg[4] ? arg + 5 : "")) return false;
    }
    else if (!strncmp(arg, "alert ", 6)) {
        if (!shown) director_alert(arg + 6);
        voxel_alert(arg + 6);
    }
    else if (arg[0]) return false;
    tell_gave_up();
    const VoxelStats s = voxel_panel_stats(true);
    const float n = s.frames ? s.frames : 1;
    float cover, fall;
    vg_snow_now(&cover, &fall);
    device_console().printf("{\"voxel\":{\"supported\":%d,\"on\":%d,\"shown\":%d,\"fps\":%.1f,\"worst_ms\":%.1f,\"blocks_ms\":%.1f,"
                            "\"shapes_ms\":%.1f,\"paint_ms\":%.1f,\"wait_ms\":%.1f,\"outside_ms\":%.1f,\"torn\":%u,\"slipped\":%u,\"strips\":%.1f,\"sent\":%.1f,\"doing\":\"%s\",\"wx\":%u,\"cover\":%d,\"fall\":%d,\"town\":%d,\"wear\":%d,\"trying\":%d,\"alert\":%d,\"turn\":%u,\"rows\":%d,\"stack\":%u,\"internal_free\":%u,\"largest\":%u}}\n",
                            voxel_supported() ? (int)voxel_support() : 0, on, shown, s.ms ? s.frames * 1000.0f / s.ms : 0, s.worst_us / 1000.0f, s.blocks_us / 1000 / n,
                            s.shapes_us / 1000 / n, s.paint_us / 1000 / n, s.wait_us / 1000 / n, s.outside_us / 1000 / n, (unsigned)s.torn, (unsigned)s.slipped, s.strips / n, s.sent / n, shown ? vg_name(vg_act()) : "",
                            weather, (int)(cover * 100 + .5f), (int)(fall * 100 + .5f), town.town, town.wear, town.trying, alert[0] != 0,
                            (unsigned)display_rotation_quadrant(), s.rows, (unsigned)s.stack_left, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                            (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
    char places[96];
    if (shown) { vg_where(places, sizeof(places)); device_console().printf("{\"voxel_places\":\"%s\"}\n", places); }
    // The last change each way: how long it took to get ready, how long its
    // pictures took to draw and send, and what the longest was made of.
    for (int i = 1; i >= 0; i--) {
        const Trip& t = trips[i];
        device_console().printf("{\"voxel_change\":\"%s\",\"changing\":%d,\"at\":%.2f,\"pictures\":%u,\"ready_ms\":%.1f,\"mean_ms\":%.1f,\"worst_ms\":%.1f,\"worst_at\":%.2f,"
                                "\"worst_blocks_ms\":%.1f,\"worst_shapes_ms\":%.1f,\"worst_paint_ms\":%.1f,\"worst_wait_ms\":%.1f}\n",
                                i ? "to_world" : "to_meters", vg_changing() && vg_change_to_world() == i, vg_change_at(), (unsigned)t.pictures, t.ready_us / 1000.0f,
                                t.pictures ? t.us / 1000.0f / t.pictures : 0, t.worst_us / 1000.0f, t.worst_at,
                                t.worst[0] / 1000.0f, t.worst[1] / 1000.0f, t.worst[2] / 1000.0f, t.worst[3] / 1000.0f);
    }
    return true;
}

#else   // the other families (and the simulator) don't have it
VoxelSupport voxel_support(void) { return VOXEL_NONE; }
bool voxel_supported(void) { return false; }
void voxel_set(bool) {}
bool voxel_get(void) { return false; }
void voxel_weather_set(int) {}
int voxel_weather_get(void) { return 0; }
void voxel_town_set(int, int) {}
void voxel_init(void) {}
bool voxel_tick(void) { return false; }
bool voxel_shown(void) { return false; }
bool voxel_can_swap(void) { return false; }
void voxel_swap(void) {}
bool voxel_dismiss(void) { return false; }
bool voxel_tap(void) { return false; }
bool voxel_changing(void) { return false; }
bool voxel_handed_over(void) { return false; }
void voxel_on_payload(const UsageData*, const SignalsUpdate*) {}
void voxel_alert(const char*) {}
void voxel_alert_clear(void) {}
const char* voxel_alert_text(void) { return ""; }
bool voxel_take_dismissed(void) { return false; }
void voxel_touch(bool, int) {}
void voxel_unpaired(void) {}
bool voxel_screenshot(uint16_t*) { return false; }
bool voxel_command(const char*) { return false; }
#endif
