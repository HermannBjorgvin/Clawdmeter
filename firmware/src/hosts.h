#pragma once
#include <stdint.h>
#include "data.h"

#define HOST_SLOTS   3
#define HOST_NONE    (-1)
#define HOST_PAIR_MS 120000UL
#define HOST_QUIET_MS 150000UL   // two missed heartbeats: its app is gone, though the OS may keep the link

struct HostList {
    char addr[HOST_SLOTS][18];   // identity address, "" = free
};

enum HostAdmit {
    HOST_KNOWN,
    HOST_ADDED,
    HOST_REFUSED_CLOSED,
    HOST_REFUSED_FULL,
};

int       host_find(const HostList* l, const char* addr);   // slot or HOST_NONE
int       host_count(const HostList* l);
HostAdmit host_admit(HostList* l, const char* addr, bool pairing_open, int* slot);

// Whether this was the pairing that open pairing waited for: a new computer, or
// one the board knew that paired again (`new_keys`). A known one reconnecting
// with its old keys isn't.
bool      host_ends_pairing(HostAdmit admit, bool new_keys);

struct HostSeq {
    bool     have;
    uint32_t last;
};

struct HostControl {
    int      active;   // slot the board follows, or HOST_NONE
    uint32_t turns;
    struct {
        bool     linked;
        bool     heard;      // numbers or an alert came on this link, within HOST_QUIET_MS
        HostSeq  seq;
        char     account[sizeof(UsageData::account)];   // the one it shows, "" = none named on this link
        bool     account_auto;
        uint32_t settings;   // settings_hash of its last numbers, 0 = none on this link
        uint32_t turn;       // `turns` at its last payload in control
    } host[HOST_SLOTS];
};

void host_control_clear(HostControl* c);

// `mask`: bit n set = slot n is linked. Control moves only when the active
// host is gone and another one is linked.
void host_control_links(HostControl* c, uint8_t mask);

// Nothing came from the active computer for HOST_QUIET_MS: the next one with
// numbers takes over.
void host_control_quiet(HostControl* c);

// Returns whether `slot` is in control, so its payload applies.
bool host_control_payload(HostControl* c, int slot, const UsageData* d);
