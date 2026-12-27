//! The JSON written to the device's RX characteristic.
//!
//! Keys match `payload_parse()` in `firmware/src/payload.cpp`, in the order
//! the old daemons wrote them, plus the Fable weekly % `wf`, the Codex keys
//! `pv`, `rc`, `rx`, the additive fast-clock fields `a`, `e`, `es`, `n`, `rp`
//! and the device settings `lv`, `aa`, `pm`, `ss`, `pk`, `ds`, `qs`, `qe`, `k1`–`k3`,
//! `th`, `ro`, `fc`, `vw`, `wx`, `tn` and `wn` (old firmware ignores unknown keys).

use chrono::{DateTime, Datelike, Months, TimeZone, Utc};
use serde::Serialize;

use crate::config::{ClockMode, Palette, QuietHours, Rgb, TimeOfDay};
use crate::usage::{Provider, ResetCredits, SpendPeriod, UsageReading};

/// One device payload. `None` fields are omitted.
#[derive(Debug, Clone, Default, PartialEq, Serialize)]
pub struct Payload {
    /// Session % used (spend % for "ent"; 0 for "week").
    #[serde(skip_serializing_if = "Option::is_none")]
    pub s: Option<u32>,
    /// Minutes until the session resets; -1 = window not started (always
    /// for "week").
    #[serde(skip_serializing_if = "Option::is_none")]
    pub sr: Option<i64>,
    /// Weekly % used.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub w: Option<u32>,
    /// Minutes until the weekly reset; -1 = unknown.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub wr: Option<i64>,
    /// Fable's own weekly % used ([`UsageReading::fable`]), drawn inside
    /// the weekly bar at [`crate::usage::FABLE_WEEKLY_SHARE_PCT`] of its
    /// width. Absent when unknown or the account has no Fable limit (never 0
    /// for "no data"), and on spend-capped ("ent") payloads.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub wf: Option<u32>,
    /// Status: "allowed", "limited" (a window or the spend cap is used up)
    /// or "overage" (extra usage is paying). Stored, not shown, by the firmware.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub st: Option<String>,
    /// Account kind: "pro" (5h/7d windows), "week" (weekly windows only, no
    /// 5-hour limit, e.g. verified Ultra) or "ent" (spending limit).
    #[serde(skip_serializing_if = "Option::is_none")]
    pub acct: Option<String>,
    /// Whose usage the numbers are: "codex" for a Codex account (the device
    /// draws its Codex screen); absent for Claude.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub pv: Option<String>,
    /// The shown account's name ([`account_name`], `~/.codex`): the device
    /// names it for a moment when it changes (and now and then as a
    /// reminder), and starts its rate math over on another account's
    /// numbers. Sent with two or more accounts; absent with one.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub an: Option<String>,
    /// 1 = that account is the most recent one (the app picks it), not a
    /// chosen one: the device shows "Auto: <name>". Only with `an`.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub al: Option<u8>,
    /// Codex reset credits held. Absent when unknown: no Resets card.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub rc: Option<u32>,
    /// Each held reset credit's expiry date, host-local like `rd` ("Dec 1"),
    /// soonest first, at most 10. Absent when unknown.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub rx: Option<Vec<String>>,
    /// Enterprise: % of the billing period elapsed.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub tp: Option<u32>,
    /// Enterprise: billing period length in days.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub pd: Option<u32>,
    /// Enterprise: reset date text, e.g. "Jul 1".
    #[serde(skip_serializing_if = "Option::is_none")]
    pub rd: Option<String>,
    /// Local wall-clock epoch (UTC epoch shifted by the local offset).
    #[serde(skip_serializing_if = "Option::is_none")]
    pub t: Option<i64>,
    /// Hour format, 12 or 24: the title clock's (`t`), else the reset lines' (`lt`).
    #[serde(skip_serializing_if = "Option::is_none")]
    pub tf: Option<u8>,
    /// Local wall-clock epoch for the reset lines and Voxel World, sent
    /// instead of `t` while the title clock is off and `rt` asks for the time
    /// or the board can draw that world. Older firmware ignores it.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub lt: Option<i64>,
    /// Minutes the local clock moves before the session reset, a
    /// daylight-saving change ([`clock_shift`]): the device adds it to the
    /// reset's wall-clock time. Sent only when not 0, while `rt` asks for
    /// the time.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub so: Option<i32>,
    /// The same before the weekly reset.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub wo: Option<i32>,
    /// 1 = the session-reset chime may sound.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub c: Option<u8>,
    /// Data is valid. `false` alone means "no data" (e.g. logged out).
    pub ok: bool,
    /// 1 = beep for this alert.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub b: Option<u8>,
    /// Attention message (ASCII).
    #[serde(skip_serializing_if = "Option::is_none")]
    pub m: Option<String>,
    /// 1 = end the alert.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub x: Option<u8>,
    /// Activity level 0-3 (PostToolUse per minute).
    #[serde(skip_serializing_if = "Option::is_none")]
    pub a: Option<u8>,
    /// Latest event: "p" prompt, "s" stop, "b" back after a gap.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub e: Option<String>,
    /// Sequence number of `e`, so the device reacts once.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub es: Option<u32>,
    /// Sessions with a hook event in the last 5 minutes.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub n: Option<u32>,
    /// 1 = the usage numbers are a replay, not a fresh poll (heartbeats and
    /// writes between polls): the rate math ignores them. Fast-clock fields in
    /// the same write still count.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub rp: Option<u8>,
    /// `1`: the numbers are stale here too (missed polls). The device takes
    /// the rest of the write and shows them as stale, not as live.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub sl: Option<u8>,
    /// How lively Clawd is, 1 (No-nonsense) to 5 (All-nonsense). The device
    /// keeps the last value it got across reboots.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub lv: Option<u8>,
    /// Seconds Clawd points and waves for an alert, 0 = no animation (the
    /// alert itself is unchanged). The device keeps the last value it got.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub aa: Option<u16>,
    /// 1 = a pace marker on the usage bars: the fill shows whether usage is
    /// ahead of the elapsed share of its window. The device keeps the last
    /// value it got.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub pm: Option<u8>,
    /// How the meters say when a window resets
    /// ([`crate::config::ResetTime::code`]): 0 the countdown, 1 the clock
    /// time, 2 both. The device keeps the last value it got.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub rt: Option<u8>,
    /// Minutes of quiet before Clawd's face covers the meters, 0 = never.
    /// The device keeps the last value it got.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub ss: Option<u8>,
    /// 1 = a tap on the meters brings Clawd's face up, 0 = it doesn't. The
    /// device keeps the last value it got.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub pk: Option<u8>,
    /// When the panel goes dark on its own
    /// ([`crate::config::DisplaySleep::code`]). The device keeps the last
    /// value it got.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub ds: Option<u8>,
    /// Minutes until the quiet hours next begin ([`quiet_countdown`]).
    #[serde(skip_serializing_if = "Option::is_none")]
    pub qs: Option<u16>,
    /// Minutes until the quiet hours next end.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub qe: Option<u16>,
    /// What the primary button does ([`crate::buttons::ButtonAction::code`]).
    /// The device keeps the last value it got.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub k1: Option<u32>,
    /// What the secondary button does, like `k1`.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub k2: Option<u32>,
    /// What a PWR short press does, like `k1`.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub k3: Option<u32>,
    /// The device's colours: 11 six-digit hex colours run together
    /// ([`crate::config::Palette::to_hex`]). The device keeps the last value
    /// it got.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub th: Option<Palette>,
    /// The Fable overlay's colour, six hex digits ([`Palette::fable`]): its
    /// own key, so `th` stays the eleven colours older firmware accepts. The
    /// device keeps the last value it got.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub fc: Option<Rgb>,
    /// Screen rotation on boards that rotate: -1 = auto, 0-3 = fixed quarter
    /// turns clockwise ([`crate::config::Rotation::code`]). The device keeps
    /// the last value it got; other boards ignore it.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub ro: Option<i8>,
    /// Voxel World, the block-world look: 1 on, 0 off. Sent only to a board
    /// whose INFO says it can draw it (`vw`); it keeps the last value it got.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub vw: Option<u8>,
    /// The weather in Voxel World: 0 clear, 1 the device's own, 2 snow
    /// ([`crate::config::VoxelWeather::code`]). Sent and kept like `vw`.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub wx: Option<u8>,
    /// How far the town there has grown, 0 to 5999: century * 1000 + how far
    /// it is built towards the next, from the 17th on ([`crate::town`]). To the
    /// same boards. Absent when nobody has counted yet or `vw` is 0, never 0 for
    /// that; the device keeps the last one it got.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub tn: Option<u16>,
    /// How much it has crumbled, 0 (in good order) to 100. Always with `tn`.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub wn: Option<u8>,
}

/// Every key [`Payload`] can emit, in serialization order.
pub const PAYLOAD_KEYS: &[&str] = &[
    "s", "sr", "w", "wr", "wf", "st", "acct", "pv", "an", "al", "rc", "rx", "tp", "pd", "rd", "t", "tf", "lt", "so",
    "wo", "c", "ok", "b", "m", "x", "a", "e", "es", "n", "rp", "sl", "lv", "aa", "pm", "rt", "ss", "pk", "ds", "qs",
    "qe", "k1", "k2", "k3", "th", "fc", "ro", "vw", "wx", "tn", "wn",
];

/// The fast-clock keys added in v0.4 (old firmware ignores them).
pub const ADDITIVE_KEYS: &[&str] = &["a", "e", "es", "n", "rp"];

/// The longest account name the device gets (`an`; its buffer holds 24).
pub const ACCOUNT_NAME_MAX: usize = 24;

/// The most reset dates (`rx`) a device shows: its Resets card has six
/// chips (`MAX_RESET_CHIPS` in the firmware's `ui.cpp`), and with more
/// credits than cells it shows one fewer and "+N more" from `rc`.
pub const RX_DEVICE_MAX: usize = 6;

/// An account's name for the device (`an`): its folder as the app writes it
/// (`~/.codex` under `home`, else the whole path, with `/`), printable
/// ASCII (anything else `?`, as the device's status font has those), at
/// most [`ACCOUNT_NAME_MAX`] bytes: a longer one keeps its end after `..`.
pub fn account_name(dir: &std::path::Path, home: Option<&std::path::Path>) -> String {
    let name = match home.and_then(|h| dir.strip_prefix(h).ok()) {
        Some(rest) if rest.as_os_str().is_empty() => "~".to_owned(),
        Some(rest) => format!("~/{}", rest.to_string_lossy().replace('\\', "/")),
        None => dir.to_string_lossy().replace('\\', "/"),
    };
    let ascii: String = name.chars().map(|c| if (' '..='~').contains(&c) { c } else { '?' }).collect();
    if ascii.len() <= ACCOUNT_NAME_MAX {
        ascii
    } else {
        format!("..{}", &ascii[ascii.len() - (ACCOUNT_NAME_MAX - 2)..])
    }
}

/// Minutes the local clock in `tz` moves between `now` and `at` (`so`/`wo`):
/// the offset in force at `at` less today's, e.g. -60 across the change back
/// to winter time. `None` when it doesn't move.
pub fn clock_shift<Tz: TimeZone>(at: DateTime<Utc>, now: DateTime<Utc>, tz: &Tz) -> Option<i32> {
    use chrono::Offset;
    let offset = |t: DateTime<Utc>| t.with_timezone(tz).offset().fix().local_minus_utc();
    Some((offset(at) - offset(now)) / 60).filter(|&m| m != 0)
}

/// From the reset's nearest minute to the whole second of `now` that `t` /
/// `lt` carry. The device draws the reset time as that second plus these
/// minutes, rounded to the minute, which lands on the reset's minute at
/// every second of a write only when the reset is a whole minute: Claude's
/// fall a fraction short of one (`01:59:59.879`), Codex's on any second.
fn minutes_until(at: DateTime<Utc>, now: DateTime<Utc>) -> i64 {
    minutes_left(reset_minute(at) - now.timestamp())
}

/// A reset as unix seconds, at its nearest whole minute, as `minutes_until`
/// counts to it, so the app's own countdowns agree with the device's.
pub fn reset_minute(at: DateTime<Utc>) -> i64 {
    (at.timestamp_millis() + 30_000).div_euclid(60_000) * 60
}

/// Whole minutes in `secs`, as the device is sent them (`sr`, `wr`):
/// rounded like the bash daemon's sprintf("%.0f"), clamped at 0. The app's
/// own countdowns use it too, so they read the same as the device.
pub fn minutes_left(secs: i64) -> i64 {
    if secs <= 0 {
        0
    } else {
        (secs + 30) / 60
    }
}

/// Wall-clock fields for the `clock` setting.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct ClockFields {
    /// Local epoch (`t`).
    pub local_epoch: i64,
    /// 12 or 24 (`tf`).
    pub hour_format: u8,
}

/// Compute `t`/`tf` for `mode` (None when the clock is off).
pub fn clock_fields(
    mode: ClockMode,
    now: DateTime<Utc>,
    utc_offset_secs: i64,
    locale_12h: bool,
) -> Option<ClockFields> {
    let hour_format = match mode {
        ClockMode::Off => return None,
        ClockMode::H12 => 12,
        ClockMode::H24 => 24,
        ClockMode::Auto => {
            if locale_12h {
                12
            } else {
                24
            }
        }
    };
    Some(ClockFields { local_epoch: now.timestamp() + utc_offset_secs, hour_format })
}

/// `qs` and `qe` for `quiet` at `now`: the minutes until the quiet hours next
/// begin and next end, each 1..=1440. The device has no clock, so it counts
/// them down and repeats them daily; a moment that is now is a whole day
/// away, which is how "they began this minute" and "they ended this minute"
/// are told apart.
pub fn quiet_countdown(quiet: QuietHours, now: DateTime<Utc>, utc_offset_secs: i64) -> (u16, u16) {
    const DAY_SECS: u32 = 24 * 3600;
    let local_secs = (now.timestamp() + utc_offset_secs).rem_euclid(i64::from(DAY_SECS)) as u32;
    let minutes_until = |at: TimeOfDay| {
        let secs = (u32::from(at.minutes()) * 60 + DAY_SECS - local_secs) % DAY_SECS;
        match secs.div_ceil(60) {
            0 => 1440,
            m => m as u16,
        }
    };
    (minutes_until(quiet.from), minutes_until(quiet.to))
}

/// Billing-period fields for a spend-capped account.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct BillingPeriod {
    /// `tp`: % of the period elapsed (0-100).
    pub elapsed_pct: u32,
    /// `pd`: period length in days.
    pub days: u32,
    /// `rd`: reset date as "Nov 1" (host-local), empty when unknown.
    pub reset_date: String,
}

impl BillingPeriod {
    /// What the old daemons sent when the reset was missing or garbage.
    pub fn unknown() -> Self {
        BillingPeriod { elapsed_pct: 0, days: 30, reset_date: String::new() }
    }
}

/// `tp` / `pd` / `rd` for a period ending at `reset`, like the old daemons'
/// `_billing_period_info`: a monthly period starts on the same day and time
/// one calendar month earlier (clamped to the month's length), in `tz`.
/// Weekly and daily periods are 7 days and 1 day.
pub fn billing_period<Tz: TimeZone>(
    reset: Option<DateTime<Utc>>,
    period: SpendPeriod,
    tz: &Tz,
    now: DateTime<Utc>,
) -> BillingPeriod
where
    Tz::Offset: std::fmt::Display,
{
    let Some(end_utc) = reset else { return BillingPeriod::unknown() };
    let end = end_utc.with_timezone(tz);
    let start_utc = match period {
        SpendPeriod::Daily => Some(end_utc - chrono::Duration::days(1)),
        SpendPeriod::Weekly => Some(end_utc - chrono::Duration::days(7)),
        SpendPeriod::Monthly => end
            .naive_local()
            .checked_sub_months(Months::new(1))
            .and_then(|n| tz.from_local_datetime(&n).earliest())
            .map(|d| d.with_timezone(&Utc)),
    };
    let Some(start_utc) = start_utc else { return BillingPeriod::unknown() };
    let len = (end_utc - start_utc).num_seconds();
    if len <= 0 {
        return BillingPeriod::unknown();
    }
    let elapsed = (now - start_utc).num_seconds() as f64 / len as f64 * 100.0;
    BillingPeriod {
        elapsed_pct: elapsed.round().clamp(0.0, 100.0) as u32,
        days: (len as f64 / 86_400.0).round() as u32,
        reset_date: format!("{} {}", end.format("%b"), end.day()),
    }
}

impl Payload {
    /// The usage part for a reading, as of `now`. Reset countdowns are
    /// recomputed from the absolute reset time, so a replay is exact. The
    /// billing-period date is in the host's local zone.
    pub fn from_reading(r: &UsageReading, now: DateTime<Utc>) -> Self {
        Self::from_reading_in(r, now, &chrono::Local)
    }

    /// [`Payload::from_reading`] with an explicit zone for `rd` / `tp`.
    pub fn from_reading_in<Tz: TimeZone>(r: &UsageReading, now: DateTime<Utc>, tz: &Tz) -> Self
    where
        Tz::Offset: std::fmt::Display,
    {
        let st = if r.overage {
            "overage"
        } else if r.limited() {
            "limited"
        } else {
            "allowed"
        };
        if let (true, Some(sp)) = (r.is_spend_only(), &r.spend) {
            // The old daemons' "ent" payload: s is the spend %, the weekly
            // meter becomes the billing-period box.
            let bp = billing_period(sp.resets_at, sp.period.unwrap_or(SpendPeriod::Monthly), tz, now);
            return Payload {
                s: Some(sp.pct),
                sr: Some(sp.resets_at.map_or(0, |t| minutes_until(t, now))),
                w: Some(0),
                wr: Some(0),
                st: Some(st.to_owned()),
                acct: Some("ent".to_owned()),
                tp: Some(bp.elapsed_pct),
                pd: Some(bp.days),
                rd: Some(bp.reset_date),
                ok: true,
                ..Default::default()
            };
        }
        let (s, sr) = match &r.session {
            Some(w) => (w.pct, w.resets_at.map_or(-1, |t| minutes_until(t, now))),
            None => (0, -1),
        };
        let (w, wr) = match &r.week {
            Some(win) => (win.pct, win.resets_at.map_or(-1, |t| minutes_until(t, now))),
            None => (0, -1),
        };
        let shift = |win: &Option<crate::usage::Window>| {
            win.as_ref().and_then(|w| w.resets_at).and_then(|t| clock_shift(t, now, tz))
        };
        // No 5-hour limit: `s`/`sr` stay "not started", so firmware that
        // doesn't know "week" draws exactly what it always did; newer
        // firmware shows `w`/`wr` alone and follows the week.
        let acct = if r.no_session_limit() { "week" } else { "pro" };
        let mut p = Payload {
            s: Some(s),
            sr: Some(sr),
            w: Some(w),
            wr: Some(wr),
            // Dropped by the engine unless `rt` asks for the time.
            so: if sr > 0 { shift(&r.session) } else { None },
            wo: if wr > 0 { shift(&r.week) } else { None },
            // Fable is Claude's: a Codex payload never carries `wf`.
            wf: r.fable().filter(|_| r.provider == Provider::Claude).map(|f| f.pct),
            st: Some(st.to_owned()),
            acct: Some(acct.to_owned()),
            ok: true,
            ..Default::default()
        };
        if r.provider == Provider::Codex {
            p.pv = Some("codex".to_owned());
            if let Some(c) = r.resets.as_ref().map(|c| c.at(now)) {
                p.rc = Some(c.held);
                if !c.expiries.is_empty() {
                    let day = |t: &DateTime<Utc>| {
                        let l = t.with_timezone(tz);
                        format!("{} {}", l.format("%b"), l.day())
                    };
                    p.rx = Some(c.expiries.iter().take(ResetCredits::MAX_EXPIRIES).map(day).collect());
                }
            }
        }
        p
    }

    /// The "no data" payload (every account logged out).
    pub fn no_data() -> Self {
        Payload { ok: false, ..Default::default() }
    }

    /// Age a payload by `secs` like the bash daemon's `age_payload`: positive
    /// `sr`/`wr` tick down by whole minutes (clamped at 0) and `t` advances.
    pub fn aged(&self, secs: i64) -> Self {
        let mins = secs / 60;
        let mut p = self.clone();
        for x in [&mut p.sr, &mut p.wr].into_iter().flatten() {
            if *x > 0 {
                *x = (*x - mins).max(0);
            }
        }
        if let Some(t) = &mut p.t {
            if *t > 0 {
                *t += secs;
            }
        }
        p
    }

    /// Compact JSON.
    pub fn to_json(&self) -> String {
        serde_json::to_string(self).expect("payload serializes")
    }

    /// JSON for one write of at most `limit` bytes: drop the reset dates
    /// past the [`RX_DEVICE_MAX`] the device shows, the latest first, then
    /// `rp` where `sl` says as much, then the town (`tn` and `wn`), `wx` and
    /// `vw`, which the device has stored and the next write repeats, then
    /// shorten the alert message, then drop it, until it fits (Python
    /// daemon's `encode_payload`). The device counts the dates it wasn't
    /// sent in its "+N more" from `rc`, so its Resets card looks the same.
    pub fn encode(&self, limit: usize) -> Vec<u8> {
        let mut p = self.clone();
        let mut data = p.to_json().into_bytes();
        while data.len() > limit {
            match p.rx.as_mut() {
                Some(rx) if rx.len() > RX_DEVICE_MAX => rx.truncate(rx.len() - 1),
                _ => break,
            }
            data = p.to_json().into_bytes();
        }
        if data.len() > limit && p.sl.is_some() && p.rp.take().is_some() {
            data = p.to_json().into_bytes();
        }
        let stored: [fn(&mut Payload); 3] = [|p| (p.tn, p.wn) = (None, None), |p| p.wx = None, |p| p.vw = None];
        for drop in stored {
            if data.len() > limit {
                drop(&mut p);
                data = p.to_json().into_bytes();
            }
        }
        let mut msg = p.m.clone().unwrap_or_default();
        while data.len() > limit && !msg.is_empty() {
            let over = data.len() - limit;
            let keep = msg.len().saturating_sub(over + 3);
            msg.truncate(keep);
            let trimmed = msg.trim_end().to_owned();
            msg = trimmed;
            p.m = Some(if msg.is_empty() { String::new() } else { format!("{msg}...") });
            data = p.to_json().into_bytes();
        }
        if data.len() > limit {
            p.m = None;
            data = p.to_json().into_bytes();
        }
        data
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::usage::Window;
    use std::collections::BTreeSet;

    fn at(s: &str) -> DateTime<Utc> {
        DateTime::parse_from_rfc3339(s).unwrap().with_timezone(&Utc)
    }

    #[test]
    fn a_daylight_saving_change_before_a_reset_is_sent_as_its_shift() {
        use chrono_tz::America::Los_Angeles;
        // Sat 31 Oct 2026, noon PDT (UTC-7). The session resets the same
        // afternoon; the week Thu 5 Nov 05:00Z, after the change to PST
        // (UTC-8): Wed 4 Nov 9:00pm, not 10:00pm.
        let now = at("2026-10-31T19:00:00Z");
        let reading = UsageReading {
            session: Some(Window { pct: 10, resets_at: Some(at("2026-10-31T22:59:59.879Z")) }),
            week: Some(Window { pct: 20, resets_at: Some(at("2026-11-05T05:00:00Z")) }),
            ..Default::default()
        };
        let p = Payload::from_reading_in(&reading, now, &Los_Angeles);
        assert_eq!((p.so, p.wo), (None, Some(-60)));
        // What the device draws (`reset_time.cpp`), from `lt` (now, PDT).
        let lt = now.timestamp() - 7 * 3600;
        let drawn = (lt + p.wr.unwrap() * 60 + 29) / 60 * 60 + i64::from(p.wo.unwrap()) * 60;
        let wall = chrono::NaiveDateTime::parse_from_str("2026-11-04 21:00", "%Y-%m-%d %H:%M").unwrap();
        assert_eq!(drawn, wall.and_utc().timestamp());
        // A due window carries none.
        let due = UsageReading { week: Some(Window { pct: 20, resets_at: Some(now) }), ..reading };
        assert_eq!(Payload::from_reading_in(&due, now, &Los_Angeles).wo, None);
    }

    #[test]
    fn a_reset_off_the_minute_reads_as_its_nearest_minute_at_every_second() {
        // The device's reset time: (t + mins * 60 + 29) / 60 * 60
        // (`reset_time.cpp`), `t` the write's whole second. Claude's endpoint
        // resets fall just short of the minute; Codex's on any second.
        let two = at("2026-11-07T02:00:00Z").timestamp();
        for (reset, minute) in [
            ("2026-11-07T01:59:59.879601+00:00", two),
            ("2026-11-07T02:00:04Z", two),
            ("2026-11-07T02:00:29.9Z", two),
            ("2026-11-07T02:00:30Z", two + 60),
            ("2026-11-07T02:00:45Z", two + 60),
        ] {
            let reset = at(reset);
            for back in 91..4 * 3600 {
                // A fraction into the second, as a real write's clock is.
                let now = DateTime::from_timestamp(two - back, 700_000_000).unwrap();
                let mins = minutes_until(reset, now);
                assert_eq!((now.timestamp() + mins * 60 + 29) / 60 * 60, minute, "{reset}, {back} s before");
            }
            // The app's own countdowns count to the same minute.
            assert_eq!(reset_minute(reset), minute);
        }
    }

    fn p(json: &str) -> Payload {
        let v: serde_json::Value = serde_json::from_str(json).unwrap();
        let g = |k: &str| v.get(k);
        Payload {
            s: g("s").and_then(|x| x.as_u64()).map(|x| x as u32),
            sr: g("sr").and_then(|x| x.as_i64()),
            w: g("w").and_then(|x| x.as_u64()).map(|x| x as u32),
            wr: g("wr").and_then(|x| x.as_i64()),
            st: g("st").and_then(|x| x.as_str()).map(Into::into),
            acct: g("acct").and_then(|x| x.as_str()).map(Into::into),
            tp: g("tp").and_then(|x| x.as_u64()).map(|x| x as u32),
            pd: g("pd").and_then(|x| x.as_u64()).map(|x| x as u32),
            rd: g("rd").and_then(|x| x.as_str()).map(Into::into),
            t: g("t").and_then(|x| x.as_i64()),
            tf: g("tf").and_then(|x| x.as_u64()).map(|x| x as u8),
            c: g("c").and_then(|x| x.as_u64()).map(|x| x as u8),
            ok: g("ok").and_then(|x| x.as_bool()).unwrap_or(false),
            ..Default::default()
        }
    }

    // Ported from the legacy daemon test test_bash_heartbeat.sh (payload aging).
    #[test]
    fn aging_like_bash() {
        assert_eq!(
            p(r#"{"s":13,"sr":73,"w":21,"wr":6913,"st":"allowed","acct":"pro","ok":true}"#).aged(300).to_json(),
            r#"{"s":13,"sr":68,"w":21,"wr":6908,"st":"allowed","acct":"pro","ok":true}"#
        );
        assert_eq!(
            p(r#"{"s":13,"sr":73,"w":21,"wr":6913,"st":"allowed","ok":true}"#).aged(59).to_json(),
            r#"{"s":13,"sr":73,"w":21,"wr":6913,"st":"allowed","ok":true}"#
        );
        assert_eq!(
            p(r#"{"s":13,"sr":2,"w":21,"wr":0,"st":"allowed","c":1,"t":1758300000,"tf":12,"ok":true}"#)
                .aged(245)
                .to_json(),
            r#"{"s":13,"sr":0,"w":21,"wr":0,"st":"allowed","t":1758300245,"tf":12,"c":1,"ok":true}"#
        );
        assert_eq!(
            p(r#"{"s":99,"sr":61,"w":0,"wr":0,"st":"allowed","acct":"ent","tp":40,"pd":30,"rd":"Oct 1","ok":true}"#)
                .aged(60)
                .to_json(),
            r#"{"s":99,"sr":60,"w":0,"wr":0,"st":"allowed","acct":"ent","tp":40,"pd":30,"rd":"Oct 1","ok":true}"#
        );
        // Not started (-1) is never aged.
        assert_eq!(p(r#"{"sr":-1,"ok":true}"#).aged(600).sr, Some(-1));
    }

    #[test]
    fn from_reading() {
        let now = at("2026-10-13T05:40:00Z");
        let r = UsageReading {
            session: Some(Window { pct: 15, resets_at: Some(at("2026-10-13T07:00:00Z")) }),
            week: Some(Window { pct: 6, resets_at: Some(at("2026-10-18T22:00:00Z")) }),
            ..Default::default()
        };
        assert_eq!(
            Payload::from_reading(&r, now).to_json(),
            r#"{"s":15,"sr":80,"w":6,"wr":8180,"st":"allowed","acct":"pro","ok":true}"#
        );
        let not_started = UsageReading { session: None, ..r.clone() };
        let pl = Payload::from_reading(&not_started, now);
        assert_eq!((pl.s, pl.sr), (Some(0), Some(-1)));
        // Rounds to the nearest minute, clamps at 0.
        let soon = UsageReading {
            session: Some(Window { pct: 100, resets_at: Some(at("2026-10-13T05:40:31Z")) }),
            ..Default::default()
        };
        let pl = Payload::from_reading(&soon, now);
        assert_eq!((pl.sr, pl.st.as_deref()), (Some(1), Some("limited")));
        assert_eq!(Payload::from_reading(&soon, at("2026-10-13T06:00:00Z")).sr, Some(0));
        assert_eq!(Payload::no_data().to_json(), r#"{"ok":false}"#);
    }

    #[test]
    fn fable_weekly_key() {
        let now = at("2026-10-13T05:40:00Z");
        let week = Window { pct: 60, resets_at: Some(at("2026-10-18T22:00:00Z")) };
        let fable = |pct| ("fable".to_owned(), Window { pct, ..week.clone() });
        let r = UsageReading { week: Some(week.clone()), models: vec![fable(40)], ..Default::default() };
        assert_eq!(
            Payload::from_reading(&r, now).to_json(),
            r#"{"s":0,"sr":-1,"w":60,"wr":8180,"wf":40,"st":"allowed","acct":"pro","ok":true}"#,
            "matched ignoring case, right after the week"
        );
        // A real 0 % is sent; no Fable window (unknown, or no such limit) is
        // no key at all, never 0.
        assert_eq!(Payload::from_reading(&UsageReading { models: vec![fable(0)], ..r.clone() }, now).wf, Some(0));
        let none = UsageReading { models: vec![], ..r.clone() };
        assert!(!Payload::from_reading(&none, now).to_json().contains("wf"));
        let opus = UsageReading { models: vec![("Opus".into(), week.clone())], ..r.clone() };
        assert_eq!(Payload::from_reading(&opus, now).wf, None, "other scoped models aren't drawn");
        // The weekly-only meter carries it too; a spend-capped payload has no
        // weekly bar to draw it in.
        let ultra = UsageReading { session_limit: crate::usage::SessionLimit::Absent, ..r.clone() };
        assert_eq!(Payload::from_reading(&ultra, now).wf, Some(40));
        let spend = UsageReading {
            week: None,
            spend: Some(crate::usage::Spend { pct: 20, resets_at: None, period: None }),
            ..r.clone()
        };
        assert_eq!(Payload::from_reading(&spend, now).wf, None);
        // Replays keep it as it is.
        assert_eq!(Payload::from_reading(&r, now).aged(600).wf, Some(40));
    }

    // Ported from the enterprise branch of the old daemons
    // (`_billing_period_info`, test_windows_poll.py's guards).
    #[test]
    fn billing_period_like_the_old_daemons() {
        use chrono_tz::Tz;
        let utc: Tz = "UTC".parse().unwrap();
        let now = at("2026-10-16T00:00:00Z");
        // Oct 1 -> Nov 1: 31 days, 15 elapsed.
        let bp = billing_period(Some(at("2026-11-01T00:00:00Z")), SpendPeriod::Monthly, &utc, now);
        assert_eq!(bp, BillingPeriod { elapsed_pct: 48, days: 31, reset_date: "Nov 1".into() });
        // Mar 31 reset: the period starts Feb 28 (clamped), like calendar.monthrange.
        let bp =
            billing_period(Some(at("2027-03-31T00:00:00Z")), SpendPeriod::Monthly, &utc, at("2027-03-01T00:00:00Z"));
        assert_eq!((bp.days, bp.reset_date.as_str()), (31, "Mar 31"));
        assert_eq!(bp.elapsed_pct, 3);
        // January reset steps back into December of the previous year.
        let bp = billing_period(Some(at("2027-01-15T00:00:00Z")), SpendPeriod::Monthly, &utc, now);
        assert_eq!((bp.days, bp.elapsed_pct), (31, 0), "before the period: clamped at 0");
        // After the reset: clamped at 100.
        let bp = billing_period(Some(at("2026-10-10T00:00:00Z")), SpendPeriod::Weekly, &utc, now);
        assert_eq!((bp.days, bp.elapsed_pct), (7, 100));
        // The date is host-local: midnight UTC is still Oct 31 in New York.
        let ny: Tz = "America/New_York".parse().unwrap();
        let bp = billing_period(Some(at("2026-11-01T00:00:00Z")), SpendPeriod::Monthly, &ny, now);
        assert_eq!(bp.reset_date, "Oct 31");
        // No reset: the old daemons' neutral default.
        assert_eq!(billing_period(None, SpendPeriod::Monthly, &utc, now), BillingPeriod::unknown());
    }

    #[test]
    fn spend_only_reading_is_the_enterprise_payload() {
        use crate::usage::Spend;
        let utc: chrono_tz::Tz = "UTC".parse().unwrap();
        let now = at("2026-10-16T00:00:00Z");
        let r = UsageReading {
            spend: Some(Spend { pct: 41, resets_at: Some(at("2026-11-01T00:00:00Z")), period: None }),
            ..Default::default()
        };
        assert_eq!(
            Payload::from_reading_in(&r, now, &utc).to_json(),
            r#"{"s":41,"sr":23040,"w":0,"wr":0,"st":"allowed","acct":"ent","tp":48,"pd":31,"rd":"Nov 1","ok":true}"#
        );
        // Session/week lines win over a spend line (subscription view).
        let both = UsageReading { session: Some(Window { pct: 5, resets_at: None }), ..r.clone() };
        assert_eq!(Payload::from_reading_in(&both, now, &utc).acct.as_deref(), Some("pro"));
        // Over the cap, no reset known.
        let over =
            UsageReading { spend: Some(Spend { pct: 104, resets_at: None, period: None }), ..Default::default() };
        let p = Payload::from_reading_in(&over, now, &utc);
        assert_eq!(
            (p.st.as_deref(), p.sr, p.tp, p.pd, p.rd.as_deref()),
            (Some("limited"), Some(0), Some(0), Some(30), Some(""))
        );
    }

    #[test]
    fn status_string() {
        let now = at("2026-10-13T05:40:00Z");
        let w = |pct| Some(Window { pct, resets_at: None });
        let st = |r: UsageReading| Payload::from_reading(&r, now).st.unwrap();
        assert_eq!(st(UsageReading { session: w(40), week: w(99), ..Default::default() }), "allowed");
        assert_eq!(st(UsageReading { session: w(40), week: w(100), ..Default::default() }), "limited");
        assert_eq!(st(UsageReading { session: w(100), week: w(10), overage: true, ..Default::default() }), "overage");
    }

    #[test]
    fn quiet_hours_count_down() {
        let night = QuietHours::default(); // 23:00 to 07:00
        let countdown = |now, offset| quiet_countdown(night, at(now), offset);
        assert_eq!(countdown("2026-10-13T22:00:00Z", 0), (60, 540));
        assert_eq!(countdown("2026-10-13T22:59:30Z", 0), (1, 481), "a part of a minute counts as one");
        assert_eq!(countdown("2026-10-13T23:00:00Z", 0), (1440, 480), "begun: the next beginning is tomorrow's");
        assert_eq!(countdown("2026-10-14T03:00:00Z", 0), (1200, 240));
        assert_eq!(countdown("2026-10-14T07:00:00Z", 0), (960, 1440), "ended: the next end is tomorrow's");
        // The host's local time, either side of UTC.
        assert_eq!(countdown("2026-10-13T21:00:00Z", 3600), (60, 540));
        assert_eq!(countdown("2026-10-14T01:00:00Z", -3 * 3600), (60, 540));
    }

    #[test]
    fn clock() {
        let now = at("2026-10-13T12:00:00Z");
        assert_eq!(clock_fields(ClockMode::Off, now, 3600, true), None);
        let f = clock_fields(ClockMode::Auto, now, 3600, true).unwrap();
        assert_eq!((f.local_epoch, f.hour_format), (now.timestamp() + 3600, 12));
        assert_eq!(clock_fields(ClockMode::H24, now, 0, true).unwrap().hour_format, 24);
    }

    // Ported from the legacy daemon test test_attention.py::test_encode_payload_fits.
    #[test]
    fn encode_fits() {
        let base = Payload { s: Some(4), ok: true, b: Some(1), ..Default::default() };
        let short = Payload { m: Some("hi".into()), ..base.clone() }.encode(180);
        let v: serde_json::Value = serde_json::from_slice(&short).unwrap();
        assert_eq!(v["m"], "hi");
        let long = Payload { m: Some("x".repeat(200)), ..base.clone() }.encode(120);
        assert!(long.len() <= 120);
        let v: serde_json::Value = serde_json::from_slice(&long).unwrap();
        assert!(v["m"].as_str().unwrap().ends_with("..."));
        let tiny = Payload { m: Some("x".repeat(200)), ..base.clone() }.encode(26);
        let v: serde_json::Value = serde_json::from_slice(&tiny).unwrap();
        assert!(v.get("m").is_none());
        // Reset dates past the six the device shows go before the message,
        // the latest first, and never below six.
        let dates: Vec<String> = (1..=10).map(|d| format!("Dec {d}")).collect();
        let codex = Payload { m: Some("Permission".into()), rc: Some(10), rx: Some(dates.clone()), ..base };
        let full = codex.to_json().len();
        let v: serde_json::Value = serde_json::from_slice(&codex.encode(full - 20)).unwrap();
        assert_eq!((v["m"].as_str(), v["rx"].as_array().unwrap().len()), (Some("Permission"), 7));
        assert_eq!(v["rx"][6], "Dec 7", "the soonest kept");
        let v: serde_json::Value = serde_json::from_slice(&codex.encode(full - 40)).unwrap();
        assert_eq!(v["rx"].as_array().unwrap().len(), RX_DEVICE_MAX);
        assert!(v["m"].as_str().unwrap_or_default().len() < "Permission".len(), "then the message: {v}");
    }

    // The six dates the app keeps are as many as the device's Resets card
    // has chips.
    #[test]
    fn rx_device_max_matches_firmware() {
        let ui = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../../firmware/src/ui.cpp");
        let Ok(src) = std::fs::read_to_string(&ui) else {
            eprintln!("firmware source not found at {}; skipping", ui.display());
            return;
        };
        let define = format!("#define MAX_RESET_CHIPS {RX_DEVICE_MAX}");
        assert!(src.lines().any(|l| l.trim() == define), "MAX_RESET_CHIPS changed");
    }

    // A Codex account: the usage keys as a Claude account's (weekly-only is
    // "week", a 5-hour window the normal shape), plus `pv` and the reset
    // credits. Unknown details are left out, never 0.
    #[test]
    fn codex_payload() {
        use crate::usage::SessionLimit;
        let now = at("2026-11-16T02:00:00Z");
        let week = Window { pct: 34, resets_at: Some(at("2026-11-21T23:18:04Z")) };
        let r = UsageReading {
            week: Some(week.clone()),
            session_limit: SessionLimit::Absent,
            provider: Provider::Codex,
            resets: Some(ResetCredits {
                held: 3,
                expiries: vec![at("2026-11-27T09:00:00Z"), at("2026-12-10T18:30:00Z"), at("2026-12-31T23:30:00Z")],
            }),
            ..Default::default()
        };
        assert_eq!(
            Payload::from_reading_in(&r, now, &chrono::Utc).to_json(),
            r#"{"s":0,"sr":-1,"w":34,"wr":8478,"st":"allowed","acct":"week","pv":"codex","rc":3,"rx":["Nov 27","Dec 10","Dec 31"],"ok":true}"#
        );
        // Dates are the host's: the last one is New Year's Day an hour east.
        let east = chrono::FixedOffset::east_opt(3600).unwrap();
        assert_eq!(Payload::from_reading_in(&r, now, &east).rx.unwrap()[2], "Jan 1");
        let partial = UsageReading { resets: Some(ResetCredits { held: 2, ..Default::default() }), ..r.clone() };
        assert_eq!(
            Payload::from_reading(&partial, now).to_json(),
            r#"{"s":0,"sr":-1,"w":34,"wr":8478,"st":"allowed","acct":"week","pv":"codex","rc":2,"ok":true}"#
        );
        // A reading kept past its soonest credit's expiry (a parked or offline
        // account): that credit is gone from `rc` and `rx` until the next poll.
        let later = at("2026-11-28T00:00:00Z");
        let p = Payload::from_reading_in(&r, later, &chrono::Utc);
        assert_eq!((p.rc, p.rx), (Some(2), Some(vec!["Dec 10".to_owned(), "Dec 31".to_owned()])));
        let no_resets = UsageReading { resets: None, ..r.clone() };
        assert!(!Payload::from_reading(&no_resets, now).to_json().contains("\"rc\""));
        let five_hour = UsageReading {
            session: Some(Window { pct: 12, resets_at: Some(at("2026-11-16T04:00:00Z")) }),
            session_limit: SessionLimit::Applies,
            resets: None,
            ..r.clone()
        };
        assert_eq!(
            Payload::from_reading(&five_hour, now).to_json(),
            r#"{"s":12,"sr":120,"w":34,"wr":8478,"st":"allowed","acct":"pro","pv":"codex","ok":true}"#
        );
        // Fable is Claude's: never `wf` with `pv`, whatever the reading holds.
        let with_fable = UsageReading { models: vec![("fable".into(), week.clone())], ..r.clone() };
        assert_eq!(Payload::from_reading(&with_fable, now).wf, None);
        // A Claude reading never carries them.
        let claude = UsageReading { provider: Provider::Claude, ..r };
        let j = Payload::from_reading(&claude, now).to_json();
        assert!(!j.contains("pv") && !j.contains("\"rc\""), "{j}");
    }

    // The device's account name: the folder as the app writes it, ASCII,
    // at most 24 bytes with the end kept.
    #[test]
    fn account_names() {
        use std::path::Path;
        let home = Some(Path::new("/home/u"));
        assert_eq!(account_name(Path::new("/home/u/.codex"), home), "~/.codex");
        assert_eq!(account_name(Path::new("/home/u"), home), "~");
        assert_eq!(account_name(Path::new("/srv/claude"), home), "/srv/claude");
        assert_eq!(account_name(Path::new("/home/u/.codex"), None), "/home/u/.codex");
        assert_eq!(account_name(Path::new("/home/u/caf\u{e9}"), home), "~/caf?");
        // A Windows-style separator reads as `/`, as the app writes folders.
        assert_eq!(account_name(Path::new("/srv/a\\b"), None), "/srv/a/b");
        let long = account_name(Path::new("/home/u/.claude-work-account-with-a-long-name"), home);
        assert_eq!(long, "..count-with-a-long-name");
        assert_eq!(long.len(), ACCOUNT_NAME_MAX);
    }

    /// Each kind of payload with every field it can carry at its widest,
    /// the longest alert line and three shortcuts still fits the app's
    /// 500-byte write without trimming `m`. The kinds don't mix: only
    /// Claude's carries `wf`/`fc`, only Codex's `pv`/`rc`/`rx`, and only a
    /// spend-only account's `tp`/`pd`/`rd`. Any of them names its account
    /// (`an`, `al`) with two or more. A Codex one with ten reset dates
    /// gives up the four the device has no chips for (`RX_DEVICE_MAX`), and
    /// `wx` and `vw` while an alert takes their place.
    #[test]
    fn widest_payload_fits() {
        let chord = 0x1_1F73; // hold, all four modifiers, F24
        let common = Payload {
            s: Some(100),
            sr: Some(300),
            w: Some(100),
            wr: Some(10_080),
            st: Some("overage".into()),
            acct: Some("week".into()),
            an: Some("x".repeat(ACCOUNT_NAME_MAX)),
            al: Some(1),
            t: Some(9_999_999_999),
            tf: Some(24),
            c: Some(1),
            ok: true,
            b: Some(1),
            m: Some("Clawdmeter test alert".into()),
            x: Some(1),
            a: Some(3),
            e: Some("p".into()),
            es: Some(u32::MAX),
            n: Some(99),
            rp: Some(1),
            sl: Some(1),
            lv: Some(5),
            aa: Some(120),
            pm: Some(1),
            rt: Some(2),
            ss: Some(30),
            pk: Some(1),
            ds: Some(1),
            qs: Some(1440),
            qe: Some(1440),
            k1: Some(chord),
            k2: Some(chord),
            k3: Some(chord),
            th: Some(Palette::default()),
            ro: Some(-1),
            vw: Some(1),
            wx: Some(2),
            tn: Some(5999),
            wn: Some(100),
            ..Default::default()
        };
        let claude = Payload { wf: Some(999), fc: Some(Palette::default().fable()), ..common.clone() };
        let codex = Payload {
            pv: Some("codex".into()),
            rc: Some(999),
            rx: Some(vec!["Sep 30".into(); ResetCredits::MAX_EXPIRIES]),
            ..common.clone()
        };
        let spend =
            Payload { acct: Some("ent".into()), tp: Some(100), pd: Some(31), rd: Some("Sep 30".into()), ..common };
        for pl in [claude, codex, spend] {
            // A daylight-saving change before both resets adds `so`/`wo`.
            // The Codex write then runs past 500 and gives up the end of the
            // alert text, never the shift, the chime or a date the device shows.
            let dst = Payload { so: Some(-60), wo: Some(-60), ..pl.clone() };
            let data = dst.encode(500);
            assert!(data.len() <= 500, "{} bytes with so/wo", data.len());
            let v: serde_json::Value = serde_json::from_slice(&data).unwrap();
            assert_eq!((v["so"].as_i64(), v["wo"].as_i64(), v["b"].as_i64()), (Some(-60), Some(-60), Some(1)));
            let m = v["m"].as_str().unwrap_or_default();
            assert!(pl.m.as_deref().unwrap().starts_with(m.trim_end_matches("...")), "{m:?}");
            assert!(v["rx"].as_array().is_none_or(|rx| rx.len() >= RX_DEVICE_MAX));

            let data = pl.encode(500);
            assert!(data.len() <= 500, "{} bytes", data.len());
            // Everything as it was but the dates past the device's six.
            let v: serde_json::Value = serde_json::from_slice(&data).unwrap();
            let kept = v["rx"].as_array().map(Vec::len);
            assert!(kept.is_none_or(|n| n >= RX_DEVICE_MAX), "{kept:?} dates");
            let rx = pl.rx.clone().map(|rx| rx[..kept.unwrap()].to_vec());
            let vw = pl.vw.filter(|_| v.get("vw").is_some());
            let wx = pl.wx.filter(|_| v.get("wx").is_some());
            assert!((vw.is_some() && wx.is_some()) || pl.pv.is_some(), "only a Codex alert is that long");
            let (tn, wn) = (pl.tn.filter(|_| v.get("tn").is_some()), pl.wn.filter(|_| v.get("wn").is_some()));
            assert_eq!(tn.is_some(), wn.is_some(), "one says nothing without the other");
            // `sl` says what `rp` does, so that goes before anything is lost.
            let rp = pl.rp.filter(|_| v.get("rp").is_some());
            assert!(rp.is_some() || pl.pv.is_some());
            let sent = Payload { rx, vw, wx, tn, wn, rp, ..pl.clone() };
            assert_eq!(String::from_utf8(data).unwrap(), sent.to_json());

            // The writes between alerts have room for both.
            let quiet = Payload { b: None, m: None, x: None, ..pl };
            let v: serde_json::Value = serde_json::from_slice(&quiet.encode(500)).unwrap();
            assert_eq!((v["vw"].as_i64(), v["wx"].as_i64()), (Some(1), Some(2)));
        }
    }

    #[test]
    fn full_payload_key_order() {
        let pl = Payload {
            s: Some(1),
            sr: Some(2),
            w: Some(3),
            wr: Some(4),
            wf: Some(5),
            st: Some("allowed".into()),
            acct: Some("pro".into()),
            pv: Some("codex".into()),
            an: Some("~/.codex".into()),
            al: Some(1),
            rc: Some(3),
            rx: Some(vec!["Dec 1".into()]),
            tp: Some(1),
            pd: Some(30),
            rd: Some("Oct 1".into()),
            t: Some(5),
            tf: Some(24),
            lt: Some(6),
            so: Some(60),
            wo: Some(-60),
            c: Some(1),
            ok: true,
            b: Some(1),
            m: Some("hi".into()),
            x: Some(1),
            a: Some(2),
            e: Some("p".into()),
            es: Some(7),
            n: Some(1),
            rp: Some(1),
            sl: Some(1),
            lv: Some(3),
            aa: Some(120),
            pm: Some(1),
            rt: Some(2),
            ss: Some(0),
            pk: Some(0),
            ds: Some(1),
            qs: Some(60),
            qe: Some(540),
            k1: Some(1),
            k2: Some(2),
            k3: Some(6),
            th: Some(Palette::default()),
            fc: Some(Palette::default().fable()),
            ro: Some(-1),
            vw: Some(1),
            wx: Some(2),
            tn: Some(2500),
            wn: Some(60),
        };
        let v: serde_json::Map<String, serde_json::Value> = serde_json::from_str(&pl.to_json()).unwrap();
        // serde_json's Map is sorted without preserve_order; check membership.
        let got: BTreeSet<&str> = v.keys().map(String::as_str).collect();
        let want: BTreeSet<&str> = PAYLOAD_KEYS.iter().copied().collect();
        assert_eq!(got, want);
        let json = pl.to_json();
        let positions: Vec<usize> = PAYLOAD_KEYS.iter().map(|k| json.find(&format!("\"{k}\":")).unwrap()).collect();
        assert!(positions.windows(2).all(|w| w[0] < w[1]), "keys serialize in PAYLOAD_KEYS order");
    }

    /// Every key the firmware's JSON parser reads is one we can send, and
    /// every key we send is either read by the firmware or one of the additive
    /// fast-clock keys. Scans every shared `firmware/src/*.cpp` (the parser
    /// lives in `payload.cpp`; older trees had it in `main.cpp`).
    #[test]
    fn keys_match_firmware_parser() {
        let src_dir = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../../firmware/src");
        let Ok(rd) = std::fs::read_dir(&src_dir) else {
            eprintln!("firmware source not found at {}; skipping", src_dir.display());
            return;
        };
        let mut fw = BTreeSet::new();
        for entry in rd.flatten() {
            let path = entry.path();
            if path.extension().is_none_or(|e| e != "cpp") {
                continue;
            }
            let src = std::fs::read_to_string(&path).unwrap_or_default();
            for part in src.split("doc[\"").skip(1) {
                if let Some(end) = part.find('"') {
                    fw.insert(part[..end].to_owned());
                }
            }
        }
        assert!(fw.contains("s") && fw.contains("ok"), "parser keys found: {fw:?}");
        let ours: BTreeSet<String> = PAYLOAD_KEYS.iter().map(|s| s.to_string()).collect();
        for k in &fw {
            assert!(ours.contains(k), "firmware reads {k:?}, which the payload never sends");
        }
        for k in &ours {
            assert!(
                fw.contains(k) || ADDITIVE_KEYS.contains(&k.as_str()),
                "payload sends {k:?}, which the firmware doesn't read"
            );
        }
    }
}
