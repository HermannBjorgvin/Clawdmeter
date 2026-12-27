#pragma once
#include "data.h"

// Daemon → device JSON payload (one line written to the RX characteristic).
// Pure: no Arduino, no Serial, so it runs in the native unit tests.
//
// Every key is optional. Absent keys parse to the same defaults the firmware
// has always used, so an old daemon produces exactly the UsageData it always
// did, with the fast-clock fields reading "absent" (activity -1, event '\0',
// has_event_seq false, sessions -1, replay false).
//
//   s  sr  w  wr  st  c  b  m  x  acct  tp  pd  rd  t  tf  ok   (long-standing)
//   lt  local wall-clock epoch for the reset lines and for the sun, moon and
//       weather of Voxel World, sent instead of t while the title clock is off
//       (tf is its hour format); 0 absent
//   so  wo  minutes the clock moves (daylight saving) before the session and
//       weekly resets, sent only then; 0 absent
//   acct "pro" (default), "ent" (s/sr = spend), "week" (no 5-hour limit: s/sr
//        arrive as 0/-1 for older firmware; w/wr/wo are copied into the session
//        fields and shown alone in the first card)
//   a   activity level 0-3 (clamped)          e   latest event, first char used
//   es  event sequence number (uint32)        n   active sessions (clamped 0..999)
//   rp  1 = usage numbers are a replay        lv  liveliness 1-5 (clamped), -1 absent
//   sl  1 = the numbers are stale in the app too: they come along with a
//       setting or an alert, are never shown as live, and count as a replay
//   aa  attention animation seconds 0-120 (clamped, 0 = off), -1 absent
//   pm  pace marker on the usage bars, 1 on / 0 off, -1 absent
//   tn  the town in Voxel World, 0-5999 (voxel/world_town.h), -1 absent: not
//       known, so the board keeps the last one it had
//   wn  how much it has crumbled, 0-100, -1 absent
//   rt  the reset lines: 0 countdown, 1 time, 2 both (reset_time.h;
//       unknown values read as the countdown), -1 absent
//   ss  screensaver after this many quiet minutes 0-60 (0 = never), -1 absent
//   pk  face on tap (the peek), 1 on / 0 off, -1 absent
//   ds  display sleep: 0 off, 1 quiet hours, 2 with the computer (unknown
//       values read as off), -1 absent
//   qs  minutes until the quiet hours next begin, qe until they next end,
//       each 1-1440; zeroes when either is absent or out of range
//   ro  display rotation: -1 auto, 0-3 fixed quarter turns CW; -2 absent or
//       anything else (keep the saved setting)
//   k1  PRIMARY button action, k2 SECONDARY, k3 PWR short press
//       (button_action.h), -1 absent or unknown
//   th  the palette: TH_COUNT 6-digit hex colours run together (theme_palette.h);
//       has_theme false when absent or malformed
//   pv  "codex" = an OpenAI Codex account (a trial): the Codex screen
//   rc  Codex reset credits held (0-999, -1 absent)
//   rx  each held credit's expiry date ("Dec 1"), soonest first, at most 10
//       (resets_expiry_n -1 absent)
//
// Returns false on malformed JSON; `*err` (if non-null) then points at a
// static description. `out` is fully overwritten on success, untouched on
// failure.
bool payload_parse(const char* json, UsageData* out, const char** err);
