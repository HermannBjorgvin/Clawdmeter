// BLE stub + scenario playback. Implements ble.h without any transport: a
// JSONL scenario file stands in for the app, delivered through the same
// ble_data_host()/ble_get_data() path main.cpp uses on hardware — so JSON
// parsing, usage-rate tracking, and the chime trigger all run for real.
#include "../../ble.h"
#include "../../hosts.h"
#include "sim_platform.h"
#include <Arduino.h>
#include <ArduinoJson.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_STATES 64
#define MAX_LINE   512

struct SimState {
    char json[MAX_LINE];
    char name[32];
    uint32_t hold_ms;
};

static SimState states[MAX_STATES];
static int      n_states = 0;
static int      cur = 0;
static bool     playing = true;
static bool     connected = true;
static uint8_t  linked = 1;            // computers connected while `connected`, bit n = slot n
static uint8_t  paired = 1;
static bool     pairing = false;
static uint32_t pairing_at = 0;
static int      key_host = HOST_NONE;
static bool     pending = false;      // a state is queued for main's next poll
static uint32_t delivered_ms = 0;

// Keyboard-injected payloads (sim_inject_*): the current state's payload with
// a few fast-clock keys overlaid, delivered ahead of the scenario. Under a
// controller every payload comes this way (sim_ble_push), with no scenario.
#define MAX_INJECT 8
static char     inject_q[MAX_INJECT][MAX_LINE];
static int      inject_host[MAX_INJECT];
static int      inject_n = 0;
static bool     es_delivered = false;   // some payload carried `es` (signals has a baseline)
static uint32_t inject_es = 9000;
static int      inject_activity = 0;
static bool     inject_alert = false;

static const char* FALLBACK[] = {
    "{\"name\":\"fresh\",\"s\":3.0,\"sr\":295,\"w\":12.0,\"wr\":9000,\"st\":\"allowed\",\"ok\":true}",
    "{\"name\":\"mid\",\"s\":48.0,\"sr\":150,\"w\":35.0,\"wr\":7200,\"st\":\"allowed\",\"ok\":true}",
    "{\"name\":\"high\",\"s\":92.0,\"sr\":30,\"w\":71.0,\"wr\":4600,\"st\":\"allowed\",\"ok\":true}",
    "{\"name\":\"reset+chime\",\"hold_ms\":4000,\"s\":2.0,\"sr\":298,\"w\":72.0,\"wr\":4500,\"st\":\"allowed\",\"c\":true,\"ok\":true}",
};

static void add_state(const char* line) {
    if (n_states >= MAX_STATES) return;
    size_t len = strlen(line);
    while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) len--;
    if (!len || line[0] == '#') return;   // blank lines / comments
    SimState* s = &states[n_states];
    if (len >= MAX_LINE) len = MAX_LINE - 1;
    memcpy(s->json, line, len);
    s->json[len] = 0;
    s->hold_ms = 3000;
    snprintf(s->name, sizeof(s->name), "state %d", n_states + 1);
    // "name" and "hold_ms" ride along in the payload; main's parse_json
    // ignores unknown keys so the line is delivered as-is.
    JsonDocument doc;
    if (deserializeJson(doc, s->json) == DeserializationError::Ok) {
        s->hold_ms = doc["hold_ms"] | 3000;
        const char* nm = doc["name"] | (const char*)NULL;
        if (nm) snprintf(s->name, sizeof(s->name), "%s", nm);
    }
    n_states++;
}

static void load_scenario(void) {
    const char* tries[] = { getenv("SIM_SCENARIO"), "sim/scenario.jsonl",
                            "firmware/sim/scenario.jsonl", "../sim/scenario.jsonl" };
    FILE* f = NULL;
    for (const char* t : tries) {
        if (!t) continue;
        f = fopen(t, "r");
        if (f) { printf("[sim] scenario: %s\n", t); break; }
    }
    if (f) {
        char line[MAX_LINE];
        while (fgets(line, sizeof(line), f)) add_state(line);
        fclose(f);
    }
    if (!n_states) {
        printf("[sim] no scenario file found — using built-in states\n");
        for (const char* l : FALLBACK) add_state(l);
    }
}

static void refresh_title(void) {
    char t[96];
    snprintf(t, sizeof(t), "Clawdmeter sim — %s[%d/%d] %s %s",
             connected ? "" : "(disconnected) ",
             cur + 1, n_states, states[cur].name,
             playing ? "\xE2\x96\xB6" : "\xE2\x8F\xB8");
    sim_display_set_title(t);
}

void ble_init(void) {
    if (sim_ctrl_active()) return;   // payloads arrive through sim_ble_push()
    load_scenario();
    pending = true;
    refresh_title();
}

void sim_ble_push(int host, const char* json) {
    if (inject_n >= MAX_INJECT || !(ble_linked_hosts() & (1 << host))) return;
    inject_host[inject_n] = host;
    snprintf(inject_q[inject_n], MAX_LINE, "%s", json);
    inject_n++;
}

void sim_ble_set_host(int host, bool c) {
    const uint8_t bit = 1 << host;
    if (!c) {
        linked &= ~bit;
        return;
    }
    if (!(paired & bit)) pairing = false;
    paired |= bit;
    linked |= bit;
}

void sim_ble_set_link(bool c) {
    connected = c;
    if (c && !linked) sim_ble_set_host(0, true);
}

void ble_tick(void) {
    if (!connected || pending || !playing || n_states == 0) return;
    if (millis() - delivered_ms >= states[cur].hold_ms) {
        cur = (cur + 1) % n_states;
        pending = true;
        refresh_title();
    }
}

ble_state_t ble_get_state(void) {
    return ble_linked_hosts() ? BLE_STATE_CONNECTED : BLE_STATE_DISCONNECTED;
}
const char* ble_get_device_name(void) { return "Clawdmeter (sim)"; }
const char* ble_get_mac_address(void) { return "00:51:4D:00:00:01"; }

void ble_clear_bonds(void) {
    printf("[sim] bonds cleared\n");
    paired = linked = 0;
    inject_n = 0;
}
void ble_print_status(void) { printf("BLE status: state=%s (sim)\n", ble_linked_hosts() ? "CONNECTED" : "ADVERTISING"); }
void ble_disconnect_all(void) { printf("[sim] disconnect\n"); }

bool ble_open_pairing(void) {
    if (paired == (1 << HOST_SLOTS) - 1) return false;
    pairing = true;
    pairing_at = millis();
    return true;
}
void ble_close_pairing(void) { pairing = false; }
bool ble_pairing_open(void) { return pairing && millis() - pairing_at < HOST_PAIR_MS; }
uint8_t ble_linked_hosts(void) { return connected ? linked : 0; }
void ble_set_host(int host) { key_host = host; }
int ble_data_host(void) {
    if (!connected) return HOST_NONE;
    return inject_n > 0 ? inject_host[0] : pending ? 0 : HOST_NONE;
}
const char* ble_get_data(int host) {
    (void)host;
    static char out[MAX_LINE];
    if (inject_n > 0) {
        memcpy(out, inject_q[0], MAX_LINE);
        for (int i = 1; i < inject_n; i++) {
            memcpy(inject_q[i - 1], inject_q[i], MAX_LINE);
            inject_host[i - 1] = inject_host[i];
        }
        inject_n--;
    } else {
        pending = false;
        delivered_ms = millis();
        memcpy(out, states[cur].json, MAX_LINE);
    }
    if (strstr(out, "\"es\"")) es_delivered = true;
    return out;
}
void ble_send_ack(int host)  { (void)host; }
void ble_send_nack(int host) { (void)host; printf("[sim] payload NACKed — check the scenario JSON\n"); }
void ble_request_refresh(void) {}
void ble_send_dismiss(int host) { printf("[sim] TX to computer %d {\"dismiss\":true}\n", host + 1); }
void ble_send_next_account(void) { printf("[sim] TX {\"next\":true}\n"); }
void ble_set_battery_level(int pct) { (void)pct; }

void ble_keyboard_report(const uint8_t r[8]) {
    printf("[sim] HID report to computer %d mod=0x%02X keys=%02X %02X %02X\n", key_host + 1, r[0], r[2], r[3], r[4]);
}
void ble_consumer_press(uint16_t usage) { printf("[sim] HID consumer 0x%03X\n", usage); }
void ble_consumer_release(void) { printf("[sim] HID consumer release\n"); }

// ---- Playback controls (called from the sim_platform event pump) ----
void sim_playback_toggle(void) {
    playing = !playing;
    delivered_ms = millis();   // restart the hold timer on resume
    refresh_title();
}
void sim_playback_step(int dir) {
    if (!n_states) return;
    playing = false;
    cur = (cur + dir + n_states) % n_states;
    pending = true;
    refresh_title();
}
void sim_playback_jump(int idx) {
    if (idx < 0 || idx >= n_states) return;
    playing = false;
    cur = idx;
    pending = true;
    refresh_title();
}
void sim_playback_toggle_link(void) {
    sim_ble_set_link(!connected);
    refresh_title();
}

// ---- Keyboard injection (sim_platform.cpp key map) ----
static void inject(void (*edit)(JsonDocument&)) {
    if (inject_n >= MAX_INJECT || n_states == 0) return;
    JsonDocument doc;
    if (deserializeJson(doc, states[cur].json) != DeserializationError::Ok) return;
    doc.remove("c");                  // never re-trigger a scenario chime / alert
    doc.remove("b");
    doc.remove("m");
    doc.remove("x");
    doc["rp"] = false;
    edit(doc);
    serializeJson(doc, inject_q[inject_n], MAX_LINE);
    inject_host[inject_n] = 0;
    inject_n++;
}

static char ev_char = 'p';
static void set_event(JsonDocument& d) {
    static char ev[2];
    ev[0] = ev_char; ev[1] = 0;
    d["e"] = (const char*)ev;
    d["es"] = inject_es;
}

void sim_inject_event(char ev) {
    ev_char = ev;
    if (!es_delivered) {              // signals treats the first `es` as a baseline
        inject_es++;
        inject(set_event);
        es_delivered = true;
    }
    inject_es++;
    inject(set_event);
    printf("[sim] inject hook event '%c' (es %lu)\n", ev, (unsigned long)inject_es);
}

static void set_activity(JsonDocument& d) { d["a"] = inject_activity; }
void sim_inject_activity_cycle(void) {
    inject_activity = (inject_activity + 1) % 4;
    inject(set_activity);
    printf("[sim] inject activity a=%d\n", inject_activity);
}

static void set_alert(JsonDocument& d) {
    if (inject_alert) { d["m"] = "Bash: pio run -e waveshare_amoled_216"; d["b"] = true; }
    else              d["x"] = true;
}
void sim_inject_alert_toggle(void) {
    inject_alert = !inject_alert;
    inject(set_alert);
    printf("[sim] inject attention %s\n", inject_alert ? "alert" : "clear");
}
