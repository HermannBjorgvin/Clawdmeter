#include "hosts.h"
#include <string.h>

int host_find(const HostList* l, const char* addr) {
    if (!addr[0]) return HOST_NONE;
    for (int i = 0; i < HOST_SLOTS; i++)
        if (strcmp(l->addr[i], addr) == 0) return i;
    return HOST_NONE;
}

int host_count(const HostList* l) {
    int n = 0;
    for (int i = 0; i < HOST_SLOTS; i++)
        if (l->addr[i][0]) n++;
    return n;
}

HostAdmit host_admit(HostList* l, const char* addr, bool pairing_open, int* slot) {
    *slot = host_find(l, addr);
    if (*slot != HOST_NONE) return HOST_KNOWN;
    const int n = host_count(l);
    if (n == HOST_SLOTS) return HOST_REFUSED_FULL;
    if (n > 0 && !pairing_open) return HOST_REFUSED_CLOSED;
    for (int i = 0; i < HOST_SLOTS; i++) {
        if (l->addr[i][0]) continue;
        strncpy(l->addr[i], addr, sizeof(l->addr[i]) - 1);
        l->addr[i][sizeof(l->addr[i]) - 1] = '\0';
        *slot = i;
        break;
    }
    return HOST_ADDED;
}

bool host_ends_pairing(HostAdmit admit, bool new_keys) {
    return admit == HOST_ADDED || (admit == HOST_KNOWN && new_keys);
}

void host_control_clear(HostControl* c) {
    memset(c, 0, sizeof(*c));
    c->active = HOST_NONE;
}

void host_control_links(HostControl* c, uint8_t mask) {
    for (int i = 0; i < HOST_SLOTS; i++) {
        c->host[i].linked = mask & (1 << i);
        if (c->host[i].linked) continue;
        c->host[i].heard = false;
        c->host[i].account[0] = '\0';
        c->host[i].settings = 0;
    }
    if (c->active != HOST_NONE && c->host[c->active].linked) return;
    int best = HOST_NONE;
    for (int i = 0; i < HOST_SLOTS; i++) {
        if (!c->host[i].linked) continue;
        if (best == HOST_NONE || c->host[i].turn > c->host[best].turn
            || (c->host[i].turn == c->host[best].turn && c->host[i].heard > c->host[best].heard))
            best = i;
    }
    if (best == HOST_NONE) return;
    c->active = best;
    if (c->host[best].turn) c->host[best].turn = ++c->turns;
}

void host_control_quiet(HostControl* c) {
    if (c->active != HOST_NONE) c->host[c->active].heard = false;
}

static uint32_t settings_hash(const UsageData* d) {
    uint32_t h = 2166136261u;
    auto add = [&h](uint32_t v) { h = (h ^ v) * 16777619u; };
    const int32_t values[] = {
        d->chime, d->clock_fmt, d->clock_epoch > 0, d->liveliness, d->attn_anim_s, d->pace_marker,
        d->reset_time, d->screensaver, d->tap_face, d->display_sleep, d->rotation,
        d->btn_primary, d->btn_secondary, d->btn_pwr,
    };
    for (int32_t v : values) add(v);
    if (d->has_theme) for (uint32_t color : d->theme) add(color);
    if (d->has_fable_color) add(d->fable_color);
    return h ? h : 1;
}

bool host_control_payload(HostControl* c, int slot, const UsageData* d) {
    auto& h = c->host[slot];
    if (!h.linked && slot != c->active) return false;
    const bool event = d->has_event_seq && h.seq.have && d->event_seq != h.seq.last;
    if (d->has_event_seq) h.seq = { true, d->event_seq };
    else h.seq = { true, 0 };   // the next one is new, even if a restarted app counts from 1 again
    bool changed = false;   // the shown account, how it was picked, or a setting
    if (d->account[0]) {
        changed = h.account[0] && (strcmp(d->account, h.account) != 0 || d->account_auto != h.account_auto);
        memcpy(h.account, d->account, sizeof(h.account));
        h.account_auto = d->account_auto;
    }
    if (d->ok) {
        const uint32_t settings = settings_hash(d);
        changed |= h.settings && settings != h.settings;
        h.settings = settings;
    }
    const bool prompt = event && (d->event == 'p' || d->event == 'b')
                     && (!d->codex || d->account_auto);   // Claude's, and a chosen Codex account shows none of it
    const bool calls = changed || prompt || d->beep || d->alert_msg[0];
    const bool idle = c->active == HOST_NONE || !c->host[c->active].heard;
    if (slot != c->active && (calls || (idle && d->ok))) c->active = slot;
    if (d->ok || calls) h.heard = true;
    if (slot != c->active) return false;
    h.turn = ++c->turns;
    return true;
}
