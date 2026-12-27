#include "slow_log.h"

const char* const SLOW_NAMES[SLOW_PARTS] = {"draw", "touch", "ble", "power", "imu", "sound", "display", "rest"};

void SlowClock::begin(uint32_t now_us) {
    begun = last = now_us;
    inside = 0;
    for (auto& u : us) u = 0;
}
void SlowClock::done(SlowPart p, uint32_t now_us) {
    const uint32_t took = now_us - last;
    us[p] += took > inside ? took - inside : 0;
    inside = 0;
    last = now_us;
}
void SlowClock::within(SlowPart p, uint32_t took_us) {
    us[p] += took_us;
    inside += took_us;
}
void SlowClock::end(uint32_t now_us, uint32_t now_ms, uint8_t what) {
    done(SLOW_REST, now_us);
    if (!log || now_us - begun < SLOW_US) return;
    SlowRound& r = log->round[log->count++ % SLOW_ROUNDS];
    r.at_ms = now_ms;
    r.us = now_us - begun;
    r.what = what;
    for (int i = 0; i < SLOW_PARTS; i++) r.part[i] = us[i] >> 6 > 0xffff ? 0xffff : us[i] >> 6;
}
const SlowRound* slow_round(const SlowLog* log, int i) {
    if (!log) return nullptr;
    const uint32_t kept = log->count < SLOW_ROUNDS ? log->count : SLOW_ROUNDS;
    return i < 0 || (uint32_t)i >= kept ? nullptr : &log->round[(log->count - kept + i) % SLOW_ROUNDS];
}
