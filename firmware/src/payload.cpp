#include "payload.h"
#include "button_action.h"
#include "reset_time.h"
#include "voxel/voxel.h"
#include "voxel/world_town.h"
#include <ArduinoJson.h>
#include <string.h>

// strlcpy isn't in every host libc; this is all we need of it.
static void copy_str(char* dst, size_t cap, const char* src) {
    if (!cap) return;
    size_t n = src ? strlen(src) : 0;
    if (n >= cap) n = cap - 1;
    if (n) memcpy(dst, src, n);
    dst[n] = '\0';
}

// `copy_str`, with anything outside printable ASCII as '?': the status
// font's glyphs (a multi-byte character becomes several).
static void copy_ascii(char* dst, size_t cap, const char* src) {
    copy_str(dst, cap, src);
    for (char* c = dst; *c; c++) {
        if ((unsigned char)*c < 0x20 || (unsigned char)*c > 0x7E) *c = '?';
    }
}

// A button action (`k1`..`k3`): -1 when absent, not an integer, or a code
// this firmware doesn't know (a newer app), so the stored action stays
// rather than the default being saved over it.
static int32_t button_field(JsonVariant v) {
    if (!v.is<int32_t>()) return -1;
    return button_action_clamp(v.as<int32_t>(), -1);
}

// A count (`rc`): -1 when absent or not a number, else 0..999.
static int16_t clamp_count(JsonVariant v) {
    if (!v.is<int32_t>()) return -1;
    const int32_t n = v.as<int32_t>();
    return (int16_t)(n < 0 ? 0 : n > 999 ? 999 : n);
}

bool payload_parse(const char* json, UsageData* out, const char** err) {
    JsonDocument doc;
    DeserializationError e = deserializeJson(doc, json);
    if (e) {
        if (err) *err = e.c_str();
        return false;
    }

    UsageData d = {};
    d.session_pct = doc["s"] | 0.0f;
    d.session_reset_mins = doc["sr"] | -1;
    d.weekly_pct = doc["w"] | 0.0f;
    d.weekly_reset_mins = doc["wr"] | -1;
    // Absent or negative: unknown, never 0 %. Clamped to what the overlay
    // can use; fable_bar_pct() caps it at the limit.
    const float wf = doc["wf"] | -1.0f;
    d.fable_pct = wf < 0 ? -1 : wf >= 999.0f ? 999 : (int16_t)(wf + 0.5f);
    copy_str(d.status, sizeof(d.status), doc["st"] | "unknown");
    // as<bool>, not `| false`: daemons send 1, and `|` only accepts a JSON bool.
    d.chime = doc["c"].as<bool>();   // absent (old daemon / chime off) → stay silent
    d.beep = doc["b"].as<bool>();
    copy_str(d.alert_msg, sizeof(d.alert_msg), doc["m"] | "");
    d.alert_clear = doc["x"].as<bool>();
    const char* acct = doc["acct"] | "pro";
    d.enterprise = (strcmp(acct, "ent") == 0);
    d.weekly_only = (strcmp(acct, "week") == 0);
    if (d.weekly_only) {
        // No 5-hour limit: the app leaves s/sr "not started" for firmware
        // that predates "week"; here the week is the main meter.
        d.session_pct = d.weekly_pct;
        d.session_reset_mins = d.weekly_reset_mins;
    }
    // Codex (a trial): the provider, then its reset credits, each -1 when
    // absent (unknown, never 0).
    d.codex = strcmp(doc["pv"] | "", "codex") == 0;
    if (d.codex) d.fable_pct = -1;   // Fable is Claude's: never a strip on the Codex screen
    copy_ascii(d.account, sizeof(d.account), doc["an"] | "");
    d.account_auto = d.account[0] && doc["al"].as<bool>();
    d.resets_held = clamp_count(doc["rc"]);
    JsonVariant rx = doc["rx"];
    d.resets_expiry_n = -1;
    if (rx.is<JsonArray>()) {
        d.resets_expiry_n = 0;
        for (JsonVariant v : rx.as<JsonArray>()) {
            if (d.resets_expiry_n == (int8_t)(sizeof(d.resets_expiry) / sizeof(d.resets_expiry[0]))) break;
            if (!v.is<const char*>()) continue;
            copy_str(d.resets_expiry[d.resets_expiry_n++], sizeof(d.resets_expiry[0]), v.as<const char*>());
        }
    }
    d.time_pct = doc["tp"] | 0;
    d.period_days = doc["pd"] | 30;
    copy_str(d.reset_date, sizeof(d.reset_date), doc["rd"] | "");
    d.clock_epoch = doc["t"] | 0L;
    d.reset_epoch = doc["lt"] | 0L;
    d.session_shift = doc["so"] | 0;
    d.weekly_shift = doc["wo"] | 0;
    if (d.weekly_only) d.session_shift = d.weekly_shift;   // the week is the main meter
    d.clock_fmt = doc["tf"] | 24;

    // ---- fast clock (optional) ----
    JsonVariant a = doc["a"];
    if (a.isNull()) {
        d.activity = -1;
    } else {
        int lvl = a | 0;
        d.activity = (int8_t)(lvl < 0 ? 0 : lvl > 3 ? 3 : lvl);
    }
    const char* ev = doc["e"] | "";
    d.event = ev[0];
    JsonVariant es = doc["es"];
    d.has_event_seq = !es.isNull();
    d.event_seq = d.has_event_seq ? es.as<uint32_t>() : 0;
    JsonVariant n = doc["n"];
    if (n.isNull()) {
        d.sessions = -1;
    } else {
        int v = n | 0;
        d.sessions = (int16_t)(v < 0 ? 0 : v > 999 ? 999 : v);
    }
    d.stale = doc["sl"].as<bool>();
    d.replay = d.stale || doc["rp"].as<bool>();   // old numbers are never a new sample
    JsonVariant lv = doc["lv"];
    if (lv.isNull()) {
        d.liveliness = -1;
    } else {
        int v = lv | 3;
        d.liveliness = (int8_t)(v < 1 ? 1 : v > 5 ? 5 : v);
    }
    JsonVariant aa = doc["aa"];
    if (aa.isNull()) {
        d.attn_anim_s = -1;
    } else {
        int v = aa | 120;
        d.attn_anim_s = (int16_t)(v < 0 ? 0 : v > 120 ? 120 : v);
    }

    JsonVariant pm = doc["pm"];
    d.pace_marker = pm.isNull() ? -1 : (int8_t)((pm | 0) ? 1 : 0);
    JsonVariant vw = doc["vw"];
    d.voxel_world = vw.isNull() ? -1 : (int8_t)((vw | 0) ? 1 : 0);
    JsonVariant wx = doc["wx"];
    d.voxel_weather = wx.isNull() ? -1 : (int8_t)voxel_weather_clamp(wx | 0);
    // Not a number is not a town: never a 0 the app didn't send.
    JsonVariant tn = doc["tn"], wn = doc["wn"];
    d.town = tn.is<int>() ? (int16_t)town_clamp(tn.as<int>()) : -1;
    d.wear = wn.is<int>() ? (int8_t)wear_clamp(wn.as<int>()) : -1;
    JsonVariant rt = doc["rt"];
    d.reset_time = rt.isNull() ? -1 : (int8_t)reset_time_mode_clamp(rt | 0);
    JsonVariant ss = doc["ss"];
    if (ss.isNull()) {
        d.screensaver = -1;
    } else {
        int v = ss | 10;
        d.screensaver = (int16_t)(v < 0 ? 0 : v > 60 ? 60 : v);
    }
    JsonVariant ds = doc["ds"];
    d.display_sleep = ds.isNull() ? -1 : (int8_t)display_sleep_mode_clamp(ds | 0);
    d.quiet_hours = quiet_hours_clamp(doc["qs"] | 0, doc["qe"] | 0);
    JsonVariant pk = doc["pk"];
    d.tap_face = pk.isNull() ? -1 : (int8_t)((pk | 1) ? 1 : 0);
    JsonVariant ro = doc["ro"];
    d.rotation = -2;
    if (ro.is<int>()) {
        const int v = ro.as<int>();
        if (v >= -1 && v <= 3) d.rotation = (int8_t)v;
    }
    d.btn_primary   = button_field(doc["k1"]);
    d.btn_secondary = button_field(doc["k2"]);
    d.btn_pwr       = button_field(doc["k3"]);
    d.has_theme = theme_parse_hex(doc["th"] | "", d.theme);
    d.has_fable_color = theme_parse_rgb(doc["fc"] | "", &d.fable_color);

    d.ok = doc["ok"] | false;
    d.valid = true;
    *out = d;
    return true;
}
