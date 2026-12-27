#pragma once
#include <stdint.h>
#include "theme_palette.h"
#include "display_sleep.h"

// Plain data, no Arduino types, so payload parsing and the signal logic can be
// unit-tested on the host (test/test_signals).

// An alert's message (`m`) with its end. Whoever keeps one keeps all of it.
#define ALERT_LEN 128

struct UsageData {
    float session_pct;       // utilization 0-100 (5h window Pro/Max; spending % Enterprise)
    int session_reset_mins;  // minutes until reset
    float weekly_pct;        // 7-day utilization (Pro/Max only; 0 for Enterprise)
    int weekly_reset_mins;   // minutes until weekly reset (Pro/Max only)
    int16_t fable_pct;       // `wf` Fable's weekly % of its own limit (0-999); -1 = absent
                             //   (unknown or no Fable limit): no overlay (fable.h)
    char status[16];         // "allowed", "limited", etc.
    bool chime;              // play the session-reset chime; false unless the app opts in
    bool beep;               // Claude needs attention: play the chime once for this packet
    char alert_msg[ALERT_LEN]; // attention message for the status line; empty = no alert
    bool alert_clear;        // the session moved on: end the alert
    bool enterprise;         // true = Enterprise spending-limit account
    bool weekly_only;        // true = no 5-hour limit (acct "week", verified Ultra):
                             //   session_pct / session_reset_mins carry the week,
                             //   copied from w / wr by payload_parse
    bool codex;              // `pv` "codex": an OpenAI Codex account (a trial). The
                             //   numbers are drawn on the Codex screen (white bars,
                             //   "Codex" pill) and never reach Clawd's rate math
    char account[25];        // `an` the shown account's short name ("~/.codex"),
                             //   printable ASCII, at most 24; "" = absent (one
                             //   account, or an older app). A change tells the
                             //   account apart (signals) and shows it for a
                             //   moment (ui)
    bool account_auto;       // `al` 1: that account is the most recent one
                             //   (the app picks it), not one chosen; shown
                             //   as "Auto: <name>"
    int16_t resets_held;     // `rc` Codex reset credits held (0-999); -1 = absent:
                             //   no Resets card
    int8_t  resets_expiry_n; // `rx` how many expiry dates came (0-10); -1 = absent
    char    resets_expiry[10][8]; // `rx` each held credit's expiry, host-local
                             //   ("Dec 1"), soonest first
    int time_pct;            // 0-100: fraction of billing period elapsed (Enterprise)
    int period_days;         // total billing period length in days (Enterprise)
    char reset_date[12];     // formatted reset date e.g. "Jul 1" (Enterprise)
    long clock_epoch;        // local wall-clock epoch (s) from the app; 0 = not provided
    long reset_epoch;        // `lt` the same for the reset lines and Voxel World, while the title clock is off; 0 = not provided
    int16_t session_shift;   // `so` minutes the clock moves (daylight saving) before the session
                             //   reset, e.g. -60; 0 = none or not sent
    int16_t weekly_shift;    // `wo` the same before the weekly reset
    int  clock_fmt;          // 12 or 24 (hour format from the app); defaults to 24
    // ---- Fast clock (Claude Code hooks via the app). All optional: an older
    // app sends none of them and the fields read as "absent" below, which
    // the signal logic treats exactly like "no hooks installed".
    int8_t   activity;       // `a`  0-3 tool-call activity level; -1 = absent
    char     event;          // `e`  latest hook event: 'p' prompt, 's' stop,
                             //      'b' back after a gap; '\0' = absent. Other
                             //      chars pass through for forward compat.
    bool     has_event_seq;  // `es` present
    uint32_t event_seq;      // `es` sequence number; react once per change
    int16_t  sessions;       // `n`  sessions with a hook event in the last 5 min; -1 = absent
    bool     replay;         // `rp` 1 = the usage numbers repeat the last poll;
                             //      the rate math and reset detection skip it
    bool     stale;          // `sl` 1 = the app couldn't read these numbers again
                             //      for too long: shown as stale, and always a replay
    int8_t   liveliness;     // `lv` 1-5 (clamped); -1 = absent (keep the saved level)
    int16_t  attn_anim_s;    // `aa` attention animation, seconds 0-120 (0 = off); -1 = absent
    int8_t   pace_marker;    // `pm` 1 = pace marker on the usage bars, 0 = off; -1 = absent
    int8_t   voxel_world;    // `vw` 1 = Voxel World, the block-world look, 0 = off; -1 = absent
    int8_t   voxel_weather;  // `wx` the weather in Voxel World: 0 clear, 1 its own, 2 snow; -1 = absent
    int16_t  town;           // `tn` the town in Voxel World, 0-5999: century * 1000 + how far it is built towards the next; -1 = absent (not known)
    int8_t   wear;           // `wn` how much it has crumbled, 0-100; -1 = absent
    int8_t   reset_time;     // `rt` how the reset lines read: a ResetTimeMode; -1 = absent
    int16_t  screensaver;    // `ss` screensaver after this many quiet minutes, 0-60 (0 = never); -1 = absent
    int8_t   tap_face;       // `pk` 1 = a tap on the meters raises the face, 0 = it doesn't; -1 = absent
    int8_t   display_sleep;  // `ds` when the panel goes dark on its own: a DisplaySleepMode; -1 = absent
    QuietHours quiet_hours;  // `qs`/`qe` minutes until the quiet hours next begin and end;
                             //      zeroes = absent or out of range (display_sleep.h)
    int8_t   rotation;       // `ro` -1 = auto, 0-3 = fixed quarter turns CW; -2 = absent or invalid
    int32_t  btn_primary;    // `k1` PRIMARY button action (button_action.h); -1 = absent
    int32_t  btn_secondary;  // `k2` the same for SECONDARY; -1 = absent
    int32_t  btn_pwr;        // `k3` the same for a PWR short press; -1 = absent
    bool     has_theme;      // `th` present and well-formed
    uint32_t theme[TH_COUNT];// `th` the palette, 0xRRGGBB per token (theme_palette.h)
    bool     has_fable_color;// `fc` present and well-formed
    uint32_t fable_color;    // `fc` the Fable overlay's colour, 0xRRGGBB (fable.h)
    bool ok;                 // data parse succeeded
    bool valid;              // false until first successful parse
};

// What session_pct measures: 0 the 5-hour session, 1 the week (weekly_only),
// 2 the spend (enterprise). A change of kind is not a reset or a rise.
static inline int usage_meter_kind(const UsageData* d) {
    return d->enterprise ? 2 : d->weekly_only ? 1 : 0;
}
