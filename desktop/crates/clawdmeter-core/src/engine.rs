//! The daemon's decisions, with no I/O: what to poll, when, and what to write
//! to the device. The runtime (app crate) feeds it events, poll results and
//! the clock, and performs the writes it asks for.

use std::collections::{BTreeMap, HashMap};
use std::path::PathBuf;
use std::time::SystemTime;

use chrono::{DateTime, TimeZone, Utc};

use crate::attention::{Alert, AttentionState};
use crate::backoff::SavedBlock;
use crate::cadence::{heartbeat_due, AccountClock, Cadence, PollReason, Scheduler};
use crate::config::{ButtonAction, ClockMode, DisplaySleep, Palette, QuietHours, ResetTime, Rotation, Settings};
use crate::events::{Activity, HookEvent, Signal};
use crate::payload::{clock_fields, quiet_countdown, Payload};
use crate::platform::Appearance;
use crate::probe::{self, Plan as ProbePlan, Source};
use crate::rate::{Mood, RateTracker};
use crate::selector::PlanSelector;
use crate::town::{LocalTime, Town};
use crate::usage::{AccountState, Provider, UsageError, UsageReading, STALE_AFTER_MISSES};

/// `a` changes are sent at most this often (s).
pub const ACTIVITY_MIN_INTERVAL: i64 = 5;
/// `e`/`es` ride along for this long after the event (s), so a device that
/// reconnects or reboots later doesn't react to an old event.
pub const EVENT_FRESH_SECS: i64 = 60;
/// Writes in a row the device couldn't read that are repeated at once; after
/// these it waits for the next regular one.
pub const MAX_REJECTED: u8 = 3;

/// Why a write happens.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum WriteKind {
    /// Fresh `/usage` numbers.
    Poll,
    /// Attention alert or clear.
    Attention,
    /// A hook event / activity / session-count change.
    Event,
    /// Keep-alive replay.
    Heartbeat,
    /// Every account is logged out: `{"ok":false}`.
    NoData,
}

/// A write the runtime should perform.
#[derive(Debug, Clone, PartialEq)]
pub struct Write {
    /// What to send.
    pub payload: Payload,
    /// Why.
    pub kind: WriteKind,
}

/// Host facts the payload needs at write time.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub struct HostClock {
    /// Local UTC offset (s), for `t`.
    pub utc_offset_secs: i64,
    /// `clock = auto` resolves to 12h.
    pub prefers_12h: bool,
}

/// A `/usage` poll to run now.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct PollPlan {
    /// Why (the earliest-due account's reason).
    pub reason: PollReason,
    /// The accounts due now; the rest wait (cadence, gap or backoff).
    pub accounts: Vec<PathBuf>,
    /// How to read each of `accounts` (same order): the probe, `/usage`, or
    /// a reading known without a call ([`crate::probe::choose_source`]).
    pub plans: Vec<ProbePlan>,
}

/// One account's last poll error, for the settings window.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct AccountError {
    /// The account (config dir).
    pub dir: PathBuf,
    /// What to tell the user.
    pub message: String,
    /// The app is retrying on its own (rate limit, timeout, odd output);
    /// otherwise the user has to act.
    pub retrying: bool,
}

/// Snapshot for the tray / status output.
#[derive(Debug, Clone, PartialEq, Default)]
pub struct EngineStatus {
    /// Account shown on the device.
    pub active_account: Option<PathBuf>,
    /// Its latest numbers.
    pub reading: Option<UsageReading>,
    /// Seconds since those numbers were read.
    pub age_secs: Option<i64>,
    /// Three misses in a row on the shown account.
    pub stale: bool,
    /// Every account failed with a login problem.
    pub logged_out: bool,
    /// Per-account last error, for the settings window.
    pub errors: Vec<AccountError>,
    /// An attention alert is up.
    pub attention: bool,
    /// Hook activity level 0-3.
    pub activity: u8,
    /// Sessions active in the last 5 min.
    pub sessions: u32,
    /// Hooks have been seen (fast clock available).
    pub hooks: bool,
    /// Mood from the rate math.
    pub mood: Option<Mood>,
    /// Unix seconds of the next scheduled poll.
    pub next_poll_at: Option<i64>,
    /// The earliest a refresh of the shown account can poll it (the
    /// per-account gap and backoff); `None`: right away.
    pub refresh_at: Option<i64>,
    /// The usage endpoint has blocked the shown account (a 429) until then:
    /// nothing asks it before.
    pub paused_until: Option<i64>,
    /// The shown account is being polled.
    pub polling: bool,
    /// The newest sign of Claude working on any Claude account, as unix
    /// seconds: now, while a Claude Code turn is running by the hook events
    /// ([`Activity::working`]); else the latest prompt or tool hook event
    /// or rise in an account's usage on a real poll ([`UsageMark`], the
    /// only sign without the hooks). `None`: none seen. A replay, a failed
    /// poll, a reading with nothing to compare and a Codex account's usage
    /// are no sign. A reader takes any change of the value as work (the
    /// order of two values means nothing after a step of the clock). Read
    /// by the tray for `keep_awake = claude`; nothing is polled for it.
    pub claude_work_at: Option<i64>,
}

/// Where a Claude account's main meter stood at its last answer, and how
/// many probe messages have gone out since, to tell the next rise
/// ([`UsageMark::rose`]).
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
struct UsageMark {
    pct: u32,
    /// Probe messages sent since `pct` was read (a probe that missed
    /// counts: its message may have gone out).
    probes: u32,
}

impl UsageMark {
    /// Take a new reading of the meter (`probed`: a probe message was sent
    /// for it). True when usage rose since the last reading by more than
    /// the probes sent in between explain. The mark follows the meter
    /// either way, so what the probes added never adds up.
    ///
    /// The allowance is one point for each probe: its messages are tiny,
    /// but they are usage, and an idle account's meter ticks over on them
    /// alone. Without it, or with one point in all, those ticks would read
    /// as work for as long as the 5-hour window runs.
    fn rose(&mut self, pct: u32, probed: bool) -> bool {
        let probes = self.probes + u32::from(probed);
        let rose = pct > self.pct.saturating_add(probes);
        *self = UsageMark { pct, probes: 0 };
        rose
    }
}

/// The daemon state machine.
#[derive(Debug)]
pub struct Engine {
    settings: Settings,
    scheduler: Scheduler,
    activity: Activity,
    attention: AttentionState,
    selector: PlanSelector<PathBuf>,
    accounts: BTreeMap<PathBuf, AccountState>,
    in_flight: Vec<PathBuf>,
    /// Codex accounts being polled ([`Engine::begin_codex_poll`]).
    codex_in_flight: Vec<PathBuf>,
    /// The shown Codex account's sign-in died and no account has a reading
    /// left: the device gets "no data" rather than keep its numbers.
    codex_gone: bool,
    /// The shown account: [`Engine::shown_choice`].
    active: Option<PathBuf>,
    /// The selector's pick: the account whose usage rose most recently.
    auto_active: Option<PathBuf>,
    /// The shown account changed to numbers read earlier (a new choice for
    /// the device, an account removed, the shown one dropping out), or
    /// a reconnect resends an account the device never had as a poll: the
    /// next write sends them as a replay.
    shown_changed: bool,
    /// The shown account is the selector's pick (`al`), as last worked
    /// out, so a change is noticed.
    shown_auto: bool,
    /// Only `al` changed (the same account picked another way): it goes
    /// out at once like a device setting, so not while the numbers are
    /// stale, as any ok write would keep the device from showing them
    /// stale; the next poll or alert carries it then.
    mode_changed: bool,
    /// The account whose numbers last went out as a poll, so in the
    /// device's rate math.
    polled_account: Option<PathBuf>,
    rate: RateTracker,
    /// The Claude account whose readings are in `rate`.
    rate_account: Option<PathBuf>,
    /// The user's home, so the device's account name reads `~/.codex`
    /// ([`Engine::set_home`]).
    home: Option<PathBuf>,
    hooks_installed: bool,
    fresh_poll: bool,
    logged_out: bool,
    last_write: Option<i64>,
    sent_seq: u32,
    sent_a: Option<u8>,
    sent_a_at: i64,
    sent_n: Option<u32>,
    /// The liveliness the device last got (`lv`).
    sent_lv: Option<u8>,
    /// The attention animation the device last got (`aa`).
    sent_aa: Option<u16>,
    /// The pace marker the device last got (`pm`).
    sent_pm: Option<u8>,
    /// How the meters say when a window resets, as the device last got it (`rt`).
    sent_rt: Option<u8>,
    /// The screensaver minutes the device last got (`ss`).
    sent_ss: Option<u8>,
    /// Face on tap as the device last got it (`pk`).
    sent_pk: Option<u8>,
    /// Display sleep as the device last got it (`ds`).
    sent_ds: Option<u8>,
    /// The quiet hours its last `qs`/`qe` counted down to; `None` when it
    /// got none.
    sent_quiet: Option<QuietHours>,
    /// The button actions the device last got (`k1`, `k2`, `k3`).
    sent_k: Option<[u32; 3]>,
    /// Last `th` sent.
    sent_th: Option<Palette>,
    /// The rotation the device last got (`ro`).
    sent_ro: Option<i8>,
    /// The connected board can draw Voxel World ([`Engine::set_voxel_board`]).
    voxel_board: bool,
    /// Voxel World as the device last got it (`vw`).
    sent_vw: Option<u8>,
    /// Its weather, likewise (`wx`).
    sent_wx: Option<u8>,
    /// The town there ([`Engine::set_town`]). `None`: nobody counts.
    town: Option<Town>,
    /// This computer's date is right, by the last word of the usage endpoint
    /// ([`UsageReading::clock_right`]). `None`: no answer yet.
    clock_right: Option<bool>,
    /// This computer's UTC offset, for the days of the town.
    utc_offset_secs: i64,
    /// Writes in a row the device couldn't read.
    rejected: u8,
    /// The OS's light/dark mode, which picks System's or Solarized's palette.
    appearance: Appearance,
    /// The clock's hour format the device last got (`tf`; 0 = no clock).
    sent_tf: Option<u8>,
    /// Whether that write carried the title clock (`t`), not just `lt`.
    sent_clock_on: Option<bool>,
    last_event_ts: Option<i64>,
    /// When a Claude account's usage last rose on a real poll
    /// ([`EngineStatus::claude_work_at`]).
    claude_rise_at: Option<i64>,
    /// Each Claude account's meter at its last sign of work.
    usage_marks: BTreeMap<PathBuf, UsageMark>,
    /// Latest prompt or tool activity that names no configured account.
    unattributed_activity: Option<i64>,
    /// A `claude` binary was found, so the probe can run.
    claude_found: bool,
    /// Listed folders that don't exist: planned as the idle source, never
    /// the probe ([`Engine::set_missing_folders`]).
    missing_folders: Vec<PathBuf>,
    /// A new alert should chime on this computer (`desktop_chime`).
    desktop_chime_due: bool,
}

/// A Codex account that can't be read until its sign-in is renewed: no
/// sign-in, or a token that has expired or was refused (never refreshed here).
fn codex_signed_out(e: &UsageError) -> bool {
    e.is_auth() || matches!(e, UsageError::TokenExpired | UsageError::TokenRejected)
}

fn utc(now: i64) -> DateTime<Utc> {
    Utc.timestamp_opt(now, 0).single().unwrap_or_default()
}

impl Engine {
    /// A fresh engine; the first `poll_due` fires immediately.
    pub fn new(settings: Settings) -> Self {
        let cadence = Cadence::from_settings(settings.poll_interval, settings.poll_interval_explicit);
        Engine {
            settings,
            scheduler: Scheduler::new(cadence),
            activity: Activity::default(),
            attention: AttentionState::default(),
            selector: PlanSelector::default(),
            accounts: BTreeMap::new(),
            in_flight: Vec::new(),
            codex_in_flight: Vec::new(),
            codex_gone: false,
            active: None,
            auto_active: None,
            shown_changed: false,
            shown_auto: false,
            mode_changed: false,
            polled_account: None,
            rate: RateTracker::default(),
            rate_account: None,
            home: None,
            hooks_installed: false,
            fresh_poll: false,
            logged_out: false,
            last_write: None,
            sent_seq: 0,
            sent_a: None,
            sent_a_at: i64::MIN / 2,
            sent_n: None,
            sent_lv: None,
            sent_aa: None,
            sent_pm: None,
            sent_rt: None,
            sent_ss: None,
            sent_pk: None,
            sent_ds: None,
            sent_quiet: None,
            sent_k: None,
            sent_th: None,
            sent_ro: None,
            voxel_board: false,
            sent_vw: None,
            sent_wx: None,
            town: None,
            clock_right: None,
            utc_offset_secs: 0,
            rejected: 0,
            appearance: Appearance::default(),
            sent_tf: None,
            sent_clock_on: None,
            last_event_ts: None,
            claude_rise_at: None,
            usage_marks: BTreeMap::new(),
            unattributed_activity: None,
            claude_found: true,
            missing_folders: Vec::new(),
            desktop_chime_due: false,
        }
    }

    /// The user's home folder: account names on the device (`an`) are
    /// written under it as `~/…`, as the app writes them.
    pub fn set_home(&mut self, home: PathBuf) {
        self.home = Some(home);
    }

    /// Current settings.
    pub fn settings(&self) -> &Settings {
        &self.settings
    }

    /// The OS's light/dark mode. With a theme that follows it (System,
    /// Solarized), a change goes out as a new `th` on the next write check.
    pub fn set_appearance(&mut self, appearance: Appearance) {
        self.appearance = appearance;
    }

    /// The palette the device gets as `th`, a following theme resolved.
    pub fn colors(&self) -> Palette {
        self.settings.colors(self.appearance)
    }

    /// The quiet hours the device counts down to (`qs`/`qe`), when display
    /// sleep goes by them.
    fn quiet_hours(&self) -> Option<QuietHours> {
        (self.settings.display_sleep == DisplaySleep::QuietHours).then_some(self.settings.quiet_hours)
    }

    /// Apply re-read settings (the config is re-read every few seconds).
    pub fn update_settings(&mut self, settings: Settings) {
        if settings == self.settings {
            return;
        }
        self.scheduler.cadence = Cadence::from_settings(settings.poll_interval, settings.poll_interval_explicit);
        // A newly added account has never been polled, so it is due at once.
        let accounts_changed =
            settings.config_dirs != self.settings.config_dirs || settings.codex_dirs != self.settings.codex_dirs;
        if accounts_changed {
            self.accounts.retain(|k, _| settings.config_dirs.contains(k) || settings.codex_dirs.contains(k));
            self.usage_marks.retain(|k, _| settings.config_dirs.contains(k));
        }
        self.settings = settings;
        // A removed account leaves the automatic choice now, not at the next
        // poll. The others' values haven't changed, so no rise is recorded.
        if accounts_changed {
            self.auto_active = self.pick_auto();
        }
        // A new choice on the Overview or in the tray, or the shown account removed,
        // shows at once with the numbers already read for that account. They
        // go out as a replay: they aren't a new reading.
        let shown = self.shown_choice();
        let auto = self.shows_auto_named();
        if shown != self.active {
            if let Some(a) = &shown {
                log::info!("active plan: {}", a.display());
            }
            self.shown_changed |= shown.is_some();
            self.active = shown;
        } else if auto != self.shown_auto {
            // The same account picked another way (`al`: the selector's
            // pick, then chosen) goes out like a device setting, so the
            // device names it.
            self.mode_changed |= shown.is_some();
        }
        self.shown_auto = auto;
    }

    /// Whether events.log exists.
    pub fn set_hooks_installed(&mut self, installed: bool) {
        self.hooks_installed = installed;
    }

    /// History from events.log at start-up (no `e` is emitted for it).
    pub fn seed_events(&mut self, events: &[HookEvent], now: i64) {
        self.activity.seed(events);
        for ev in events.iter().filter(|ev| ev.kind.sends_messages()) {
            self.claude_used(ev.ts, now);
        }
    }

    /// The town of Voxel World, as it was kept. From here on the engine
    /// counts; without one it doesn't, and sends none.
    pub fn set_town(&mut self, town: Town) {
        self.town = Some(town);
    }

    /// Voxel World was switched off: nobody counts any more.
    pub fn drop_town(&mut self) {
        self.town = None;
    }

    /// The town as it is now, to be kept.
    pub fn town(&self) -> Option<&Town> {
        self.town.as_ref()
    }

    /// This computer's date is right: the server has said so. Without that
    /// there is no telling how long ago anything was, and no town is counted.
    /// `None` until an account has answered.
    pub fn clock_right(&self) -> Option<bool> {
        self.clock_right
    }

    /// This computer's UTC offset, which can change (daylight saving, a
    /// journey): the town's days are local ones.
    pub fn set_utc_offset(&mut self, secs: i64) {
        self.utc_offset_secs = secs;
    }

    fn local_time(&self, now: i64) -> LocalTime {
        LocalTime { now, utc_offset_secs: self.utc_offset_secs }
    }

    fn claude_used(&mut self, ts: i64, now: i64) {
        let at = self.local_time(now);
        if let Some(town) = &mut self.town {
            town.used(ts, at);
        }
    }

    /// One live hook event.
    pub fn on_hook_event(&mut self, ev: &HookEvent, now: i64) {
        if ev.kind.sends_messages() {
            self.claude_used(ev.ts, now);
            match ev.account.as_ref().and_then(|a| self.settings.config_dirs.iter().find(|d| *d == a)) {
                Some(d) => self.accounts.entry(d.clone()).or_default().note_activity(ev.ts),
                None => self.unattributed_activity = self.unattributed_activity.max(Some(ev.ts)),
            }
        }
        match self.activity.ingest(ev) {
            Signal::Prompt { .. } => {
                self.scheduler.on_prompt(now);
                self.last_event_ts = Some(now);
            }
            Signal::Stop => {
                self.scheduler.on_stop(now);
                self.last_event_ts = Some(now);
            }
            Signal::Tool | Signal::Other => {}
        }
    }

    /// One tick's attention files.
    /// Alerts of a kind the user turned off (`alert_on`) are dropped here,
    /// so neither the device nor the tray sees them.
    pub fn on_attention(&mut self, alert: Option<Alert>, clears: &HashMap<String, SystemTime>) {
        let alert = alert.filter(|a| self.settings.alert_on.allows(a.kind));
        if self.attention.ingest(alert, clears) && self.settings.desktop_chime {
            self.desktop_chime_due = true;
        }
    }

    /// A new alert went up since the last call and `desktop_chime` is on:
    /// play the chime on this computer.
    pub fn take_desktop_chime(&mut self) -> bool {
        std::mem::take(&mut self.desktop_chime_due)
    }

    /// End an alert past its time to live (see [`AttentionState::expire`]).
    pub fn expire_attention(&mut self, now: SystemTime) -> bool {
        self.attention.expire(now)
    }

    /// The device says the user dismissed the alert there (or it timed out).
    pub fn on_device_dismissed(&mut self) {
        self.attention.dismissed();
    }

    /// The user, or a device with no data, asked for fresh numbers. Accounts
    /// that are backing off, or were polled in the last 2 minutes, still
    /// wait for that to pass.
    pub fn request_refresh(&mut self, now: i64) {
        self.scheduler.request(now);
    }

    /// The device says it has no data (REQ notify). It restarted, and the link
    /// can be back before anybody here saw it drop, so it gets everything
    /// again now, an alert that is up included, not with the next poll or
    /// heartbeat; and fresh numbers when they may be asked for.
    pub fn on_device_empty(&mut self, now: i64) {
        self.on_connected();
        self.attention.resend();
        self.request_refresh(now);
    }

    /// The device couldn't read the last write (`{"err":true}`): nothing in
    /// it arrived, so everything goes out again, the end of an alert too.
    /// Only [`MAX_REJECTED`] times in a row, so a write it can never read
    /// isn't repeated forever. Returns whether it goes out again.
    pub fn on_device_rejected(&mut self) -> bool {
        self.rejected = self.rejected.saturating_add(1);
        if self.rejected > MAX_REJECTED {
            return false;
        }
        self.on_connected();
        self.attention.resend();
        self.attention.clear_unsent = !self.attention.active();
        true
    }

    /// The device took a write.
    pub fn on_device_accepted(&mut self) {
        self.rejected = 0;
    }

    /// A (re)connection: resend everything the device needs. An alert stays
    /// as it was: the device may still show it.
    pub fn on_connected(&mut self) {
        self.sent_a = None;
        self.sent_n = None;
        self.sent_lv = None;
        self.sent_aa = None;
        self.sent_pm = None;
        self.sent_rt = None;
        self.sent_ss = None;
        self.sent_pk = None;
        self.sent_ds = None;
        self.sent_quiet = None;
        self.sent_k = None;
        self.sent_th = None;
        self.sent_ro = None;
        self.sent_vw = None;
        self.sent_wx = None;
        self.sent_tf = None;
        self.sent_clock_on = None;
        // A fresh poll still waiting for its write goes out as one.
        let resend = !self.fresh_poll;
        if self.active.is_some() || self.logged_out {
            self.fresh_poll = true;
        }
        // A resend is the numbers already read: as a poll only for the
        // account the device last had as one (the firmware keeps its rate
        // math across a reconnect), else as a replay. Before any poll write
        // there's nothing to compare with, as before.
        if resend && self.active.is_some() && self.polled_account.is_some() && self.active != self.polled_account {
            self.shown_changed = true;
        }
    }

    /// Whether the board just connected says it can draw Voxel World (`vw` in
    /// its INFO). Only such a board is sent the setting and its weather.
    pub fn set_voxel_board(&mut self, can: bool) {
        self.voxel_board = can;
    }

    /// Listed folders that don't exist (the daemon's `probe::cli_may_run`
    /// check). The probe would create one, so these accounts follow the
    /// idle source: its cadence, and its backoff.
    pub fn set_missing_folders(&mut self, dirs: Vec<PathBuf>) {
        self.missing_folders = dirs;
    }

    /// Whether a `claude` binary was found. Without one the probe can't run,
    /// so the idle source (the usage endpoint) answers on its slower cadence
    /// even while a window runs.
    pub fn set_claude_found(&mut self, found: bool) {
        self.claude_found = found;
    }

    /// The accounts whose usage endpoint is blocked at `now` by a 429, to
    /// save across restarts. Other misses back off in memory only.
    pub fn blocks(&self, now: i64) -> BTreeMap<PathBuf, SavedBlock> {
        self.accounts
            .iter()
            .filter(|(_, a)| a.backoff.throttled())
            .filter_map(|(d, a)| {
                let until = a.backoff.until().filter(|u| *u > now)?;
                Some((d.clone(), SavedBlock { strikes: a.backoff.strikes(), until }))
            })
            .collect()
    }

    /// Restore saved blocks (at start-up). Expired ones are dropped; the
    /// rest keep the endpoint and `claude -p /usage` away from that account
    /// until they pass, whatever asks.
    pub fn restore_blocks(&mut self, blocks: &BTreeMap<PathBuf, SavedBlock>, now: i64) {
        let restore: Vec<(&PathBuf, &SavedBlock)> =
            blocks.iter().filter(|(d, b)| b.until > now && self.is_account(d)).collect();
        for (d, b) in restore {
            let st = self.accounts.entry(d.clone()).or_default();
            st.backoff = crate::backoff::Backoff::restore(b.strikes, b.until);
            st.last_error.get_or_insert(UsageError::Throttled { retry_after_secs: None });
        }
    }

    /// A configured account, Claude or Codex.
    fn is_account(&self, dir: &PathBuf) -> bool {
        self.settings.config_dirs.contains(dir) || self.is_codex(dir)
    }

    /// A Codex account ([`crate::codex`]); the rest are Claude config dirs.
    fn is_codex(&self, dir: &PathBuf) -> bool {
        self.settings.codex_dirs.contains(dir)
    }

    fn provider(&self, dir: &PathBuf) -> Provider {
        if self.is_codex(dir) {
            Provider::Codex
        } else {
            Provider::Claude
        }
    }

    /// When a Codex account is next due ([`crate::codex::due_at`]).
    fn codex_due(&self, dir: &PathBuf) -> i64 {
        let st = self.accounts.get(dir);
        crate::codex::due_at(
            st.and_then(|a| a.last_attempt_at),
            self.active.as_ref().is_none_or(|a| a == dir),
            st.and_then(|a| a.last.as_ref())
                .and_then(|r| if r.no_session_limit() { r.week.as_ref() } else { r.session.as_ref() })
                .and_then(|w| w.resets_at)
                .map(|t| t.timestamp()),
            self.scheduler.requested_at(),
            st.and_then(|a| a.backoff.until()),
        )
    }

    /// Start a Codex poll: the Codex accounts due now, stamped as attempted.
    /// `None` when none is due. Hand the results to
    /// [`Engine::on_codex_results`]. It runs beside the Claude poll, so a
    /// slow Codex endpoint never holds up a Claude account.
    pub fn begin_codex_poll(&mut self, now: i64) -> Option<Vec<PathBuf>> {
        let due: Vec<PathBuf> = self.settings.codex_dirs.iter().filter(|d| self.codex_due(d) <= now).cloned().collect();
        if due.is_empty() {
            return None;
        }
        for d in &due {
            self.accounts.entry(d.clone()).or_default().last_attempt_at = Some(now);
        }
        self.codex_in_flight = due.clone();
        Some(due)
    }

    /// Results of one Codex poll. They join the Claude accounts' readings in
    /// the choice of the shown account; the Claude poll's own bookkeeping
    /// is left as it is.
    pub fn on_codex_results(&mut self, now: i64, results: Vec<(PathBuf, probe::Polled)>) {
        let polled = !results.is_empty();
        let in_flight = std::mem::take(&mut self.codex_in_flight);
        let dirs: Vec<PathBuf> = results.iter().map(|(d, _)| d.clone()).collect();
        let (ok_dirs, rekinded) = self.record_results(now, results, &in_flight);
        // A dead Codex sign-in is no data, not the last numbers kept: the
        // account leaves the choice until it reads again.
        let mut dropped_shown = false;
        for d in &dirs {
            let st = self.accounts.get_mut(d);
            if let Some(st) = st.filter(|a| a.last.is_some() && a.last_error.as_ref().is_some_and(codex_signed_out)) {
                st.last = None;
                st.last_ok_at = None;
                self.selector.forget(d);
                dropped_shown |= self.active.as_ref() == Some(d);
            }
        }
        let active_fresh = self.choose_active(now, &ok_dirs, &rekinded);
        self.logged_out = self.all_auth();
        // With nothing left to show, say so once.
        let gone = dropped_shown && self.active.is_none();
        self.codex_gone |= gone;
        // A Claude poll's results may still be waiting for their write.
        self.fresh_poll |= active_fresh || (self.logged_out && polled) || gone;
    }

    /// Where this account's next reading would come from at `now`.
    fn source(&self, dir: &PathBuf, now: i64) -> Source {
        let empty = AccountState::default();
        match probe::choose_source(self.accounts.get(dir).unwrap_or(&empty), self.unattributed_activity, now) {
            Source::Probe if !self.claude_found || self.missing_folders.contains(dir) => Source::Usage,
            s => s,
        }
    }

    fn clock(&self, dir: &PathBuf, now: i64) -> AccountClock {
        let st = self.accounts.get(dir);
        let source = self.source(dir, now);
        AccountClock {
            shown: self.active.as_ref().is_none_or(|a| a == dir),
            last_attempt: st.and_then(|a| a.last_attempt_at),
            last_failed: st.is_some_and(|a| a.last_error.is_some()),
            // The backoff is `/usage`'s (its endpoint's rate limit).
            blocked_until: st.and_then(|a| a.backoff.until()).filter(|_| source == Source::Usage),
            usage_only: source == Source::Usage,
            // With no 5-hour limit the week's reset is the one to catch.
            wake_at: st
                .and_then(|a| a.last.as_ref())
                .and_then(|r| if r.no_session_limit() { r.week.as_ref() } else { r.session.as_ref() })
                .and_then(|w| w.resets_at)
                .map(|t| t.timestamp()),
        }
    }

    fn account_due(&self, dir: &PathBuf, now: i64) -> (i64, PollReason) {
        self.scheduler.account_due(&self.clock(dir, now), &self.activity, self.hooks_installed, now)
    }

    fn refresh_at(&self, dir: &PathBuf, now: i64) -> Option<i64> {
        self.scheduler.earliest_poll(&self.clock(dir, now))
    }

    /// The earliest account's next poll: (unix seconds, reason).
    fn next_due(&self, now: i64) -> Option<(i64, PollReason)> {
        self.settings.config_dirs.iter().map(|d| self.account_due(d, now)).min_by_key(|(t, _)| *t)
    }

    /// `Some(reason)` when some account's `/usage` poll is due now.
    pub fn poll_due(&self, now: i64) -> Option<PollReason> {
        self.next_due(now).filter(|(t, _)| *t <= now).map(|(_, why)| why)
    }

    /// Start a poll: the accounts due now, stamped as attempted. `None` when
    /// nothing is due. Hand the results to [`Engine::on_poll_results`].
    pub fn begin_poll(&mut self, now: i64) -> Option<PollPlan> {
        let reason = self.poll_due(now)?;
        let accounts: Vec<PathBuf> =
            self.settings.config_dirs.iter().filter(|d| self.account_due(d, now).0 <= now).cloned().collect();
        let plans = accounts
            .iter()
            .map(|d| match self.source(d, now) {
                Source::Probe => ProbePlan::Probe {
                    usage_fallback: self.accounts.get(d).is_none_or(|a| a.backoff.remaining(now).is_none()),
                },
                Source::Usage => ProbePlan::Usage,
                Source::NotStarted(r) => ProbePlan::Known(r),
            })
            .collect();
        for d in &accounts {
            self.accounts.entry(d.clone()).or_default().last_attempt_at = Some(now);
        }
        self.in_flight = accounts.clone();
        Some(PollPlan { reason, accounts, plans })
    }

    /// Results of one poll (the accounts of a [`PollPlan`]).
    /// A plain `Result` counts as the idle source's.
    pub fn on_poll_results<R: Into<probe::Polled>>(&mut self, now: i64, results: Vec<(PathBuf, R)>) {
        let results: Vec<(PathBuf, probe::Polled)> = results.into_iter().map(|(d, r)| (d, r.into())).collect();
        let polled = !results.is_empty();
        let in_flight = self.in_flight.clone();
        let (ok_dirs, rekinded) = self.record_results(now, results, &in_flight);
        let active_fresh = self.choose_active(now, &ok_dirs, &rekinded);
        self.in_flight.clear();
        self.logged_out = self.all_auth();
        self.fresh_poll = active_fresh || (self.logged_out && polled);
    }

    /// Store each account's result. Returns the accounts that answered and
    /// those whose main meter now measures something else.
    fn record_results(
        &mut self,
        now: i64,
        results: Vec<(PathBuf, probe::Polled)>,
        in_flight: &[PathBuf],
    ) -> (Vec<PathBuf>, Vec<PathBuf>) {
        // An account removed while it was being polled stays removed.
        let s = &self.settings;
        let results: Vec<(PathBuf, probe::Polled)> =
            results.into_iter().filter(|(d, _)| s.config_dirs.contains(d) || s.codex_dirs.contains(d)).collect();
        let ok_dirs: Vec<PathBuf> = results.iter().filter(|(_, r)| r.result.is_ok()).map(|(d, _)| d.clone()).collect();
        // Accounts whose main meter now measures something else (session,
        // week or spend: verified for no 5-hour limit, or a first reading
        // that couldn't tell). The jump is neither a rise nor a reset.
        let mut rekinded: Vec<PathBuf> = Vec::new();
        // Claude accounts that were asked and answered, and whether any's
        // usage rose, for the town.
        let (mut answers, mut worked): (Vec<PathBuf>, bool) = (Vec::new(), false);
        // Of the idle sources only the endpoint tells the time. The probe
        // doesn't, but runs in a window the endpoint or `/usage` was asked
        // about, so what was last said holds.
        let mut clock_right = None;
        for (dir, r) in results {
            let st = self.accounts.entry(dir.clone()).or_default();
            // Results without a `begin_poll` (`--once`) count as attempted now.
            if !in_flight.contains(&dir) {
                st.last_attempt_at = Some(now);
            }
            let kind = st.last.as_ref().map(UsageReading::meter_kind);
            let (answered, probed) = (r.result.is_ok(), r.probe != probe::ProbeRun::NotRun);
            // Not a reading known without a call ([`ProbePlan::Known`]).
            if answered && (r.idle || probed) && self.settings.config_dirs.contains(&dir) {
                answers.push(dir.clone());
                if r.idle {
                    let right = r.result.as_ref().is_ok_and(|r| r.clock_right);
                    clock_right = Some(right || clock_right == Some(true));
                }
            }
            st.record_polled(now, r);
            let rekind = kind.is_some_and(|k| st.last.as_ref().is_some_and(|l| l.meter_kind() != k));
            if rekind {
                rekinded.push(dir.clone());
            }
            // A Claude account's usage that rose since its mark is Claude
            // at work. A first reading, and a meter that now measures
            // something else, only set the mark.
            match st.last.as_ref().filter(|l| l.provider == Provider::Claude).map(UsageReading::session_pct) {
                Some(pct) if answered && !rekind => {
                    let mark = self.usage_marks.entry(dir.clone()).or_insert(UsageMark { pct, probes: 0 });
                    if mark.rose(pct, probed) {
                        self.claude_rise_at = Some(now);
                        worked = true;
                    }
                }
                Some(pct) if answered => {
                    self.usage_marks.insert(dir.clone(), UsageMark { pct, probes: 0 });
                }
                // A miss: the probe's message may still have been sent.
                _ => {
                    if let Some(mark) = self.usage_marks.get_mut(&dir) {
                        mark.probes += u32::from(probed);
                    }
                }
            }
            if let (Some(left), Some(e)) = (st.backoff.remaining(now), &st.last_error) {
                log::info!("{}: {e}; not polling it for {left}s", dir.display());
            }
        }
        for d in &rekinded {
            self.selector.forget(d);
        }
        let at = self.local_time(now);
        let last = |d: &PathBuf| self.accounts.get(d).and_then(|a| a.last.as_ref());
        let answers: Vec<_> = answers.iter().filter_map(|d| Some((d.as_path(), last(d)?))).collect();
        self.clock_right = clock_right.or(self.clock_right);
        if let Some(town) = self.town.as_mut().filter(|_| self.clock_right == Some(true)) {
            if worked {
                town.rose(at);
            }
            town.readings(answers, at);
        }
        (ok_dirs, rekinded)
    }

    /// Every configured account's latest answer is a login problem, Codex
    /// accounts included (for them an expired or refused token is one too).
    fn all_auth(&self) -> bool {
        let error = |d: &PathBuf| self.accounts.get(d).and_then(|a| a.last_error.as_ref());
        !self.settings.config_dirs.is_empty()
            && self.settings.config_dirs.iter().all(|d| error(d).is_some_and(UsageError::is_auth))
            && self.settings.codex_dirs.iter().all(|d| error(d).is_some_and(codex_signed_out))
    }

    /// Pick the shown account after new results. Returns whether it has
    /// numbers read in this cycle (a real poll).
    fn choose_active(&mut self, now: i64, ok_dirs: &[PathBuf], rekinded: &[PathBuf]) -> bool {
        let prev_active = self.active.clone();
        // The selector runs with an account chosen too, so going back to
        // automatic picks up from the latest rise.
        self.auto_active = self.pick_auto();
        self.active = self.shown_choice();
        if self.active != prev_active && self.settings.config_dirs.len() > 1 {
            if let Some(a) = &self.active {
                log::info!("active plan: {}", a.display());
            }
        }
        // Only numbers read in this cycle for the shown account are a real
        // poll. When it missed (another account answered), its last values
        // must not enter the rate math, here or on the device: no `Poll`
        // write, so they would only ride along on a replay.
        let active_fresh = self.active.as_ref().is_some_and(|a| ok_dirs.contains(a));
        // A switch to numbers read earlier (the shown account dropped out,
        // or the chosen one can't be shown) still goes out at once, as a
        // replay. The same account picked another way (`al`: a chosen
        // account that can't be read hands over to the selector's pick)
        // goes out like a device setting: that account is stale by then,
        // so it waits for the next poll or alert.
        let auto = self.shows_auto_named();
        if self.active.is_some() && !active_fresh {
            if self.active != prev_active {
                self.shown_changed = true;
            } else if auto != self.shown_auto {
                self.mode_changed = true;
            }
        }
        self.shown_auto = auto;
        if self.active.is_some() {
            self.codex_gone = false;
        }
        if active_fresh {
            // Only Claude readings feed the tracker, so only theirs restart
            // it: a meter that now measures something else, or another
            // Claude account's numbers (a jump between accounts isn't usage).
            if let Some(a) = self.active.clone().filter(|a| !self.is_codex(a)) {
                if rekinded.contains(&a) || self.rate_account.as_ref() != Some(&a) {
                    self.rate = RateTracker::default();
                    self.rate_account = Some(a);
                }
            }
            // Codex numbers aren't Claude's: the mood follows Claude only,
            // as the device's rate math does.
            if let Some(r) = self.active_reading().filter(|r| r.provider == Provider::Claude) {
                let pct = r.session_pct();
                self.rate.sample(now, pct, false);
            }
        }
        active_fresh
    }

    /// The selector's pick over every account's latest reading. Accounts
    /// that missed (or weren't polled) keep their last values, which don't
    /// count as a rise, so a miss, a rate limit or a backoff never flips the
    /// shown account. Only an account with no reading at all is left out.
    /// A Codex account is picked once its own meter rises, never just for a
    /// higher % than a Claude account's (a trial: Claude comes first).
    fn pick_auto(&mut self) -> Option<PathBuf> {
        let sessions: Vec<(PathBuf, u32)> =
            self.accounts.iter().filter_map(|(k, a)| a.last.as_ref().map(|r| (k.clone(), r.session_pct()))).collect();
        let codex = &self.settings.codex_dirs;
        self.selector.choose_preferring(&sessions, |k| !codex.contains(k))
    }

    /// The account to show: the one chosen for the device
    /// ([`Settings::chosen_account`]) while it is readable, else the
    /// selector's pick, which is what the device would show with no choice
    /// (it can be the chosen account itself). Readable: it has a reading,
    /// and its last [`STALE_AFTER_MISSES`] polls didn't all miss (signed
    /// out, failing). A miss or two keeps it, as a miss never moves the
    /// automatic choice: each move between accounts is a jump in the
    /// device's rate math.
    fn shown_choice(&self) -> Option<PathBuf> {
        self.shows(self.settings.chosen_account())
    }

    /// What `choice` (a listed account, or `None` for the most recent one)
    /// would put on the device: the account while it's readable, else the
    /// selector's pick ([`Engine::shown_choice`]).
    fn shows(&self, choice: Option<&PathBuf>) -> Option<PathBuf> {
        choice.filter(|d| self.readable(d)).cloned().or_else(|| self.auto_active.clone())
    }

    /// Whether `choice` would show the most recent account: it is that
    /// choice (`None`), or a chosen account that can't be read.
    fn shows_auto(&self, choice: Option<&PathBuf>) -> bool {
        choice.is_none_or(|d| !self.readable(d))
    }

    /// `al` as the device gets it: whether the shown account is the latest
    /// active one, with two or more accounts (with one nothing is named, so
    /// a change there is nothing to send).
    fn shows_auto_named(&self) -> bool {
        self.settings.accounts().nth(1).is_some() && self.shows_auto(self.settings.chosen_account())
    }

    /// An account with a reading whose last [`STALE_AFTER_MISSES`] polls
    /// didn't all miss.
    fn readable(&self, d: &PathBuf) -> bool {
        self.accounts.get(d).is_some_and(|a| a.last.is_some() && a.misses < STALE_AFTER_MISSES)
    }

    /// The choice the board's "Next account" button saves: the next one after
    /// the current choice in the order the Overview's drop-down lists them,
    /// the most recent account (`None`) then each account in
    /// [`Settings::accounts`] order, round again. A choice the device would
    /// show just as it shows now (the same account, picked the same way:
    /// `al`) is passed over, and so is an account that can't be read, so
    /// every press shows a change. While the shown numbers are stale `al`
    /// doesn't count: a change of it alone waits for the next poll
    /// ([`Engine::next_write`]), so the press goes on to another account.
    /// `None` when none would.
    pub fn next_device_account(&self, now: i64) -> Option<Option<PathBuf>> {
        let accounts: Vec<&PathBuf> = self.settings.accounts().map(|(d, _)| d).collect();
        if accounts.len() < 2 {
            return None;
        }
        let choices: Vec<Option<&PathBuf>> = std::iter::once(None).chain(accounts.into_iter().map(Some)).collect();
        let current = self.settings.chosen_account();
        let start = choices.iter().position(|c| *c == current).unwrap_or(0);
        let stale = self.stale(now);
        let looks = |c: Option<&PathBuf>| (self.shows(c), !stale && self.shows_auto(c));
        let shown = looks(current);
        (1..choices.len())
            .map(|i| choices[(start + i) % choices.len()])
            .find(|&c| c.is_none_or(|d| self.readable(d)) && looks(c) != shown)
            .map(|c| c.cloned())
    }

    fn active_state(&self) -> Option<&AccountState> {
        self.active.as_ref().and_then(|a| self.accounts.get(a))
    }

    fn active_reading(&self) -> Option<&UsageReading> {
        self.active_state().and_then(|a| a.last.as_ref())
    }

    /// The shown account has missed three polls in a row.
    pub fn stale(&self, now: i64) -> bool {
        self.active_state().is_some_and(|a| a.is_stale(now))
    }

    /// The next write, if one is due. Call [`Engine::mark_written`] after a
    /// successful write; on failure just call this again next tick.
    pub fn next_write(&mut self, now: i64, host: HostClock) -> Option<Write> {
        self.activity.prune(now);
        let level = self.activity.level(now);
        let sessions = self.activity.sessions_active(now);
        let hooks = self.activity.hooks_seen;
        let event_fresh = self.last_event_ts.is_some_and(|t| now - t < EVENT_FRESH_SECS);

        let new_event = event_fresh && self.activity.seq != self.sent_seq;
        let a_changed = hooks && self.sent_a != Some(level) && now - self.sent_a_at >= ACTIVITY_MIN_INTERVAL;
        let n_changed = hooks && self.sent_n != Some(sessions);
        // A changed device setting goes out right away, like an event.
        let aa = self.settings.attention_anim.seconds();
        let pm = u8::from(self.settings.pace_marker);
        let rt = self.settings.reset_time.code();
        let ss = self.settings.screensaver.minutes();
        let pk = u8::from(self.settings.tap_face);
        let ds = self.settings.display_sleep.code();
        let quiet = self.quiet_hours();
        let k = self.settings.buttons.map(ButtonAction::code);
        let th = self.colors();
        // Only a chosen orientation goes out: without one the board keeps its
        // own (a CYD left in landscape stays there).
        let ro = self.settings.rotation.map(Rotation::code);
        let vw = self.voxel_board.then_some(u8::from(self.settings.voxel_world));
        let wx = self.voxel_board.then_some(self.settings.voxel_weather.code());
        // It grows by the day: the regular writes are soon enough for it.
        let town = self.town.as_ref().filter(|_| self.voxel_board).map(Town::shown);
        let clock = clock_fields(self.settings.clock, utc(now), host.utc_offset_secs, host.prefers_12h);
        // With the title clock off, the reset lines still need the time to
        // say when a reset falls, and Voxel World for its sun, moon and
        // weather: `lt`, in this computer's hour format. A board that can
        // draw it gets the time while it is off too: the write that switches
        // it off still finds it on the glass, and without the time its moon
        // would turn full and its snow melt while Clawd is on his way out.
        let reset_times = self.settings.reset_time != ResetTime::Countdown;
        let reset_fields = (clock.is_none() && (reset_times || self.voxel_board))
            .then(|| clock_fields(ClockMode::Auto, utc(now), host.utc_offset_secs, host.prefers_12h))
            .flatten();
        let tf = clock.as_ref().or(reset_fields.as_ref()).map_or(0, |cf| cf.hour_format);
        let prefs_changed = self.sent_lv != Some(self.settings.liveliness)
            || self.sent_aa != Some(aa)
            || self.sent_pm != Some(pm)
            || self.sent_rt != Some(rt)
            || self.sent_ss != Some(ss)
            || self.sent_pk != Some(pk)
            || self.sent_ds != Some(ds)
            || self.sent_quiet != quiet
            || self.sent_k != Some(k)
            || self.sent_th != Some(th)
            || (ro.is_some() && self.sent_ro != ro)
            || (vw.is_some() && self.sent_vw != vw)
            || (wx.is_some() && self.sent_wx != wx)
            || self.sent_tf != Some(tf)
            || self.sent_clock_on != Some(clock.is_some());

        let (mut payload, kind) = if self.logged_out || (self.codex_gone && self.active.is_none()) {
            if !(self.fresh_poll || self.attention.pending()) {
                return None;
            }
            (Payload::no_data(), WriteKind::NoData)
        } else {
            // Nothing to show until the first good poll.
            let reading = self.active_reading()?.clone();
            let stale = self.stale(now);
            // Right after a switch the device gets the shown account's
            // numbers as a replay first, even fresh ones (a poll still
            // waiting from before the switch, or a reconnect's resend): the
            // jump from another account's numbers isn't usage.
            let kind = if self.fresh_poll && !self.shown_changed {
                WriteKind::Poll
            } else if self.attention.pending() {
                WriteKind::Attention
            } else if (new_event || a_changed || n_changed || prefs_changed || self.mode_changed) && !stale
                || (prefs_changed && self.voxel_board)
                || self.shown_changed
            {
                // Any ok payload refreshes the DATA_FRESH_MS of a device that
                // doesn't know `sl`, so while the numbers are stale only
                // alerts and polls go out to it and it can show its stale
                // state. Every firmware that can draw Voxel World knows it,
                // and gets a changed setting at once. A switch goes out
                // even then, once, so the device shows the account the app
                // does; it goes stale on its own when nothing follows. A
                // change of `al` alone doesn't: the same account's numbers
                // are on the device already.
                WriteKind::Event
            } else if !stale && heartbeat_due(self.last_write, self.settings.heartbeat_interval, now) {
                WriteKind::Heartbeat
            } else {
                return None;
            };
            let mut p = Payload::from_reading(&reading, utc(now));
            // Which account, with two or more: the device names it when it
            // changes (and now and then), "Auto:" for the most recent one,
            // and starts its rate math over on another account's numbers.
            if self.settings.accounts().nth(1).is_some() {
                p.an = self.active.as_ref().map(|a| crate::payload::account_name(a, self.home.as_deref()));
                p.al = p.an.as_ref().and(self.shows_auto_named().then_some(1));
            }
            if self.settings.reset_chime {
                p.c = Some(1);
            }
            if let Some(cf) = clock {
                p.t = Some(cf.local_epoch);
                p.tf = Some(cf.hour_format);
            } else if let Some(cf) = reset_fields {
                p.lt = Some(cf.local_epoch);
                p.tf = Some(cf.hour_format);
            }
            if !reset_times {
                (p.so, p.wo) = (None, None);
            }
            if kind != WriteKind::Poll {
                p.rp = Some(1);
            }
            // Old numbers never pass for live ones, whatever they came along
            // with: a setting, an alert, a reconnection.
            p.sl = stale.then_some(1);
            p.lv = Some(self.settings.liveliness);
            p.aa = Some(aa);
            p.pm = Some(pm);
            p.rt = Some(rt);
            p.ss = Some(ss);
            p.pk = Some(pk);
            p.ds = Some(ds);
            if let Some(quiet) = quiet {
                let (begins_in, ends_in) = quiet_countdown(quiet, utc(now), host.utc_offset_secs);
                (p.qs, p.qe) = (Some(begins_in), Some(ends_in));
            }
            [p.k1, p.k2, p.k3] = k.map(Some);
            p.th = Some(th);
            p.ro = ro;
            p.vw = vw;
            p.wx = wx;
            (p.tn, p.wn) = town.unzip();
            // The Fable overlay's colour goes with Claude's numbers only; the
            // device keeps the last one, and the Codex screen draws no strip.
            if p.pv.is_none() {
                p.fc = Some(th.fable());
            }
            (p, kind)
        };

        let att = self.attention.fields(self.settings.alert_chime);
        if att.beep {
            payload.b = Some(1);
        }
        payload.m = att.message;
        if att.clear {
            payload.x = Some(1);
        }
        if hooks {
            payload.a = Some(level);
            payload.n = Some(sessions);
            if event_fresh {
                if let Some(code) = self.activity.latest {
                    payload.e = Some(code.as_str().to_owned());
                    payload.es = Some(self.activity.seq);
                }
            }
        }
        Some(Write { payload, kind })
    }

    /// The write from [`Engine::next_write`] reached the device.
    pub fn mark_written(&mut self, now: i64, w: &Write) {
        self.last_write = Some(now);
        self.fresh_poll = false;
        if w.payload.b.is_some() || w.payload.m.is_some() || w.payload.x.is_some() || self.attention.pending() {
            self.attention.mark_sent();
        }
        if let Some(es) = w.payload.es {
            self.sent_seq = es;
        }
        if let Some(a) = w.payload.a {
            if self.sent_a != Some(a) {
                self.sent_a_at = now;
            }
            self.sent_a = Some(a);
        }
        if let Some(n) = w.payload.n {
            self.sent_n = Some(n);
        }
        if let Some(lv) = w.payload.lv {
            self.sent_lv = Some(lv);
        }
        if let Some(aa) = w.payload.aa {
            self.sent_aa = Some(aa);
        }
        if let Some(pm) = w.payload.pm {
            self.sent_pm = Some(pm);
        }
        if let Some(rt) = w.payload.rt {
            self.sent_rt = Some(rt);
        }
        if let Some(ss) = w.payload.ss {
            self.sent_ss = Some(ss);
        }
        if let Some(pk) = w.payload.pk {
            self.sent_pk = Some(pk);
        }
        if let Some(ds) = w.payload.ds {
            self.sent_ds = Some(ds);
            // `qs`/`qe` count down to the quiet hours without naming them, so
            // which ones went out is read from the settings they came from.
            self.sent_quiet = w.payload.qs.and(self.quiet_hours());
        }
        if let (Some(k1), Some(k2), Some(k3)) = (w.payload.k1, w.payload.k2, w.payload.k3) {
            self.sent_k = Some([k1, k2, k3]);
        }
        if let Some(th) = w.payload.th {
            self.sent_th = Some(th);
        }
        if let Some(ro) = w.payload.ro {
            self.sent_ro = Some(ro);
        }
        if let Some(vw) = w.payload.vw {
            self.sent_vw = Some(vw);
        }
        if let Some(wx) = w.payload.wx {
            self.sent_wx = Some(wx);
        }
        // Every data payload carries the clock (no `tf` means it's off).
        if w.kind != WriteKind::NoData {
            self.sent_tf = Some(w.payload.tf.unwrap_or(0));
            self.sent_clock_on = Some(w.payload.t.is_some());
        }
        // The switch reached the device: the shown account's numbers, or
        // "no data", after which it shows no account's. Every data write
        // carries `al`.
        self.shown_changed = false;
        self.mode_changed = false;
        if w.kind == WriteKind::Poll {
            self.polled_account = self.active.clone();
        }
    }

    /// Snapshot for the UI.
    pub fn status(&self, now: i64) -> EngineStatus {
        let st = self.active_state();
        EngineStatus {
            active_account: self.active.clone(),
            reading: st.and_then(|a| a.last.clone()),
            age_secs: st.and_then(|a| a.age(now)),
            stale: self.stale(now),
            logged_out: self.logged_out,
            errors: self
                .accounts
                .iter()
                .filter_map(|(k, a)| {
                    // A 429's pause comes from the backoff, as the Overview's
                    // does: a probe's answer clears the error, not the pause.
                    let paused = a.backoff.until().filter(|u| a.backoff.throttled() && *u > now);
                    let provider = self.provider(k);
                    let (message, retrying) = match (paused, &a.last_error) {
                        (Some(until), _) => {
                            (crate::usage::paused_message_by(provider, until, crate::platform::utc_offset_secs()), true)
                        }
                        (None, Some(e)) => (e.user_message_for(provider, a.backoff.remaining(now)), e.is_transient()),
                        (None, None) => return None,
                    };
                    Some(AccountError { dir: k.clone(), message, retrying })
                })
                .collect(),
            attention: self.attention.active(),
            activity: self.activity.level(now),
            sessions: self.activity.sessions_active(now),
            hooks: self.activity.hooks_seen,
            mood: st.and_then(|a| a.last.as_ref()).map(|_| self.rate.mood(self.activity.level(now))),
            claude_work_at: if self.activity.working(now) {
                Some(now)
            } else {
                self.activity.last_prompt_ts.max(self.activity.last_tool_ts).max(self.claude_rise_at)
            },
            next_poll_at: self
                .next_due(now)
                .map(|(t, _)| t)
                .into_iter()
                .chain(self.settings.codex_dirs.iter().map(|d| self.codex_due(d).max(now)))
                .min(),
            refresh_at: self.active.as_ref().and_then(|a| {
                if self.is_codex(a) {
                    let st = self.accounts.get(a)?;
                    let gap = st.last_attempt_at.map(|t| t + crate::codex::MIN_GAP_SECS);
                    gap.max(st.backoff.until())
                } else {
                    self.refresh_at(a, now)
                }
            }),
            // The shown account, or the first one while nothing is shown yet.
            paused_until: self
                .active
                .as_ref()
                .or(self.settings.config_dirs.first())
                .and_then(|d| self.accounts.get(d))
                .filter(|a| a.backoff.throttled())
                .and_then(|a| a.backoff.until())
                .filter(|u| *u > now),
            polling: self
                .active
                .as_ref()
                .is_some_and(|a| self.in_flight.contains(a) || self.codex_in_flight.contains(a)),
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::attention::AlertKind;
    use crate::config::{ConfigFile, Settings};
    use crate::events::HookKind;
    use crate::paths::Paths;
    use crate::usage::Window;
    use std::path::Path;
    use std::time::Duration;

    const T0: i64 = 1_760_000_000;

    fn settings(text: &str) -> Settings {
        Settings::from_config(&ConfigFile::parse(text), &Paths::under(Path::new("/h")), None)
    }

    fn reading(s: u32) -> UsageReading {
        UsageReading {
            session: Some(Window { pct: s, resets_at: Some(utc(T0 + 3600)) }),
            week: Some(Window { pct: 10, resets_at: Some(utc(T0 + 86_400)) }),
            // As `AccountState::record` labels a reading with a session
            // window, so recorded readings compare equal.
            session_limit: crate::usage::SessionLimit::Applies,
            ..Default::default()
        }
    }

    fn ev(ts: i64, kind: &str) -> HookEvent {
        HookEvent { ts, kind: HookKind::parse(kind), session: "s1".into(), account: None }
    }

    fn write(e: &mut Engine, now: i64) -> Option<Write> {
        let w = e.next_write(now, HostClock::default())?;
        e.mark_written(now, &w);
        Some(w)
    }

    #[test]
    fn nothing_before_first_poll_then_poll_write() {
        let mut e = Engine::new(settings(""));
        assert_eq!(e.poll_due(T0), Some(PollReason::Startup));
        assert!(write(&mut e, T0).is_none());
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        let w = write(&mut e, T0).unwrap();
        assert_eq!(w.kind, WriteKind::Poll);
        assert_eq!(
            w.payload.to_json(),
            r#"{"s":15,"sr":60,"w":10,"wr":1440,"st":"allowed","acct":"pro","ok":true,"lv":3,"aa":120,"pm":0,"rt":0,"ss":10,"pk":1,"ds":0,"k1":1,"k2":2,"k3":6,"th":"0000001f1f1efaf9f5b0aea5d97757788c5dd97757c0392b2a2a28d97757141413","fc":"9775c7"}"#
        );
        assert!(write(&mut e, T0 + 1).is_none());
    }

    // No 5-hour limit: "week" on the wire with the session left "not
    // started" for older firmware, and the weekly reset wakes the account.
    #[test]
    fn no_session_limit_payload_and_weekly_wake() {
        let mut e = Engine::new(settings(""));
        let dir = PathBuf::from("/h/.claude");
        let ultra = UsageReading {
            week: Some(Window { pct: 48, resets_at: Some(utc(T0 + 86_400)) }),
            session_limit: crate::usage::SessionLimit::Absent,
            ..Default::default()
        };
        e.on_poll_results(T0, vec![(dir.clone(), Ok(ultra))]);
        assert_eq!(e.clock(&dir, T0 + 60).wake_at, Some(T0 + 86_400));
        assert_eq!(e.source(&dir, T0 + 60), Source::Usage);
        let w = write(&mut e, T0).unwrap();
        assert_eq!(
            w.payload.to_json(),
            r#"{"s":0,"sr":-1,"w":48,"wr":1440,"st":"allowed","acct":"week","ok":true,"lv":3,"aa":120,"pm":0,"rt":0,"ss":10,"pk":1,"ds":0,"k1":1,"k2":2,"k3":6,"th":"0000001f1f1efaf9f5b0aea5d97757788c5dd97757c0392b2a2a28d97757141413","fc":"9775c7"}"#
        );
        // An account with the limit still wakes at its session reset.
        e.on_poll_results(T0 + 200, vec![(dir.clone(), Ok(reading(5)))]);
        assert_eq!(e.clock(&dir, T0 + 260).wake_at, Some(T0 + 3600));
    }

    // Heartbeat replays (bash parity + rp marker), and none once stale.
    #[test]
    fn heartbeat_replays_with_aged_countdowns() {
        let mut e = Engine::new(settings("reset_chime = on\n"));
        let dir = PathBuf::from("/h/.claude");
        e.on_poll_results(T0, vec![(dir.clone(), Ok(reading(15)))]);
        write(&mut e, T0).unwrap();
        assert!(write(&mut e, T0 + 59).is_none());
        let hb = write(&mut e, T0 + 300).unwrap();
        assert_eq!(hb.kind, WriteKind::Heartbeat);
        assert_eq!(
            hb.payload.to_json(),
            r#"{"s":15,"sr":55,"w":10,"wr":1435,"st":"allowed","acct":"pro","c":1,"ok":true,"rp":1,"lv":3,"aa":120,"pm":0,"rt":0,"ss":10,"pk":1,"ds":0,"k1":1,"k2":2,"k3":6,"th":"0000001f1f1efaf9f5b0aea5d97757788c5dd97757c0392b2a2a28d97757141413","fc":"9775c7"}"#
        );
        // Three misses: stale, heartbeats stop so the device's freshness lapses.
        for i in 1..=3 {
            e.on_poll_results(T0 + 300 + i, vec![(dir.clone(), Err(UsageError::Timeout))]);
        }
        assert!(e.stale(T0 + 304));
        assert!(write(&mut e, T0 + 1000).is_none());
        assert_eq!(e.status(T0 + 1000).reading, Some(reading(15)), "last values kept");
    }

    #[test]
    fn multi_account_selection_and_glitch_keeps_choice() {
        let mut e = Engine::new(settings("config_dirs = ~/.claude, ~/.claude-work\n"));
        let a = PathBuf::from("/h/.claude");
        let b = PathBuf::from("/h/.claude-work");
        assert_eq!(e.begin_poll(T0).unwrap().accounts, vec![a.clone(), b.clone()]);
        e.on_poll_results(T0, vec![(a.clone(), Ok(reading(10))), (b.clone(), Ok(reading(30)))]);
        assert_eq!(e.status(T0).active_account, Some(b.clone()));
        e.on_poll_results(T0 + 60, vec![(a.clone(), Ok(reading(20))), (b.clone(), Ok(reading(30)))]);
        assert_eq!(e.status(T0).active_account, Some(a.clone()));
        // A misses: still shown with its last values.
        e.on_poll_results(T0 + 120, vec![(a.clone(), Err(UsageError::Timeout)), (b.clone(), Ok(reading(30)))]);
        assert_eq!(e.status(T0).active_account, Some(a.clone()));
        assert_eq!(e.status(T0).reading.unwrap().session_pct(), 20);
        // B tokenless/logged out doesn't matter while A works.
        e.on_poll_results(T0 + 180, vec![(a.clone(), Ok(reading(20))), (b, Err(UsageError::NotLoggedIn("x".into())))]);
        assert!(!e.status(T0 + 180).logged_out);
    }

    // An account whose main meter changes kind (verified for no 5-hour
    // limit, or a first reading that couldn't tell): its jump from the
    // session's 0 % to the week's 48 % is not a rise, so the shown account
    // stays, and the rate math starts over rather than read it as heavy use.
    #[test]
    fn a_change_of_meter_kind_is_not_a_rise() {
        use crate::usage::SessionLimit;
        let week = |pct| UsageReading { week: Some(Window { pct, resets_at: None }), ..Default::default() };
        let ultra = |pct| UsageReading { session_limit: SessionLimit::Absent, ..week(pct) };
        let mut e = Engine::new(settings("config_dirs = ~/.claude, ~/.claude-work\n"));
        let a = PathBuf::from("/h/.claude");
        let b = PathBuf::from("/h/.claude-work");
        e.on_poll_results(T0, vec![(a.clone(), Ok(reading(10))), (b.clone(), Ok(week(48)))]);
        e.on_poll_results(T0 + 60, vec![(a.clone(), Ok(reading(12))), (b.clone(), Ok(week(48)))]);
        assert_eq!(e.status(T0 + 60).active_account, Some(a.clone()));
        e.on_poll_results(T0 + 120, vec![(a.clone(), Ok(reading(12))), (b.clone(), Ok(ultra(48)))]);
        assert_eq!(e.status(T0 + 120).active_account, Some(a.clone()), "B's 0 → 48 isn't activity");
        e.on_poll_results(T0 + 180, vec![(a.clone(), Ok(reading(12))), (b.clone(), Ok(ultra(49)))]);
        assert_eq!(e.status(T0 + 180).active_account, Some(b), "B's week moving is");
        // One account: the change doesn't read as 48 points in ten minutes.
        let mut e = Engine::new(settings(""));
        e.on_poll_results(T0, vec![(a.clone(), Ok(week(48)))]);
        e.on_poll_results(T0 + 600, vec![(a, Ok(ultra(48)))]);
        assert_eq!(e.status(T0 + 600).mood, Some(Mood::Idle));
    }

    // A miss on the shown account is never a poll, even when another
    // account answered: its old values must not reach the rate math.
    #[test]
    fn miss_on_shown_account_is_not_a_poll() {
        let mut e = Engine::new(settings("config_dirs = ~/.claude, ~/.claude-work\n"));
        let a = PathBuf::from("/h/.claude");
        let b = PathBuf::from("/h/.claude-work");
        e.on_poll_results(T0, vec![(a.clone(), Ok(reading(20))), (b.clone(), Ok(reading(5)))]);
        assert_eq!(write(&mut e, T0).unwrap().kind, WriteKind::Poll);
        e.on_poll_results(T0 + 30, vec![(a.clone(), Err(UsageError::Timeout)), (b, Ok(reading(5)))]);
        assert_eq!(e.status(T0 + 30).active_account, Some(a));
        assert!(write(&mut e, T0 + 30).is_none(), "no poll write for the shown account's old values");
        // The keep-alive still carries them, marked as a replay.
        assert_eq!(write(&mut e, T0 + 60).unwrap().payload.rp, Some(1));
    }

    // Stale: hook events stop refreshing the device, so its freshness lapses.
    #[test]
    fn stale_suppresses_event_writes() {
        let mut e = Engine::new(settings(""));
        let dir = PathBuf::from("/h/.claude");
        e.on_poll_results(T0, vec![(dir.clone(), Ok(reading(15)))]);
        write(&mut e, T0).unwrap();
        for i in 1..=3 {
            e.on_poll_results(T0 + i, vec![(dir.clone(), Err(UsageError::Timeout))]);
        }
        e.on_hook_event(&ev(T0 + 10, "UserPromptSubmit"), T0 + 10);
        assert!(write(&mut e, T0 + 10).is_none());
    }

    // A setting still reaches a board that knows `sl`, once, and the numbers
    // that come along are marked as old: so are an alert's and a resend's.
    #[test]
    fn a_setting_goes_out_while_stale_with_the_numbers_marked_old() {
        let mut e = Engine::new(settings(""));
        e.set_voxel_board(true);
        let dir = PathBuf::from("/h/.claude");
        e.on_poll_results(T0, vec![(dir.clone(), Ok(reading(15)))]);
        assert_eq!(write(&mut e, T0).unwrap().payload.sl, None);
        for i in 1..=3 {
            e.on_poll_results(T0 + i, vec![(dir.clone(), Err(UsageError::Timeout))]);
        }
        assert!(write(&mut e, T0 + 100).is_none(), "nothing new: no heartbeat");
        e.update_settings(settings("voxel_world = true\n"));
        let w = write(&mut e, T0 + 101).expect("the switch, not with the next good poll");
        assert_eq!((w.payload.vw, w.payload.rp, w.payload.sl), (Some(1), Some(1), Some(1)));
        e.update_settings(settings("voxel_world = true\nvoxel_weather = snow\n"));
        let w = write(&mut e, T0 + 102).expect("the weather too");
        assert_eq!((w.payload.wx, w.payload.sl), (Some(2), Some(1)));
        assert!(write(&mut e, T0 + 200).is_none(), "once");

        let alert =
            Alert { message: "m".into(), session: "s".into(), kind: AlertKind::Permission, at: SystemTime::now() };
        e.on_attention(Some(alert), &HashMap::new());
        assert_eq!(write(&mut e, T0 + 201).unwrap().payload.sl, Some(1));
        e.on_connected();
        assert_eq!(write(&mut e, T0 + 202).unwrap().payload.sl, Some(1));

        e.on_poll_results(T0 + 300, vec![(dir, Ok(reading(16)))]);
        let w = write(&mut e, T0 + 300).unwrap();
        assert_eq!((w.payload.s, w.payload.sl), (Some(16), None));
    }

    #[test]
    fn all_logged_out_sends_no_data() {
        let mut e = Engine::new(settings(""));
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Err(UsageError::NotLoggedIn("x".into())))]);
        let w = write(&mut e, T0).unwrap();
        assert_eq!((w.kind, w.payload.to_json().as_str()), (WriteKind::NoData, r#"{"ok":false}"#));
        assert!(write(&mut e, T0 + 100).is_none());
    }

    // Ported from test_windows_reconnect.py::test_transient_poll_failure_does_not_set_error
    // and test_freeride.py: only a login problem on every account is "no
    // data"; a glitch (timeout, bad output, CLI missing) stays silent.
    #[test]
    fn transient_failures_are_not_no_data() {
        let mut e = Engine::new(settings("config_dirs = ~/.claude, ~/.claude-work\n"));
        let (a, b) = (PathBuf::from("/h/.claude"), PathBuf::from("/h/.claude-work"));
        e.on_poll_results(
            T0,
            vec![(a.clone(), Err(UsageError::Timeout)), (b.clone(), Err(UsageError::Spawn("x".into())))],
        );
        assert!(!e.status(T0).logged_out);
        assert!(write(&mut e, T0).is_none());
        // One logged out, one glitching: still not "no data".
        e.on_poll_results(
            T0 + 30,
            vec![(a.clone(), Err(UsageError::NotLoggedIn("x".into()))), (b.clone(), Err(UsageError::Timeout))],
        );
        assert!(write(&mut e, T0 + 30).is_none());
        // Both need a login: no data, once.
        e.on_poll_results(
            T0 + 60,
            vec![(a, Err(UsageError::NotSubscription)), (b, Err(UsageError::NotLoggedIn("x".into())))],
        );
        assert_eq!(write(&mut e, T0 + 60).unwrap().kind, WriteKind::NoData);
    }

    // A spend-capped account drives the device's enterprise layout and the
    // multi-account choice by its spend %.
    #[test]
    fn spend_only_account() {
        use crate::usage::Spend;
        let mut e = Engine::new(settings(""));
        let r = UsageReading {
            spend: Some(Spend { pct: 41, resets_at: Some(utc(T0 + 86_400)), period: None }),
            ..Default::default()
        };
        assert_eq!(r.session_pct(), 41);
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(r))]);
        let w = write(&mut e, T0).unwrap();
        assert_eq!((w.payload.acct.as_deref(), w.payload.s, w.payload.pd), (Some("ent"), Some(41), Some(30)));
    }

    #[test]
    fn attention_rides_a_replay() {
        let mut e = Engine::new(settings("alert_chime = on\n"));
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        write(&mut e, T0).unwrap();
        let alert = Alert {
            message: "Claude needs you".into(),
            session: "abc".into(),
            kind: AlertKind::Permission,
            at: SystemTime::now(),
        };
        e.on_attention(Some(alert.clone()), &HashMap::new());
        let w = write(&mut e, T0 + 2).unwrap();
        assert_eq!(w.kind, WriteKind::Attention);
        assert_eq!((w.payload.b, w.payload.m.as_deref(), w.payload.rp), (Some(1), Some("Permission needed!"), Some(1)));
        assert!(write(&mut e, T0 + 3).is_none());
        let clears: HashMap<_, _> = [("abc".to_owned(), alert.at + Duration::from_secs(1))].into();
        e.on_attention(None, &clears);
        let w = write(&mut e, T0 + 4).unwrap();
        assert_eq!((w.payload.x, w.payload.m.clone()), (Some(1), None));
    }

    #[test]
    fn stuck_alerts_end_by_expiry_or_device_dismissal() {
        let mut e = Engine::new(settings(""));
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        write(&mut e, T0).unwrap();
        let at = SystemTime::now();
        let alert = |s: &str| Alert { message: "m".into(), session: s.into(), kind: AlertKind::Permission, at };

        // A session killed before its clear: expires with an x=1.
        e.on_attention(Some(alert("gone")), &HashMap::new());
        write(&mut e, T0 + 2).unwrap();
        assert!(!e.expire_attention(at + Duration::from_secs(60)));
        assert!(e.expire_attention(at + crate::attention::ALERT_TTL));
        assert!(!e.status(T0).attention);
        assert_eq!(write(&mut e, T0 + 3).unwrap().payload.x, Some(1));

        // Tapped away on the device: gone here too, nothing sent back.
        e.on_attention(Some(alert(crate::attention::TEST_SESSION)), &HashMap::new());
        write(&mut e, T0 + 4).unwrap();
        e.on_device_dismissed();
        assert!(!e.status(T0).attention);
        assert!(write(&mut e, T0 + 5).is_none());
    }

    #[test]
    fn the_desktop_chime_follows_new_alerts() {
        let at = SystemTime::now();
        let alert = |s: &str, kind| Alert { message: "m".into(), session: s.into(), kind, at };
        let mut e = Engine::new(settings(""));
        e.on_attention(Some(alert("a", AlertKind::Permission)), &HashMap::new());
        assert!(!e.take_desktop_chime(), "off by default");
        let mut e = Engine::new(settings("desktop_chime = on\n"));
        e.on_attention(Some(alert("a", AlertKind::Permission)), &HashMap::new());
        assert!(e.take_desktop_chime());
        assert!(!e.take_desktop_chime(), "once per alert");
        // The same session again (AskUserQuestion notifies twice): no repeat.
        e.on_attention(Some(alert("a", AlertKind::Question)), &HashMap::new());
        assert!(!e.take_desktop_chime());
        // A kind that's turned off never chimes.
        e.on_attention(Some(alert("b", AlertKind::Idle)), &HashMap::new());
        assert!(!e.take_desktop_chime());
        // Cleared in the same tick it arrived: nothing to announce.
        let clears: HashMap<_, _> = [("c".to_owned(), at + Duration::from_secs(1))].into();
        e.on_attention(Some(alert("c", AlertKind::Permission)), &clears);
        assert!(!e.take_desktop_chime());
        // The test alert chimes, so the setting can be tried.
        e.on_attention(Some(alert(crate::attention::TEST_SESSION, AlertKind::Permission)), &HashMap::new());
        assert!(e.take_desktop_chime());
    }

    #[test]
    fn disabled_alert_kinds_never_alert() {
        let mut e = Engine::new(settings("alert_chime = on\n"));
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        write(&mut e, T0).unwrap();
        let idle =
            Alert { message: "waiting".into(), session: "s".into(), kind: AlertKind::Idle, at: SystemTime::now() };
        e.on_attention(Some(idle.clone()), &HashMap::new());
        assert!(!e.status(T0).attention, "idle is off by default");
        assert!(write(&mut e, T0 + 2).is_none());
        e.update_settings(settings("alert_chime = on\nalert_on = idle\n"));
        e.on_attention(Some(idle), &HashMap::new());
        assert!(e.status(T0).attention);
    }

    #[test]
    fn hook_events_reach_the_device() {
        let mut e = Engine::new(settings(""));
        e.set_hooks_installed(true);
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        let w = write(&mut e, T0).unwrap();
        assert_eq!(w.payload.a, None, "no hooks seen yet");

        e.on_hook_event(&ev(T0 + 10, "UserPromptSubmit"), T0 + 10);
        // The prompt's poll waits out the 2-minute gap since the last one.
        assert_eq!(e.poll_due(T0 + 10), None);
        assert_eq!(e.poll_due(T0 + 120), Some(PollReason::Prompt));
        let w = write(&mut e, T0 + 10).unwrap();
        assert_eq!(w.kind, WriteKind::Event, "the event goes out before the poll lands");
        assert_eq!(
            (w.payload.e.as_deref(), w.payload.es, w.payload.n, w.payload.a),
            (Some("p"), Some(1), Some(1), Some(0))
        );
        assert_eq!(w.payload.rp, Some(1));
        e.on_poll_results(T0 + 11, vec![(PathBuf::from("/h/.claude"), Ok(reading(16)))]);
        let w = write(&mut e, T0 + 11).unwrap();
        assert_eq!((w.kind, w.payload.rp, w.payload.s), (WriteKind::Poll, None, Some(16)));

        // Tool calls raise `a`, sent at most every 5 s.
        for i in 0..5 {
            e.on_hook_event(&ev(T0 + 11 + i, "PostToolUse"), T0 + 11 + i);
        }
        assert!(write(&mut e, T0 + 14).is_none());
        let w = write(&mut e, T0 + 15).unwrap();
        assert_eq!(w.payload.a, Some(2));
        // `e` keeps riding along but doesn't trigger writes by itself.
        assert_eq!(w.payload.es, Some(1));

        e.on_hook_event(&ev(T0 + 30, "Stop"), T0 + 30);
        let w = write(&mut e, T0 + 30).unwrap();
        assert_eq!((w.payload.e.as_deref(), w.payload.es), (Some("s"), Some(2)));
        assert_eq!(e.poll_due(T0 + 40), None, "polled at T0+11: gap until T0+131");
        assert_eq!(e.poll_due(T0 + 131), Some(PollReason::AfterStop));

        // Old events stop riding along after a minute.
        let w = e.next_write(T0 + 200, HostClock::default()).unwrap();
        assert_eq!((w.payload.e, w.payload.es), (None, None));
    }

    #[test]
    fn reconnect_resends() {
        let mut e = Engine::new(settings(""));
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        write(&mut e, T0).unwrap();
        e.on_connected();
        assert_eq!(write(&mut e, T0 + 1).unwrap().kind, WriteKind::Poll);
    }

    #[test]
    fn a_device_with_no_data_gets_everything_at_once() {
        let mut e = Engine::new(settings("voxel_world = true\n"));
        e.set_voxel_board(true);
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        write(&mut e, T0).unwrap();
        let at = SystemTime::now();
        let alert = Alert { message: "m".into(), session: "s".into(), kind: AlertKind::Permission, at };
        e.on_attention(Some(alert), &HashMap::new());
        write(&mut e, T0 + 1).unwrap();
        assert!(write(&mut e, T0 + 2).is_none());
        // It restarted, and was back before the link check saw it gone. No
        // poll is due yet (the 2-minute gap), but the numbers are known.
        e.on_device_empty(T0 + 3);
        let w = write(&mut e, T0 + 3).expect("not with the next poll or heartbeat");
        assert_eq!((w.payload.s, w.payload.vw, w.payload.th.is_some()), (Some(15), Some(1), true));
        assert_eq!(w.payload.m.as_deref(), Some("Permission needed!"), "its alert went with the restart");
        assert!(write(&mut e, T0 + 4).is_none(), "once");
        assert_eq!(e.poll_due(T0 + 4), None);
        assert_eq!(e.poll_due(T0 + 121), Some(PollReason::Requested));
    }

    // The first write after a restart can arrive cut short.
    #[test]
    fn a_write_the_device_could_not_read_goes_out_again() {
        let mut e = Engine::new(settings("voxel_world = true\n"));
        e.set_voxel_board(true);
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        let at = SystemTime::now();
        let alert = Alert { message: "m".into(), session: "s".into(), kind: AlertKind::Permission, at };
        e.on_attention(Some(alert), &HashMap::new());
        write(&mut e, T0).unwrap();
        assert!(e.on_device_rejected());
        let w = write(&mut e, T0 + 1).expect("not with the next heartbeat");
        assert_eq!((w.payload.s, w.payload.vw, w.payload.m.is_some()), (Some(15), Some(1), true));
        // The end of an alert was in it: again too.
        e.on_attention(None, &HashMap::from([("s".to_owned(), at + Duration::from_secs(1))]));
        assert_eq!(write(&mut e, T0 + 2).unwrap().payload.x, Some(1));
        assert!(e.on_device_rejected());
        assert_eq!(write(&mut e, T0 + 3).unwrap().payload.x, Some(1));
        // Never forever.
        assert!(e.on_device_rejected());
        assert!(write(&mut e, T0 + 4).is_some());
        assert!(!e.on_device_rejected());
        assert!(write(&mut e, T0 + 5).is_none());
        e.on_device_accepted();
        assert!(e.on_device_rejected());
    }

    #[test]
    fn an_alert_outlives_a_dropped_link() {
        let mut e = Engine::new(settings(""));
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        write(&mut e, T0).unwrap();
        let at = SystemTime::now();
        let alert = |s: &str| Alert { message: "m".into(), session: s.into(), kind: AlertKind::Permission, at };
        let clear = |s: &str| HashMap::from([(s.to_owned(), at + Duration::from_secs(1))]);

        // On the device, and answered after the link came back: it hears so.
        e.on_attention(Some(alert("a")), &HashMap::new());
        write(&mut e, T0 + 1).unwrap();
        e.on_connected();
        let w = write(&mut e, T0 + 2).unwrap();
        assert_eq!((w.payload.m, e.status(T0 + 2).attention), (None, true), "not raised twice");
        e.on_attention(None, &clear("a"));
        assert_eq!(write(&mut e, T0 + 3).unwrap().payload.x, Some(1));

        // Answered while the link was down: it hears so with the first write.
        e.on_attention(Some(alert("b")), &HashMap::new());
        write(&mut e, T0 + 4).unwrap();
        e.on_attention(None, &clear("b"));
        e.on_connected();
        assert_eq!(write(&mut e, T0 + 5).unwrap().payload.x, Some(1));

        // Raised while the link was down: it goes out once that is back.
        e.on_attention(Some(alert("c")), &HashMap::new());
        e.on_connected();
        assert!(write(&mut e, T0 + 6).unwrap().payload.m.is_some());
        assert!(write(&mut e, T0 + 7).is_none());
    }

    #[test]
    fn settings_change_triggers_poll() {
        let mut e = Engine::new(settings(""));
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        assert_eq!(e.poll_due(T0 + 1), None);
        e.update_settings(settings("config_dirs = ~/.claude, ~/.w\n"));
        assert_eq!(e.poll_due(T0 + 1), Some(PollReason::Startup));
        assert_eq!(e.begin_poll(T0 + 1).unwrap().accounts, vec![PathBuf::from("/h/.w")], "only the new account");
    }

    // Keep awake reads what the engine has and asks for nothing: picking
    // or ending a choice makes no poll due and moves none.
    #[test]
    fn a_keep_awake_change_polls_nothing() {
        let mut e = Engine::new(settings(""));
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        let due = e.status(T0 + 1).next_poll_at;
        assert!(due.is_some_and(|at| at > T0 + 1), "{due:?}");
        for text in ["keep_awake = claude\n", "keep_awake = 3h\nkeep_awake_until = 1760010800\n", ""] {
            e.update_settings(settings(text));
            assert_eq!(e.status(T0 + 1).next_poll_at, due, "{text}");
        }
    }

    fn poll(e: &mut Engine, now: i64, answer: impl Fn(&Path) -> Result<UsageReading, UsageError>) -> Vec<PathBuf> {
        let Some(plan) = e.begin_poll(now) else { return Vec::new() };
        let results = plan.accounts.iter().map(|d| (d.clone(), answer(d))).collect();
        e.on_poll_results(now, results);
        plan.accounts
    }

    fn no_lines() -> Result<UsageReading, UsageError> {
        Err(UsageError::NoUsageLines("You are currently using your subscription".into()))
    }

    /// A reading with no known window (a session line without a reset), so
    /// `/usage` stays the source.
    fn usage_reading(s: u32) -> UsageReading {
        UsageReading { session: Some(Window { pct: s, resets_at: None }), ..reading(s) }
    }

    // The owner's case: the shown account's /usage comes back without its
    // lines (429). It keeps being shown with its last values, isn't polled
    // again for 10 minutes whatever asks, and the other account keeps its
    // own rhythm (12 min while no window is known).
    #[test]
    fn rate_limited_shown_account_backs_off_and_stays() {
        let mut e = Engine::new(settings("config_dirs = ~/.claude, ~/.claude-work\n"));
        e.set_hooks_installed(true);
        let (a, b) = (PathBuf::from("/h/.claude"), PathBuf::from("/h/.claude-work"));
        let pct = |d: &Path| if d == a { 40 } else { 10 };
        assert_eq!(poll(&mut e, T0, |d| Ok(usage_reading(pct(d)))), vec![a.clone(), b.clone()]);
        assert_eq!(e.status(T0).active_account, Some(a.clone()));
        e.request_refresh(T0 + 200);
        assert_eq!(poll(&mut e, T0 + 200, |d| if d == a { no_lines() } else { Ok(usage_reading(10)) }).len(), 2);
        let st = e.status(T0 + 200);
        assert_eq!(st.active_account, Some(a.clone()), "a rate limit doesn't flip the shown account");
        assert_eq!(st.reading.map(|r| r.session_pct()), Some(40));
        assert_eq!(
            st.errors,
            vec![AccountError {
                dir: a.clone(),
                message: "No usage data was returned. Trying again in about 10 minutes.".into(),
                retrying: true,
            }]
        );
        // A refresh request polls only the account that isn't backing off.
        e.request_refresh(T0 + 400);
        assert_eq!(poll(&mut e, T0 + 400, |_| Ok(usage_reading(10))), vec![b.clone()]);
        assert_eq!(e.status(T0 + 400).active_account, Some(a.clone()));
        e.on_hook_event(&ev(T0 + 450, "UserPromptSubmit"), T0 + 450);
        for t in [T0 + 450, T0 + 599, T0 + 799] {
            assert!(e.begin_poll(t).is_none(), "nothing due at {t}");
        }
        assert_eq!(e.status(T0 + 700).next_poll_at, Some(T0 + 800));
        assert_eq!(e.status(T0 + 700).refresh_at, Some(T0 + 800), "a refresh waits for the backoff too");
        // Second miss: 20 minutes.
        assert_eq!(poll(&mut e, T0 + 800, |_| Err(UsageError::RateLimited { retry_after_secs: 400 })), vec![a.clone()]);
        assert!(e.status(T0 + 800).errors[0].message.starts_with("Usage paused by Anthropic until "));
        assert_eq!(poll(&mut e, T0 + 1120, |_| Ok(usage_reading(10))), vec![b.clone()], "B every 12 minutes");
        assert!(e.begin_poll(T0 + 1999).is_none_or(|p| !p.accounts.contains(&a)));
        // Back: errors clear, and the device gets a poll write.
        let polled = poll(&mut e, T0 + 2000, |d| Ok(usage_reading(pct(d) + 5)));
        assert!(polled.contains(&a));
        assert!(e.status(T0 + 2000).errors.is_empty());
        assert_eq!(write(&mut e, T0 + 2000).unwrap().kind, WriteKind::Poll);
    }

    // Without a claude binary, or for a listed folder that doesn't exist
    // (the probe would create it), there's no probe: the usage endpoint
    // answers every 12 minutes, window or not.
    #[test]
    fn without_a_probe_the_endpoint_answers_on_its_cadence() {
        let a = PathBuf::from("/h/.claude");
        for missing_folder in [false, true] {
            let mut e = Engine::new(settings(""));
            e.set_hooks_installed(true);
            if missing_folder {
                e.set_missing_folders(vec![a.clone()]);
            } else {
                e.set_claude_found(false);
            }
            e.on_poll_results(T0, vec![(a.clone(), Ok(reading(15)))]);
            let mine = HookEvent { account: Some(a.clone()), ..ev(T0 + 200, "UserPromptSubmit") };
            e.on_hook_event(&mine, T0 + 200);
            assert!(e.begin_poll(T0 + 200).is_none(), "a prompt doesn't speed it up ({missing_folder})");
            assert_eq!(plans(&mut e, T0 + 720), vec![ProbePlan::Usage], "{missing_folder}");
        }
    }

    // A block survives a restart: nothing calls the endpoint or /usage for
    // that account until it passes, not even a refresh request.
    #[test]
    fn a_saved_block_holds_after_a_restart() {
        let a = PathBuf::from("/h/.claude");
        let mut e = Engine::new(settings(""));
        e.on_poll_results(T0, vec![(a.clone(), Err(UsageError::Throttled { retry_after_secs: Some(3600) }))]);
        let saved = e.blocks(T0 + 10);
        assert_eq!(saved.get(&a).map(|b| b.until), Some(T0 + 3600));
        let mut fresh = Engine::new(settings(""));
        fresh.restore_blocks(&saved, T0 + 100);
        assert!(fresh.begin_poll(T0 + 100).is_none(), "start-up waits for the block");
        fresh.request_refresh(T0 + 200);
        assert!(fresh.begin_poll(T0 + 200).is_none(), "so does Refresh now");
        assert!(fresh.status(T0 + 200).errors[0].message.starts_with("Usage paused by Anthropic until "));
        assert_eq!(fresh.status(T0 + 200).paused_until, Some(T0 + 3600));
        assert_eq!(fresh.begin_poll(T0 + 3600).map(|p| p.plans), Some(vec![ProbePlan::Usage]));
        // Expired blocks aren't restored.
        let mut later = Engine::new(settings(""));
        later.restore_blocks(&saved, T0 + 4000);
        assert!(later.blocks(T0 + 4000).is_empty());
    }

    fn plans(e: &mut Engine, now: i64) -> Vec<ProbePlan> {
        e.begin_poll(now).map(|p| p.plans).unwrap_or_default()
    }

    // The probe runs only while a window is known to be running, isn't held
    // up by /usage's backoff, and a window that ends quietly needs no call.
    #[test]
    fn the_probe_never_starts_a_window() {
        let mut e = Engine::new(settings(""));
        e.set_hooks_installed(true);
        let a = PathBuf::from("/h/.claude");
        // Unknown at first: /usage.
        assert_eq!(plans(&mut e, T0), vec![ProbePlan::Usage]);
        e.on_poll_results(T0, vec![(a.clone(), Ok(reading(15)))]); // resets at T0 + 3600
                                                                   // Known window: the probe, on the working cadence after a prompt.
        let mine = |ts| HookEvent { account: Some(a.clone()), ..ev(ts, "UserPromptSubmit") };
        e.on_hook_event(&mine(T0 + 200), T0 + 200);
        assert_eq!(plans(&mut e, T0 + 200), vec![ProbePlan::Probe { usage_fallback: true }]);
        // A probe miss with /usage backing off: the probe still runs, alone.
        e.on_poll_results(T0 + 200, vec![(a.clone(), no_lines())]);
        e.on_hook_event(&mine(T0 + 400), T0 + 400);
        assert_eq!(plans(&mut e, T0 + 400), vec![ProbePlan::Probe { usage_fallback: false }]);
        e.on_poll_results(T0 + 400, vec![(a.clone(), Ok(reading(20)))]);
        // Inside the margin before the reset: /usage, which can't start one.
        assert_eq!(plans(&mut e, T0 + 3400), vec![ProbePlan::Usage]);
        e.on_poll_results(T0 + 3400, vec![(a.clone(), Ok(reading(20)))]);
        // At the reset, with nothing since: over, no call.
        assert_eq!(e.status(T0 + 3500).next_poll_at, Some(T0 + 3600), "the reset wakes it");
        let Some(PollPlan { reason, plans: due, .. }) = e.begin_poll(T0 + 3600) else { panic!() };
        assert_eq!(reason, PollReason::WindowEnd);
        let [ProbePlan::Known(r)] = due.as_slice() else { panic!("{due:?}") };
        assert_eq!(r.session, None);
        assert_eq!(r.week, reading(20).week, "weekly kept until its own reset");
        e.on_poll_results(T0 + 3600, vec![(a.clone(), Ok(r.clone()))]);
        assert_eq!(e.status(T0 + 3600).reading.map(|r| r.session_pct()), Some(0));
        // Now /usage keeps watch every 12 min; another account's (or an
        // unknown) prompt doesn't open the probe.
        e.on_hook_event(&ev(T0 + 3700, "UserPromptSubmit"), T0 + 3700);
        assert!(e.begin_poll(T0 + 3700).is_none());
        assert_eq!(plans(&mut e, T0 + 3600 + 720), vec![ProbePlan::Usage]);
        e.on_poll_results(T0 + 4320, vec![(a.clone(), Ok(usage_reading(0)))]);
        // The user's own prompt starts a window: the probe, at once.
        e.on_hook_event(&mine(T0 + 4500), T0 + 4500);
        assert_eq!(plans(&mut e, T0 + 4500), vec![ProbePlan::Probe { usage_fallback: true }]);
    }

    // A probe answering (or missing) during a 429 block leaves it in place:
    // still saved for a restart and shown as a pause, on the Overview and
    // the Accounts page alike, until it runs out.
    #[test]
    fn a_probe_result_keeps_the_saved_block() {
        let mut e = Engine::new(settings(""));
        let a = PathBuf::from("/h/.claude");
        e.on_poll_results(T0, vec![(a.clone(), Err(UsageError::Throttled { retry_after_secs: Some(3600) }))]);
        let probe = |result: Result<UsageReading, UsageError>| {
            let run = if result.is_ok() { probe::ProbeRun::Answered } else { probe::ProbeRun::Missed };
            probe::Polled { result, idle: false, probe: run, idle_miss: None }
        };
        let paused = |e: &Engine, now| {
            let errors = e.status(now).errors;
            let [err] = errors.as_slice() else { panic!("{errors:?}") };
            assert!(err.message.starts_with("Usage paused by Anthropic until ") && err.retrying, "{err:?}");
        };
        e.on_poll_results(T0 + 120, vec![(a.clone(), probe(Ok(reading(5))))]);
        assert_eq!(e.blocks(T0 + 130).get(&a).map(|b| b.until), Some(T0 + 3600));
        assert_eq!(e.status(T0 + 130).paused_until, Some(T0 + 3600));
        assert_eq!(e.accounts[&a].last_error, None, "the probe's reading is fresh");
        paused(&e, T0 + 130);
        e.on_poll_results(T0 + 300, vec![(a.clone(), probe(Err(UsageError::Timeout)))]);
        assert_eq!(e.blocks(T0 + 310).get(&a).map(|b| b.until), Some(T0 + 3600));
        paused(&e, T0 + 310);
        assert!(e.blocks(T0 + 3600).is_empty(), "until it runs out");
        assert!(e.status(T0 + 3600).errors[0].message.starts_with("Claude Code took too long"));
    }

    // Only a 429 is saved as a block (and called a pause by Anthropic); a
    // timeout or odd output backs off in memory only.
    #[test]
    fn only_throttles_are_saved_as_blocks() {
        let mut e = Engine::new(settings("config_dirs = ~/.claude, ~/.w\n"));
        let (a, b) = (PathBuf::from("/h/.claude"), PathBuf::from("/h/.w"));
        poll(&mut e, T0, |d| {
            if d == a {
                Err(UsageError::Throttled { retry_after_secs: Some(900) })
            } else {
                Err(UsageError::Timeout)
            }
        });
        let blocks = e.blocks(T0 + 1);
        assert_eq!(blocks.keys().collect::<Vec<_>>(), vec![&a]);
        let errors = e.status(T0 + 1).errors;
        let msg = |d: &PathBuf| errors.iter().find(|x| &x.dir == d).unwrap().message.clone();
        assert!(msg(&a).starts_with("Usage paused by Anthropic until "));
        assert!(!msg(&b).contains("paused"), "{}", msg(&b));
    }

    // An account with no reading at all can't be shown; the other one is.
    #[test]
    fn account_without_data_is_not_shown() {
        let mut e = Engine::new(settings("config_dirs = ~/.claude, ~/.claude-work\n"));
        let (a, b) = (PathBuf::from("/h/.claude"), PathBuf::from("/h/.claude-work"));
        poll(&mut e, T0, |d| if d == a { no_lines() } else { Ok(reading(5)) });
        assert_eq!(e.status(T0).active_account, Some(b));
        assert!(!e.status(T0).logged_out);
        let _ = a;
    }

    // Logged out is about every account's latest answer, not just the ones
    // polled this time.
    #[test]
    fn logged_out_needs_every_account() {
        let mut e = Engine::new(settings("config_dirs = ~/.claude, ~/.claude-work\n"));
        let (a, b) = (PathBuf::from("/h/.claude"), PathBuf::from("/h/.claude-work"));
        e.on_poll_results(T0, vec![(a.clone(), Ok(reading(5))), (b.clone(), Ok(reading(3)))]);
        e.on_poll_results(T0 + 600, vec![(b.clone(), Err(UsageError::NotLoggedIn("x".into())))]);
        assert!(!e.status(T0 + 600).logged_out);
        let errs = e.status(T0 + 600).errors;
        assert_eq!((errs.len(), errs[0].retrying), (1, false));
        e.on_poll_results(T0 + 700, vec![(a, Err(UsageError::NotLoggedIn("x".into())))]);
        assert!(e.status(T0 + 700).logged_out);
    }

    #[test]
    fn liveliness_goes_out_with_the_data_and_when_it_changes() {
        let mut e = Engine::new(settings(""));
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        let w = write(&mut e, T0).unwrap();
        assert_eq!(w.payload.lv, Some(3), "every data payload carries it");
        assert!(write(&mut e, T0 + 1).is_none(), "nothing new");
        e.update_settings(settings("liveliness = 1\n"));
        let w = write(&mut e, T0 + 2).expect("a new liveliness is sent right away");
        assert_eq!((w.kind, w.payload.lv, w.payload.rp), (WriteKind::Event, Some(1), Some(1)));
        assert!(write(&mut e, T0 + 3).is_none());
        e.on_connected();
        assert_eq!(write(&mut e, T0 + 4).unwrap().payload.lv, Some(1), "resent on a reconnect");
    }

    #[test]
    fn attention_animation_goes_out_with_the_data_and_when_it_changes() {
        let mut e = Engine::new(settings(""));
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        assert_eq!(write(&mut e, T0).unwrap().payload.aa, Some(120), "every data payload carries it");
        assert!(write(&mut e, T0 + 1).is_none(), "nothing new");
        e.update_settings(settings("attention_anim = off\n"));
        let w = write(&mut e, T0 + 2).expect("a new setting is sent right away");
        assert_eq!((w.kind, w.payload.aa, w.payload.rp), (WriteKind::Event, Some(0), Some(1)));
        assert!(write(&mut e, T0 + 3).is_none());
        e.on_connected();
        assert_eq!(write(&mut e, T0 + 4).unwrap().payload.aa, Some(0), "resent on a reconnect");
    }

    #[test]
    fn button_actions_go_out_with_the_data_and_when_they_change() {
        let mut e = Engine::new(settings(""));
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        let w = write(&mut e, T0).unwrap();
        assert_eq!((w.payload.k1, w.payload.k2, w.payload.k3), (Some(1), Some(2), Some(6)), "every data payload");
        assert!(write(&mut e, T0 + 1).is_none(), "nothing new");
        e.update_settings(settings("button_secondary = enter\n"));
        let w = write(&mut e, T0 + 2).expect("a new setting is sent right away");
        assert_eq!((w.kind, w.payload.k1, w.payload.k2), (WriteKind::Event, Some(1), Some(4)));
        e.update_settings(settings("button_secondary = enter\nbutton_pwr = ctrl+shift+m\n"));
        let w = write(&mut e, T0 + 3).expect("a PWR change too");
        assert_eq!((w.kind, w.payload.k3), (WriteKind::Event, Some(0x10310)));
        assert!(write(&mut e, T0 + 4).is_none(), "nothing new");
        e.update_settings(settings("button_secondary = enter\nbutton_pwr = ctrl+shift+m hold\n"));
        assert_eq!(write(&mut e, T0 + 5).unwrap().payload.k3, Some(0x11310), "the hold switch alone is a change");
        e.on_connected();
        let w = write(&mut e, T0 + 6).unwrap();
        assert_eq!((w.payload.k2, w.payload.k3), (Some(4), Some(0x11310)), "resent on a reconnect");
    }

    #[test]
    fn pace_marker_goes_out_with_the_data_and_when_it_changes() {
        let mut e = Engine::new(settings(""));
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        assert_eq!(write(&mut e, T0).unwrap().payload.pm, Some(0), "every data payload carries it");
        assert!(write(&mut e, T0 + 1).is_none(), "nothing new");
        e.update_settings(settings("pace_marker = on\n"));
        let w = write(&mut e, T0 + 2).expect("a new setting is sent right away");
        assert_eq!((w.kind, w.payload.pm, w.payload.rp), (WriteKind::Event, Some(1), Some(1)));
        assert!(write(&mut e, T0 + 3).is_none());
        e.on_connected();
        assert_eq!(write(&mut e, T0 + 4).unwrap().payload.pm, Some(1), "resent on a reconnect");
    }

    #[test]
    fn voxel_world_goes_only_to_a_board_that_can_draw_it() {
        let mut e = Engine::new(settings("voxel_world = true\n"));
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        let w = write(&mut e, T0).unwrap();
        assert_eq!(w.payload.vw, None, "nobody said it can");
        assert!(!w.payload.to_json().contains("\"vw\""), "no bytes for it");
        e.update_settings(settings("voxel_world = false\n"));
        assert!(write(&mut e, T0 + 1).is_none(), "and a change isn't worth a write");

        e.set_voxel_board(true);
        e.on_connected();
        assert_eq!(write(&mut e, T0 + 2).unwrap().payload.vw, Some(0), "every data payload carries it");
        assert!(write(&mut e, T0 + 3).is_none(), "nothing new");
        e.update_settings(settings("voxel_world = true\n"));
        let w = write(&mut e, T0 + 4).expect("a new setting is sent right away");
        assert_eq!((w.kind, w.payload.vw, w.payload.rp), (WriteKind::Event, Some(1), Some(1)));
        assert!(write(&mut e, T0 + 5).is_none());
        e.on_connected();
        assert_eq!(write(&mut e, T0 + 6).unwrap().payload.vw, Some(1), "resent on a reconnect");

        // Another board next, one that can't.
        e.set_voxel_board(false);
        e.on_connected();
        assert_eq!(write(&mut e, T0 + 7).unwrap().payload.vw, None);
        assert!(write(&mut e, T0 + 8).is_none());
    }

    #[test]
    fn its_weather_goes_to_the_same_boards() {
        let mut e = Engine::new(settings(""));
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        let w = write(&mut e, T0).unwrap();
        assert!(!w.payload.to_json().contains("\"wx\""), "no bytes for it elsewhere");
        e.update_settings(settings("voxel_weather = snow\n"));
        assert!(write(&mut e, T0 + 1).is_none(), "and a change isn't worth a write");
        e.update_settings(settings(""));

        e.set_voxel_board(true);
        e.on_connected();
        let p = write(&mut e, T0 + 2).unwrap().payload;
        assert_eq!((p.vw, p.wx), (Some(0), Some(1)), "random, for when the world is switched on");
        assert!(write(&mut e, T0 + 3).is_none(), "nothing new");
        e.update_settings(settings("voxel_weather = snow\n"));
        let w = write(&mut e, T0 + 4).expect("a new setting is sent right away");
        assert_eq!((w.kind, w.payload.wx, w.payload.rp), (WriteKind::Event, Some(2), Some(1)));
        assert!(write(&mut e, T0 + 5).is_none());
        e.update_settings(settings("voxel_weather = off\n"));
        assert_eq!(write(&mut e, T0 + 6).unwrap().payload.wx, Some(0), "off is sent, or the snow would stay");
        e.on_connected();
        assert_eq!(write(&mut e, T0 + 7).unwrap().payload.wx, Some(0), "resent on a reconnect");
    }

    // Its town goes to the same boards, by the regular writes, and counts what
    // Claude answered, not what the engine made up or what Codex did.
    #[test]
    fn the_town_is_counted_and_sent() {
        let (claude, codex) = (PathBuf::from("/h/.claude"), PathBuf::from("/h/.codex"));
        let mut e = Engine::new(settings("codex_dirs = /h/.codex\n"));
        let shown = |e: &Engine| e.town().unwrap().shown();
        let at = |now| LocalTime { now, utc_offset_secs: 0 };
        let poll = |e: &mut Engine, now: i64, pct| {
            let mut r = reading(5);
            r.session.as_mut().unwrap().resets_at = Some(utc(now + 3600));
            r.week = Some(Window { pct, resets_at: Some(utc(T0 + 6 * 86_400)) });
            r.clock_right = true;
            e.on_poll_results(now, vec![(claude.clone(), Ok(r))]);
        };
        e.set_voxel_board(true);
        assert_eq!(e.clock_right(), None);
        poll(&mut e, T0, 10);
        assert_eq!(e.clock_right(), Some(true));
        let p = write(&mut e, T0).unwrap().payload;
        assert_eq!((p.vw, p.tn, p.wn), (Some(0), None, None), "nobody counts: not known, not 0");

        e.set_town(Town::begin(&BTreeMap::new(), at(T0)));
        poll(&mut e, T0 + 60, 10);
        // T0 is 8:53 UTC, so a window that ends in an hour began today.
        let used = shown(&e);
        assert_eq!(used, (116, 0));
        let p = write(&mut e, T0 + 60).unwrap().payload;
        assert_eq!((p.tn, p.wn), (Some(116), Some(0)));
        poll(&mut e, T0 + 120, 20);
        assert_eq!(shown(&e), (333, 0));

        // Codex: whatever it does, however long.
        let theirs = |pct, now| UsageReading {
            week: Some(Window { pct, resets_at: Some(utc(now + 86_400)) }),
            provider: Provider::Codex,
            session_limit: crate::usage::SessionLimit::Absent,
            ..Default::default()
        };
        for i in 0..30 {
            let now = T0 + 180 + i * 86_400;
            e.on_codex_results(now, vec![(codex.clone(), Ok(theirs(i as u32 * 3, now)).into())]);
        }
        assert_eq!(shown(&e), (333, 0));

        // An answer that doesn't show the date right, a month from now and a
        // month ago: nothing. The probe's goes by what was said before it.
        let answer = |pct, idle| {
            let mut r = reading(5);
            r.week = Some(Window { pct, resets_at: None });
            let probe = if idle { probe::ProbeRun::NotRun } else { probe::ProbeRun::Answered };
            vec![(claude.clone(), probe::Polled { idle, probe, ..Ok(r).into() })]
        };
        e.on_poll_results(T0 + 180, answer(20, false));
        assert_eq!(e.clock_right(), Some(true));
        for now in [T0 + 30 * 86_400, T0 - 30 * 86_400] {
            e.on_poll_results(now, answer(20, true));
            assert_eq!(e.clock_right(), Some(false));
            e.on_poll_results(now, answer(20, false));
            assert_eq!(shown(&e), (333, 0));
        }

        // Misses, and a reading known without asking: no time has passed.
        let later = T0 + 5 * 86_400;
        e.on_poll_results(later, vec![(claude.clone(), Err::<UsageReading, _>(UsageError::Timeout))]);
        let known = probe::Polled { idle: false, ..Ok(probe::not_started(&reading(5), later)).into() };
        e.on_poll_results(later, vec![(claude.clone(), known)]);
        assert_eq!(shown(&e), (333, 0));
        // A hook event is work, once Claude has answered again.
        e.on_hook_event(&ev(later, "UserPromptSubmit"), later);
        assert_eq!(shown(&e), (333, 0));
        poll(&mut e, later + 60, 20);
        assert_eq!(shown(&e), (366, 0), "a quarter of a day repairs what four quiet ones did");

        // Another board, one that can't.
        e.set_voxel_board(false);
        e.on_connected();
        assert_eq!(write(&mut e, later + 120).unwrap().payload.tn, None);
    }

    // Its sun and its random weather go by the date and the hour, which
    // the device has only from here, whether or not the title shows a clock.
    #[test]
    fn voxel_world_is_told_the_time_without_a_clock() {
        let mut e = Engine::new(settings("voxel_world = true\n"));
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        let p = write(&mut e, T0).unwrap().payload;
        assert_eq!((p.t, p.lt, p.tf), (None, None, None), "another board has no use for it");
        e.set_voxel_board(true);
        e.on_connected();
        let p = write(&mut e, T0 + 1).unwrap().payload;
        assert_eq!((p.t, p.lt, p.tf, p.rt), (None, Some(T0 + 1), Some(24), Some(0)));
        assert_eq!((p.so, p.wo), (None, None), "the reset lines stay the countdown");
        assert!(write(&mut e, T0 + 2).is_none(), "the time moving on is nothing new");
        e.update_settings(settings("voxel_world = true\nclock = 24\n"));
        let p = write(&mut e, T0 + 3).unwrap().payload;
        assert_eq!((p.t, p.lt), (Some(T0 + 3), None), "the title clock carries it itself");
        e.update_settings(settings(""));
        let p = write(&mut e, T0 + 4).unwrap().payload;
        assert_eq!(
            (p.vw, p.t, p.lt, p.tf),
            (Some(0), None, Some(T0 + 4), Some(24)),
            "off: it's still there while he leaves"
        );
        assert_eq!((p.rt, p.so, p.wo), (Some(0), None, None));
        assert!(write(&mut e, T0 + 5).is_none());
    }

    #[test]
    fn reset_time_goes_out_with_the_data_and_when_it_changes() {
        let mut e = Engine::new(settings(""));
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        assert_eq!(write(&mut e, T0).unwrap().payload.rt, Some(0), "the countdown by default");
        assert!(write(&mut e, T0 + 1).is_none(), "nothing new");
        e.update_settings(settings("reset_time = both\n"));
        let w = write(&mut e, T0 + 2).expect("a new setting is sent right away");
        assert_eq!((w.kind, w.payload.rt, w.payload.rp), (WriteKind::Event, Some(2), Some(1)));
        assert!(write(&mut e, T0 + 3).is_none());
        e.on_connected();
        assert_eq!(write(&mut e, T0 + 4).unwrap().payload.rt, Some(2), "resent on a reconnect");
    }

    #[test]
    fn reset_time_without_the_title_clock_sends_lt() {
        let mut e = Engine::new(settings("reset_time = time\n"));
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        let p = write(&mut e, T0).unwrap().payload;
        assert_eq!((p.t, p.lt, p.tf), (None, Some(T0), Some(24)), "the time for the reset lines alone");
        assert!(write(&mut e, T0 + 1).is_none(), "the time moving on is nothing new");
        // The title clock carries the time itself.
        e.update_settings(settings("reset_time = time\nclock = 12\n"));
        let p = write(&mut e, T0 + 2).unwrap().payload;
        assert_eq!((p.t, p.lt, p.tf), (Some(T0 + 2), None, Some(12)));
        // The countdown needs no time.
        e.update_settings(settings("reset_time = countdown\n"));
        let p = write(&mut e, T0 + 3).unwrap().payload;
        assert_eq!((p.t, p.lt, p.tf, p.so, p.wo), (None, None, None, None, None));
        assert!(write(&mut e, T0 + 4).is_none());
    }

    #[test]
    fn the_title_clock_going_on_or_off_goes_out_at_once_in_the_same_format() {
        // `lt` already carries `tf:24`, so only `t` itself tells the two apart.
        let mut e = Engine::new(settings("reset_time = both\n"));
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        let p = write(&mut e, T0).unwrap().payload;
        assert_eq!((p.t, p.lt, p.tf), (None, Some(T0), Some(24)));
        e.update_settings(settings("reset_time = both\nclock = 24\n"));
        let p = write(&mut e, T0 + 2).expect("the title clock goes on at once").payload;
        assert_eq!((p.t, p.lt, p.tf), (Some(T0 + 2), None, Some(24)));
        e.update_settings(settings("reset_time = both\n"));
        let p = write(&mut e, T0 + 4).expect("and off at once").payload;
        assert_eq!((p.t, p.lt, p.tf), (None, Some(T0 + 4), Some(24)));
        assert!(write(&mut e, T0 + 5).is_none());
    }
    #[test]
    fn screensaver_and_tap_face_go_out_with_the_data_and_when_they_change() {
        let mut e = Engine::new(settings(""));
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        let p = write(&mut e, T0).unwrap().payload;
        assert_eq!((p.ss, p.pk), (Some(10), Some(1)), "10 minutes and on by default");
        e.update_settings(settings("screensaver = 2m\n"));
        let w = write(&mut e, T0 + 2).expect("a new setting is sent right away");
        assert_eq!((w.kind, w.payload.ss), (WriteKind::Event, Some(2)));
        assert!(write(&mut e, T0 + 3).is_none());
        e.update_settings(settings("screensaver = 2m\ntap_face = off\n"));
        let w = write(&mut e, T0 + 4).expect("a new setting is sent right away");
        assert_eq!((w.kind, w.payload.pk), (WriteKind::Event, Some(0)));
        e.on_connected();
        let p = write(&mut e, T0 + 5).unwrap().payload;
        assert_eq!((p.ss, p.pk), (Some(2), Some(0)), "resent on a reconnect");
    }

    #[test]
    fn display_sleep_goes_out_with_the_data_and_when_it_changes() {
        // T0 is 08:53:20 UTC, and the test host keeps UTC.
        let mut e = Engine::new(settings(""));
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        let p = write(&mut e, T0).unwrap().payload;
        assert_eq!((p.ds, p.qs, p.qe), (Some(0), None, None), "off by default, and no quiet hours with it");
        e.update_settings(settings("display_sleep = computer\n"));
        let w = write(&mut e, T0 + 2).expect("a new setting is sent right away");
        assert_eq!((w.kind, w.payload.ds, w.payload.qs, w.payload.qe), (WriteKind::Event, Some(2), None, None));
        e.update_settings(settings("display_sleep = quiet\n"));
        let p = write(&mut e, T0 + 4).expect("a new setting is sent right away").payload;
        assert_eq!((p.ds, p.qs, p.qe), (Some(1), Some(847), Some(1327)), "23:00 and 07:00 from 08:53");
        assert!(write(&mut e, T0 + 5).is_none(), "the countdown moving on is no news");
        e.update_settings(settings("display_sleep = quiet\nquiet_to = 08:00\n"));
        let w = write(&mut e, T0 + 6).expect("new quiet hours are sent right away");
        assert_eq!((w.kind, w.payload.qs, w.payload.qe), (WriteKind::Event, Some(847), Some(1387)));
        assert!(write(&mut e, T0 + 7).is_none());
        e.on_connected();
        let p = write(&mut e, T0 + 8).unwrap().payload;
        assert_eq!((p.ds, p.qs, p.qe), (Some(1), Some(847), Some(1387)), "resent on a reconnect");
    }

    #[test]
    fn quiet_hours_are_recounted_on_every_heartbeat() {
        let mut e = Engine::new(settings("display_sleep = quiet\n"));
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        assert_eq!(write(&mut e, T0).unwrap().payload.qs, Some(847));
        let hb = write(&mut e, T0 + 60).unwrap();
        assert_eq!((hb.kind, hb.payload.qs, hb.payload.qe), (WriteKind::Heartbeat, Some(846), Some(1326)));
    }

    #[test]
    fn rotation_goes_out_only_once_chosen() {
        let mut e = Engine::new(settings(""));
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        assert_eq!(write(&mut e, T0).unwrap().payload.ro, None, "no choice: the board keeps its own");
        assert!(write(&mut e, T0 + 1).is_none(), "nothing new");
        e.update_settings(settings("rotation = 2\n"));
        let w = write(&mut e, T0 + 2).expect("a new choice is sent right away");
        assert_eq!((w.kind, w.payload.ro), (WriteKind::Event, Some(2)));
        assert!(write(&mut e, T0 + 3).is_none());
        e.on_connected();
        assert_eq!(write(&mut e, T0 + 4).unwrap().payload.ro, Some(2), "resent on a reconnect");
        e.update_settings(settings("rotation = auto\n"));
        assert_eq!(write(&mut e, T0 + 5).unwrap().payload.ro, Some(-1));
    }

    #[test]
    fn colors_go_out_with_the_data_and_when_they_change() {
        use crate::config::ColorToken;
        let mut e = Engine::new(settings(""));
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        let w = write(&mut e, T0).unwrap();
        assert_eq!(w.payload.th, Some(Palette::default()), "every data payload carries it");
        assert!(write(&mut e, T0 + 1).is_none(), "nothing new");
        e.update_settings(settings("theme = custom\ncolor_accent = 647d99\n"));
        let w = write(&mut e, T0 + 2).expect("a new colour is sent right away");
        assert_eq!((w.kind, w.payload.rp), (WriteKind::Event, Some(1)));
        assert_eq!(w.payload.th.unwrap().get(ColorToken::Accent), 0x647d99);
        assert!(write(&mut e, T0 + 3).is_none());
        // Fable's colour rides beside th, and a change to it alone goes out too.
        e.update_settings(settings("theme = custom\ncolor_accent = 647d99\ncolor_fable = 112233\n"));
        let w = write(&mut e, T0 + 3).expect("a new Fable colour is sent right away");
        assert_eq!(w.payload.fc, Some(crate::config::Rgb(0x112233)));
        assert!(w.payload.to_json().contains(r#""fc":"112233""#));
        assert!(write(&mut e, T0 + 3).is_none());
        e.on_connected();
        let resent = write(&mut e, T0 + 4).unwrap().payload.th.unwrap();
        assert_eq!(resent.get(ColorToken::Accent), 0x647d99, "resent on a reconnect");
    }

    #[test]
    fn the_system_theme_follows_the_os_at_once() {
        use crate::themes;
        let mut e = Engine::new(settings(""));
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        assert_eq!(write(&mut e, T0).unwrap().payload.th, Some(themes::default_preset().colors), "dark until told");
        e.set_appearance(Appearance::Dark);
        assert!(write(&mut e, T0 + 1).is_none(), "no change, nothing new");
        e.set_appearance(Appearance::Light);
        let w = write(&mut e, T0 + 2).expect("the OS went light: sent right away");
        assert_eq!((w.kind, w.payload.rp, w.payload.th), (WriteKind::Event, Some(1), Some(themes::light().colors)));
        assert!(write(&mut e, T0 + 3).is_none());
        e.set_appearance(Appearance::Dark);
        assert_eq!(write(&mut e, T0 + 4).expect("and back").payload.th, Some(themes::default_preset().colors));

        // A chosen preset doesn't follow the OS.
        e.update_settings(settings("theme = dracula\n"));
        let dracula = themes::find("dracula").unwrap().colors;
        let w = write(&mut e, T0 + 5).unwrap();
        assert_eq!((w.payload.th, w.payload.fc), (Some(dracula), Some(crate::config::Rgb(0xbd93f9))));
        e.set_appearance(Appearance::Light);
        assert!(write(&mut e, T0 + 6).is_none(), "Dracula stays");

        // Solarized follows it too, between its own Dark and Light.
        e.update_settings(settings("theme = solarized\n"));
        let w = write(&mut e, T0 + 7).expect("the theme changed");
        assert_eq!(w.payload.th, Some(themes::find("solarized_light").unwrap().colors));
        e.set_appearance(Appearance::Dark);
        let w = write(&mut e, T0 + 8).expect("the OS went dark: sent right away");
        assert_eq!((w.kind, w.payload.th), (WriteKind::Event, Some(themes::find("solarized_dark").unwrap().colors)));
        assert!(write(&mut e, T0 + 9).is_none());
    }

    #[test]
    fn clock_fields_included() {
        let mut e = Engine::new(settings("clock = 12\n"));
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        let w = e.next_write(T0, HostClock { utc_offset_secs: -3600, prefers_12h: false }).unwrap();
        assert_eq!((w.payload.t, w.payload.tf), (Some(T0 - 3600), Some(12)));
    }

    #[test]
    fn clock_goes_out_when_it_changes() {
        let mut e = Engine::new(settings(""));
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(15)))]);
        assert_eq!(write(&mut e, T0).unwrap().payload.tf, None, "off by default");
        assert!(write(&mut e, T0 + 1).is_none(), "nothing new");
        e.update_settings(settings("clock = 24\n"));
        let w = write(&mut e, T0 + 2).expect("a new clock mode is sent right away");
        assert_eq!((w.kind, w.payload.tf, w.payload.rp), (WriteKind::Event, Some(24), Some(1)));
        assert!(w.payload.t.is_some());
        assert!(write(&mut e, T0 + 3).is_none(), "the ticking time alone doesn't resend");
        e.update_settings(settings("clock = 12\n"));
        assert_eq!(write(&mut e, T0 + 4).expect("12h ↔ 24h too").payload.tf, Some(12));
        e.update_settings(settings("clock = off\n"));
        let w = write(&mut e, T0 + 5).expect("turning it off too");
        assert_eq!((w.payload.t, w.payload.tf), (None, None));
        assert!(write(&mut e, T0 + 6).is_none());
        e.update_settings(settings("clock = 12\n"));
        assert!(write(&mut e, T0 + 7).is_some());
        e.on_connected();
        assert_eq!(write(&mut e, T0 + 8).unwrap().payload.tf, Some(12), "resent on a reconnect");
        // Stale: the change waits for the next good poll, like the others.
        let dir = PathBuf::from("/h/.claude");
        for i in 1..=3 {
            e.on_poll_results(T0 + 8 + i, vec![(dir.clone(), Err(UsageError::Timeout))]);
        }
        e.update_settings(settings("clock = 24\n"));
        assert!(write(&mut e, T0 + 20).is_none(), "no event write while stale");
        e.on_poll_results(T0 + 30, vec![(dir.clone(), Ok(reading(15)))]);
        let w = write(&mut e, T0 + 30).unwrap();
        assert_eq!((w.kind, w.payload.tf), (WriteKind::Poll, Some(24)));
        // A no-data write carries no clock and doesn't count as sending one.
        e.on_poll_results(T0 + 40, vec![(dir, Err(UsageError::NotLoggedIn("x".into())))]);
        assert_eq!(write(&mut e, T0 + 40).unwrap().kind, WriteKind::NoData);
        assert_eq!(e.sent_tf, Some(24));
    }

    fn codex(pct: u32) -> UsageReading {
        UsageReading {
            week: Some(Window { pct, resets_at: Some(utc(T0 + 5 * 86_400)) }),
            session_limit: crate::usage::SessionLimit::Absent,
            provider: Provider::Codex,
            resets: Some(crate::usage::ResetCredits { held: 2, expiries: vec![] }),
            ..Default::default()
        }
    }

    fn codex_ok(pct: u32) -> probe::Polled {
        Ok::<_, UsageError>(codex(pct)).into()
    }

    // What `keep_awake = claude` goes by: hook events, a running turn, and
    // a Claude account's usage rising on a real poll. A replay, a failed
    // poll, a reset and Codex usage are no sign of Claude working.
    #[test]
    fn signs_of_claude_working() {
        let mut e = Engine::new(settings("codex_dirs = ~/.codex\n"));
        let (claude, cx) = (PathBuf::from("/h/.claude"), PathBuf::from("/h/.codex"));
        let work = |e: &Engine, now| e.status(now).claude_work_at;
        assert_eq!(work(&e, T0), None, "nothing seen yet");

        // Without hooks: usage is the only sign. A first reading has nothing
        // to compare with.
        e.on_poll_results(T0, vec![(claude.clone(), Ok(reading(10)))]);
        assert_eq!(work(&e, T0), None);
        e.on_poll_results(T0 + 300, vec![(claude.clone(), Ok(reading(10)))]);
        assert_eq!(work(&e, T0 + 300), None, "the same number is no work");
        e.on_poll_results(T0 + 600, vec![(claude.clone(), Ok(reading(12)))]);
        assert_eq!(work(&e, T0 + 600), Some(T0 + 600), "a rise on a real poll");
        // A failed poll, and the heartbeat replays between polls.
        e.on_poll_results(T0 + 900, vec![(claude.clone(), Err(UsageError::Timeout))]);
        assert_eq!(write(&mut e, T0 + 960).unwrap().payload.rp, Some(1));
        assert_eq!(work(&e, T0 + 960), Some(T0 + 600), "neither moves it");
        // A reset is a drop; usage after it is a rise again.
        e.on_poll_results(T0 + 1200, vec![(claude.clone(), Ok(reading(0)))]);
        assert_eq!(work(&e, T0 + 1200), Some(T0 + 600));
        e.on_poll_results(T0 + 1500, vec![(claude.clone(), Ok(reading(1)))]);
        assert_eq!(work(&e, T0 + 1500), Some(T0 + 1500));
        // Codex usage isn't Claude's.
        e.on_codex_results(T0 + 1600, vec![(cx.clone(), codex_ok(30))]);
        e.on_codex_results(T0 + 2200, vec![(cx, codex_ok(40))]);
        assert_eq!(work(&e, T0 + 2200), Some(T0 + 1500));

        // With hooks: a prompt, then tools, then a Stop. A running turn is
        // work as of now, so the value moves for as long as it runs.
        e.on_hook_event(&ev(T0 + 3000, "UserPromptSubmit"), T0 + 3000);
        assert_eq!(work(&e, T0 + 3001), Some(T0 + 3001), "a turn is running");
        e.on_hook_event(&ev(T0 + 3100, "PostToolUse"), T0 + 3100);
        assert_eq!(work(&e, T0 + 3400), Some(T0 + 3400), "a long tool call is still a running turn");
        let quiet = T0 + 3100 + crate::events::BACK_AFTER_SECS;
        assert_eq!(work(&e, quiet), Some(T0 + 3100), "until the engine's own rule says it isn't");
        e.on_hook_event(&ev(T0 + 3500, "Stop"), T0 + 3500);
        assert_eq!(work(&e, T0 + 3600), Some(T0 + 3100), "stopped: the last prompt or tool event stands");
    }

    // The probe's own messages are usage too: a point of a rise for each
    // probe sent since the last reading may be theirs, so an idle account's
    // meter ticking over on probes alone isn't taken for work, however long
    // it goes on. A meter that now measures something else is no rise
    // either.
    #[test]
    fn a_rise_the_probes_explain_is_no_sign_of_work() {
        use crate::usage::SessionLimit;
        let a = PathBuf::from("/h/.claude");
        let probed = |result: Result<UsageReading, UsageError>| {
            let run = if result.is_ok() { probe::ProbeRun::Answered } else { probe::ProbeRun::Missed };
            probe::Polled { result, idle: false, probe: run, idle_miss: None }
        };
        let work = |e: &Engine, now| e.status(now).claude_work_at;
        let mut e = Engine::new(settings(""));
        e.on_poll_results(T0, vec![(a.clone(), Ok(reading(10)))]);
        // Idle for the whole 5-hour window, probed every 5 minutes, and
        // every probe ticks the meter over: 60 points, and no work.
        for i in 1..=60 {
            let now = T0 + 300 * i64::from(i);
            e.on_poll_results(now, vec![(a.clone(), probed(Ok(reading(10 + i))))]);
            assert_eq!(work(&e, now), None, "after {i} probes");
        }
        // Two points between two probes is more than one probe's.
        e.on_poll_results(T0 + 20_000, vec![(a.clone(), probed(Ok(reading(72))))]);
        assert_eq!(work(&e, T0 + 20_000), Some(T0 + 20_000));
        // A probe that missed sent its message too: with the next one that
        // is two points allowed, and a third is work.
        e.on_poll_results(T0 + 20_300, vec![(a.clone(), probed(Err(UsageError::Timeout)))]);
        e.on_poll_results(T0 + 20_600, vec![(a.clone(), probed(Ok(reading(74))))]);
        assert_eq!(work(&e, T0 + 20_600), Some(T0 + 20_000));
        e.on_poll_results(T0 + 20_900, vec![(a.clone(), probed(Err(UsageError::Timeout)))]);
        e.on_poll_results(T0 + 21_200, vec![(a.clone(), probed(Ok(reading(77))))]);
        assert_eq!(work(&e, T0 + 21_200), Some(T0 + 21_200));
        // With no probe in between (the idle source answered), one point
        // is work.
        e.on_poll_results(T0 + 21_500, vec![(a.clone(), Ok(reading(78)))]);
        assert_eq!(work(&e, T0 + 21_500), Some(T0 + 21_500));

        // A meter that now measures the week (the account turned out to
        // have no 5-hour limit): the session's 0 → the week's 48 is no rise,
        // 48 → 49 is.
        let week = |pct| UsageReading { week: Some(Window { pct, resets_at: None }), ..Default::default() };
        let ultra = |pct| UsageReading { session_limit: SessionLimit::Absent, ..week(pct) };
        let mut e = Engine::new(settings(""));
        e.on_poll_results(T0, vec![(a.clone(), Ok(week(48)))]);
        e.on_poll_results(T0 + 300, vec![(a.clone(), Ok(ultra(48)))]);
        assert_eq!(work(&e, T0 + 300), None);
        e.on_poll_results(T0 + 600, vec![(a.clone(), Ok(ultra(49)))]);
        assert_eq!(work(&e, T0 + 600), Some(T0 + 600));
    }

    // A Codex account polls on its own track (never in the Claude plan),
    // is shown once its own meter rises (Claude comes first before that,
    // whatever the %), and goes out with `pv`.
    #[test]
    fn codex_account_joins_the_selector() {
        let mut e = Engine::new(settings("codex_dirs = ~/.codex\n"));
        let (claude, cx) = (PathBuf::from("/h/.claude"), PathBuf::from("/h/.codex"));
        assert_eq!(e.begin_poll(T0).unwrap().accounts, vec![claude.clone()], "Claude's plan is Claude's");
        assert_eq!(e.begin_codex_poll(T0), Some(vec![cx.clone()]));
        assert!(!e.status(T0).polling, "nothing shown yet");
        e.on_poll_results(T0, vec![(claude.clone(), Ok(reading(10)))]);
        e.on_codex_results(T0 + 1, vec![(cx.clone(), codex_ok(30))]);
        assert_eq!(e.status(T0 + 1).active_account, Some(claude.clone()), "Claude until Codex rises");
        assert_eq!(write(&mut e, T0 + 1).unwrap().payload.pv, None);
        // Not shown: every 10 minutes.
        assert_eq!(e.begin_codex_poll(T0 + 300), None);
        assert_eq!(e.begin_codex_poll(T0 + 601), Some(vec![cx.clone()]));
        assert!(!e.status(T0 + 601).polling, "the shown account (Claude) isn't the one polled");
        e.on_codex_results(T0 + 602, vec![(cx.clone(), codex_ok(31))]);
        assert_eq!(e.status(T0 + 602).active_account, Some(cx.clone()), "Codex rose");
        let w = write(&mut e, T0 + 602).unwrap();
        assert_eq!(w.kind, WriteKind::Poll);
        assert_eq!(
            (w.payload.acct.as_deref(), w.payload.pv.as_deref(), w.payload.w, w.payload.rc),
            (Some("week"), Some("codex"), Some(31), Some(2))
        );
        assert_eq!((w.payload.wf, w.payload.fc), (None, None), "Fable is Claude's: no strip, no colour");
        assert!(w.payload.th.is_some(), "the palette still goes");
        // Claude's meter moves: back to Claude, and no `pv`; the Fable
        // colour rides with Claude's numbers again.
        e.on_poll_results(T0 + 700, vec![(claude.clone(), Ok(reading(12)))]);
        assert_eq!(e.status(T0 + 700).active_account, Some(claude.clone()));
        let w = write(&mut e, T0 + 700).unwrap();
        assert_eq!(w.payload.pv, None);
        assert!(w.payload.fc.is_some());
        // Codex moves: Codex again; shown, it polls every 5 minutes, and a
        // refresh waits out the 2-minute gap.
        assert_eq!(e.begin_codex_poll(T0 + 1202), Some(vec![cx.clone()]));
        e.on_codex_results(T0 + 1202, vec![(cx.clone(), codex_ok(32))]);
        assert_eq!(e.status(T0 + 1202).active_account, Some(cx.clone()));
        assert_eq!(e.begin_codex_poll(T0 + 1202 + 299), None);
        e.request_refresh(T0 + 1250);
        assert_eq!(e.begin_codex_poll(T0 + 1300), None, "the gap");
        assert_eq!(e.begin_codex_poll(T0 + 1322), Some(vec![cx]));
    }

    // Two Claude accounts: `~/.claude` and `~/b`.
    const TWO: &str = "config_dirs = ~/.claude, ~/b\n";

    fn two() -> (PathBuf, PathBuf) {
        (PathBuf::from("/h/.claude"), PathBuf::from("/h/b"))
    }

    // An account picked for the device stays on it whatever
    // the other accounts' meters do. The switch goes out at once as a
    // replay (numbers read earlier aren't a new reading), and going back to
    // automatic picks up from the latest rise.
    #[test]
    fn a_chosen_account_holds_the_device() {
        let auto = "codex_dirs = ~/.codex\n";
        let chosen = "codex_dirs = ~/.codex\ndevice_account = ~/.claude\n";
        let mut e = Engine::new(settings(auto));
        let (claude, cx) = (PathBuf::from("/h/.claude"), PathBuf::from("/h/.codex"));
        e.on_poll_results(T0, vec![(claude.clone(), Ok(reading(10)))]);
        e.on_codex_results(T0, vec![(cx.clone(), codex_ok(30))]);
        e.on_codex_results(T0 + 600, vec![(cx.clone(), codex_ok(31))]);
        assert_eq!(e.status(T0 + 600).active_account, Some(cx.clone()), "Codex rose");
        write(&mut e, T0 + 600).unwrap();

        e.update_settings(settings(chosen));
        assert_eq!(e.status(T0 + 601).active_account, Some(claude.clone()));
        let w = write(&mut e, T0 + 601).unwrap();
        assert_eq!(
            (w.kind, w.payload.rp, w.payload.pv.as_deref(), w.payload.s),
            (WriteKind::Event, Some(1), None, Some(10)),
            "Claude's last numbers, as a replay"
        );
        assert_eq!(
            (w.payload.an.as_deref(), w.payload.al),
            (Some("/h/.claude"), None),
            "named (chosen, so no \"Auto:\"), so the board shows and tells it apart"
        );
        assert!(write(&mut e, T0 + 602).is_none(), "once");

        // Codex keeps rising: Claude stays, and only Claude's own poll is
        // a real one.
        e.on_codex_results(T0 + 1200, vec![(cx.clone(), codex_ok(35))]);
        assert_eq!(e.status(T0 + 1200).active_account, Some(claude.clone()));
        let w = write(&mut e, T0 + 1200).unwrap();
        assert_eq!((w.kind, w.payload.pv), (WriteKind::Heartbeat, None));
        e.on_poll_results(T0 + 1300, vec![(claude.clone(), Ok(reading(10)))]);
        assert_eq!(write(&mut e, T0 + 1300).unwrap().kind, WriteKind::Poll);

        e.update_settings(settings(auto));
        assert_eq!(e.status(T0 + 1301).active_account, Some(cx.clone()), "Codex rose last");
        let w = write(&mut e, T0 + 1301).unwrap();
        assert_eq!((w.kind, w.payload.rp, w.payload.pv.as_deref()), (WriteKind::Event, Some(1), Some("codex")));
        assert_eq!((w.payload.an.as_deref(), w.payload.al), (Some("/h/.codex"), Some(1)), "the most recent one");
    }

    // A chosen account that can't be read (not yet, signed out, failing,
    // not listed) leaves the automatic choice on the device, and takes the
    // device back once it reads. A miss or two isn't enough: every move
    // between accounts is a jump in the device's rate math.
    #[test]
    fn a_chosen_account_that_cant_be_read_falls_back() {
        let (claude, cx) = (PathBuf::from("/h/.claude"), PathBuf::from("/h/.codex"));
        let mut e = Engine::new(settings("codex_dirs = ~/.codex\ndevice_account = ~/.codex\n"));
        e.on_poll_results(T0, vec![(claude.clone(), Ok(reading(10)))]);
        assert_eq!(e.status(T0).active_account, Some(claude.clone()), "Codex not read yet");
        assert_eq!(write(&mut e, T0).unwrap().kind, WriteKind::Poll);
        e.on_codex_results(T0 + 5, vec![(cx.clone(), codex_ok(30))]);
        assert_eq!(e.status(T0 + 5).active_account, Some(cx.clone()), "its first reading takes the device");
        let w = write(&mut e, T0 + 5).unwrap();
        assert_eq!((w.kind, w.payload.pv.as_deref()), (WriteKind::Poll, Some("codex")));
        // A dead Codex sign-in drops its reading: Claude's numbers, right
        // away and as a replay.
        e.on_codex_results(T0 + 300, vec![(cx.clone(), Err::<UsageReading, _>(UsageError::TokenExpired).into())]);
        assert_eq!(e.status(T0 + 300).active_account, Some(claude.clone()));
        let w = write(&mut e, T0 + 300).unwrap();
        assert_eq!((w.kind, w.payload.rp, w.payload.pv), (WriteKind::Event, Some(1), None));

        // A Claude account keeps its last reading when it misses: it holds
        // the device through two misses and hands it over at the third.
        // `~/b/` is the listed `~/b`.
        let (a, b) = two();
        let mut e = Engine::new(settings(&format!("{TWO}device_account = ~/b/\n")));
        e.on_poll_results(T0, vec![(a.clone(), Ok(reading(10))), (b.clone(), Ok(reading(5)))]);
        assert_eq!(e.status(T0).active_account, Some(b.clone()));
        write(&mut e, T0).unwrap();
        for t in [T0 + 200, T0 + 320] {
            e.on_poll_results(t, vec![(b.clone(), Err(UsageError::NotLoggedIn("x".into())))]);
            assert_eq!(e.status(t).active_account, Some(b.clone()));
        }
        e.on_poll_results(T0 + 440, vec![(b.clone(), Err(UsageError::NotLoggedIn("x".into())))]);
        assert_eq!(e.status(T0 + 440).active_account, Some(a.clone()));
        let w = write(&mut e, T0 + 440).unwrap();
        assert_eq!((w.kind, w.payload.rp, w.payload.s), (WriteKind::Event, Some(1), Some(10)));
        e.on_poll_results(T0 + 600, vec![(b.clone(), Ok(reading(6)))]);
        assert_eq!(e.status(T0 + 600).active_account, Some(b));
        assert_eq!(write(&mut e, T0 + 600).unwrap().kind, WriteKind::Poll);

        // A folder that isn't an account is ignored.
        let mut e = Engine::new(settings("device_account = ~/elsewhere\n"));
        e.on_poll_results(T0, vec![(claude.clone(), Ok(reading(10)))]);
        assert_eq!(e.status(T0).active_account, Some(claude));
    }

    // A chosen account that has missed three polls leaves the automatic
    // one on the device (and in the app) until it reads again. Stale by
    // age with a single miss, it stays: the app shows it stale, as the
    // device does.
    #[test]
    fn a_stale_chosen_account_waits_for_its_reading() {
        let (a, b) = two();
        let mut e = Engine::new(settings(TWO));
        e.on_poll_results(T0, vec![(a.clone(), Ok(reading(10))), (b.clone(), Ok(reading(5)))]);
        write(&mut e, T0).unwrap();
        for i in 1..=3 {
            e.on_poll_results(T0 + i, vec![(b.clone(), Err(UsageError::Timeout))]);
        }
        e.update_settings(settings(&format!("{TWO}device_account = ~/b\n")));
        assert_eq!(e.status(T0 + 10).active_account, Some(a.clone()));
        assert!(write(&mut e, T0 + 10).is_none(), "no switch");
        e.on_poll_results(T0 + 200, vec![(b.clone(), Ok(reading(5)))]);
        assert_eq!(e.status(T0 + 200).active_account, Some(b.clone()));
        assert_eq!(write(&mut e, T0 + 200).unwrap().kind, WriteKind::Poll);

        e.on_poll_results(T0 + 500, vec![(b.clone(), Err(UsageError::Timeout))]);
        let late = T0 + 200 + crate::usage::STALE_AFTER_SECS + 1;
        assert!(write(&mut e, late).is_none(), "stale: nothing goes out");
        assert_eq!((e.status(late).active_account, e.stale(late)), (Some(b.clone()), true));
        for i in 1..=2 {
            e.on_poll_results(late + i, vec![(b.clone(), Err(UsageError::Timeout))]);
        }
        assert_eq!(e.status(late + 2).active_account, Some(a));
        let w = write(&mut e, late + 3).unwrap();
        assert_eq!((w.kind, w.payload.rp, w.payload.s), (WriteKind::Event, Some(1), Some(10)));
    }

    // A switch to an account that's stale (here: back to automatic) still
    // goes out, once, so the device shows the account the app does; then
    // nothing, and the device goes stale on its own.
    #[test]
    fn a_switch_to_a_stale_account_goes_out_once() {
        let (a, b) = two();
        let mut e = Engine::new(settings(&format!("{TWO}device_account = ~/b\n")));
        e.on_poll_results(T0, vec![(a.clone(), Ok(reading(10))), (b.clone(), Ok(reading(5)))]);
        assert_eq!(write(&mut e, T0).unwrap().payload.s, Some(5));
        for i in 1..=3 {
            e.on_poll_results(T0 + i, vec![(a.clone(), Err(UsageError::Timeout))]);
        }
        e.update_settings(settings(TWO));
        assert_eq!(e.status(T0 + 10).active_account, Some(a));
        assert!(e.stale(T0 + 10));
        let w = write(&mut e, T0 + 10).unwrap();
        assert_eq!((w.kind, w.payload.rp, w.payload.s), (WriteKind::Event, Some(1), Some(10)));
        assert!(write(&mut e, T0 + 100).is_none());
    }

    // Removing the shown account moves the device to another one at once,
    // not at the next poll; a poll that was running then doesn't bring the
    // removed account back.
    #[test]
    fn removing_the_shown_account_switches_at_once() {
        let (a, b) = two();
        let mut e = Engine::new(settings(TWO));
        e.on_poll_results(T0, vec![(a.clone(), Ok(reading(10))), (b.clone(), Ok(reading(5)))]);
        write(&mut e, T0).unwrap();
        assert_eq!(e.status(T0).active_account, Some(a.clone()));
        e.update_settings(settings("config_dirs = ~/b\n"));
        assert_eq!(e.status(T0 + 1).active_account, Some(b.clone()));
        let w = write(&mut e, T0 + 1).unwrap();
        assert_eq!((w.kind, w.payload.rp, w.payload.s), (WriteKind::Event, Some(1), Some(5)));
        e.on_poll_results(T0 + 5, vec![(a.clone(), Ok(reading(31))), (b.clone(), Ok(reading(5)))]);
        assert_eq!(e.status(T0 + 5).active_account, Some(b.clone()));

        // The selector's pick removed while another account was chosen,
        // then automatic again: the remaining account, not the removed one.
        let mut e = Engine::new(settings(TWO));
        e.on_poll_results(T0, vec![(a.clone(), Ok(reading(10))), (b.clone(), Ok(reading(5)))]);
        e.update_settings(settings(&format!("{TWO}device_account = ~/b\n")));
        e.update_settings(settings("config_dirs = ~/b\ndevice_account = ~/b\n"));
        e.update_settings(settings("config_dirs = ~/b\n"));
        assert_eq!(e.status(T0 + 2).active_account, Some(b));
    }

    // A switch never sends numbers read before it as a poll: not a poll
    // still waiting for its write, nor a reconnect's resend of an account
    // the device hasn't had as a poll.
    #[test]
    fn a_switch_never_goes_out_as_a_poll() {
        let (a, b) = two();
        let chosen = format!("{TWO}device_account = ~/b\n");
        let mut e = Engine::new(settings(TWO));
        e.on_poll_results(T0, vec![(a.clone(), Ok(reading(10))), (b.clone(), Ok(reading(5)))]);
        // `a`'s poll write fails (it isn't marked written), then `b` is chosen.
        assert_eq!(e.next_write(T0, HostClock::default()).unwrap().kind, WriteKind::Poll);
        e.update_settings(settings(&chosen));
        let w = write(&mut e, T0 + 1).unwrap();
        assert_eq!((w.kind, w.payload.rp, w.payload.s), (WriteKind::Event, Some(1), Some(5)));
        // Chosen while the board is away: the reconnect sends a replay.
        e.update_settings(settings(TWO));
        assert_eq!(write(&mut e, T0 + 2).unwrap().payload.s, Some(10));
        e.update_settings(settings(&chosen));
        e.on_connected();
        let w = write(&mut e, T0 + 4).unwrap();
        assert_eq!((w.kind, w.payload.rp, w.payload.s), (WriteKind::Event, Some(1), Some(5)));

        // After the switch's replay, a reconnect before the chosen
        // account's next poll replays again; once it has polled, a
        // reconnect resends it as a poll.
        let mut e = Engine::new(settings(TWO));
        e.on_poll_results(T0, vec![(a.clone(), Ok(reading(10))), (b.clone(), Ok(reading(5)))]);
        assert_eq!(write(&mut e, T0).unwrap().kind, WriteKind::Poll);
        e.update_settings(settings(&chosen));
        assert_eq!(write(&mut e, T0 + 1).unwrap().kind, WriteKind::Event);
        e.on_connected();
        let w = write(&mut e, T0 + 2).unwrap();
        assert_eq!((w.kind, w.payload.rp, w.payload.s), (WriteKind::Event, Some(1), Some(5)));
        e.on_poll_results(T0 + 200, vec![(b.clone(), Ok(reading(6)))]);
        assert_eq!(write(&mut e, T0 + 200).unwrap().kind, WriteKind::Poll);
        e.on_connected();
        assert_eq!(write(&mut e, T0 + 201).unwrap().kind, WriteKind::Poll);
    }

    // With one account nothing is named, so a chosen account going stale
    // sends nothing: the device shows stale as ever.
    #[test]
    fn one_account_going_stale_sends_nothing() {
        let claude = PathBuf::from("/h/.claude");
        let mut e = Engine::new(settings("device_account = ~/.claude\n"));
        e.on_poll_results(T0, vec![(claude.clone(), Ok(reading(10)))]);
        let w = write(&mut e, T0).unwrap();
        assert_eq!((w.payload.an, w.payload.al), (None, None), "one account: no name");
        for i in 1..=3 {
            e.on_poll_results(T0 + i, vec![(claude.clone(), Err(UsageError::Timeout))]);
        }
        assert!(e.stale(T0 + 10));
        assert!(write(&mut e, T0 + 10).is_none());
        assert_eq!(e.next_device_account(T0), None, "the button does nothing");
    }

    // Choosing the account the selector already shows changes only `al`:
    // that goes out at once as a replay, so the device names it, and so
    // does going back. Not while the numbers are stale: any ok write would
    // keep the device from showing them stale.
    #[test]
    fn a_change_of_mode_alone_goes_out_at_once() {
        let (claude, cx) = (PathBuf::from("/h/.claude"), PathBuf::from("/h/.codex"));
        let auto = "codex_dirs = ~/.codex\n";
        let mut e = Engine::new(settings(auto));
        e.on_poll_results(T0, vec![(claude.clone(), Ok(reading(10)))]);
        e.on_codex_results(T0, vec![(cx, codex_ok(30))]);
        let w = write(&mut e, T0).unwrap();
        assert_eq!((w.payload.an.as_deref(), w.payload.al), (Some("/h/.claude"), Some(1)));
        e.update_settings(settings("codex_dirs = ~/.codex\ndevice_account = ~/.claude\n"));
        let w = write(&mut e, T0 + 1).expect("a write at once");
        assert_eq!(
            (w.kind, w.payload.rp, w.payload.an.as_deref(), w.payload.al),
            (WriteKind::Event, Some(1), Some("/h/.claude"), None)
        );
        assert!(write(&mut e, T0 + 2).is_none(), "once");
        e.update_settings(settings(auto));
        let w = write(&mut e, T0 + 3).expect("and back");
        assert_eq!((w.payload.an.as_deref(), w.payload.al), (Some("/h/.claude"), Some(1)));
        // A chosen account that stops reading hands over to the selector's
        // pick: the same account, now "Auto:", and stale by then, so the
        // device is left to show it stale. It reads again as the chosen one.
        e.update_settings(settings("codex_dirs = ~/.codex\ndevice_account = ~/.claude\n"));
        write(&mut e, T0 + 4).unwrap();
        for i in 1..=3 {
            e.on_poll_results(T0 + 4 + i, vec![(claude.clone(), Err(UsageError::Timeout))]);
        }
        assert!(e.stale(T0 + 10));
        assert!(write(&mut e, T0 + 10).is_none(), "nothing while stale");
        e.on_poll_results(T0 + 200, vec![(claude.clone(), Ok(reading(12)))]);
        let w = write(&mut e, T0 + 200).unwrap();
        assert_eq!((w.kind, w.payload.al), (WriteKind::Poll, None));
        assert!(write(&mut e, T0 + 201).is_none(), "and nothing more");
    }

    // The same while the numbers are stale by age (a miss, then 20 minutes
    // with no answer: the account still reads), from a choice in the app:
    // nothing goes out until the next poll, which carries the new `al`.
    #[test]
    fn a_change_of_mode_alone_waits_while_stale() {
        let (claude, cx) = (PathBuf::from("/h/.claude"), PathBuf::from("/h/.codex"));
        let mut e = Engine::new(settings("codex_dirs = ~/.codex\n"));
        e.on_poll_results(T0, vec![(claude.clone(), Ok(reading(10)))]);
        e.on_codex_results(T0, vec![(cx.clone(), codex_ok(30))]);
        assert_eq!(write(&mut e, T0).unwrap().payload.al, Some(1));
        assert_eq!(e.next_device_account(T0), Some(Some(claude.clone())), "live: dropping \"Auto:\" counts");
        e.on_poll_results(T0 + 60, vec![(claude.clone(), Err(UsageError::Timeout))]);
        let late = T0 + crate::usage::STALE_AFTER_SECS + 1;
        assert!(e.stale(late));
        // The board's button, now: `al` alone wouldn't reach the device, so
        // a press goes on to the other account.
        assert_eq!(e.next_device_account(late), Some(Some(cx.clone())), "stale: another account");
        e.update_settings(settings("codex_dirs = ~/.codex\ndevice_account = ~/.claude\n"));
        assert_eq!(e.status(late).active_account, Some(claude.clone()), "still readable, so chosen");
        assert!(write(&mut e, late).is_none(), "nothing while stale");
        e.on_poll_results(late + 10, vec![(claude, Ok(reading(11)))]);
        let w = write(&mut e, late + 10).unwrap();
        assert_eq!((w.kind, w.payload.an.as_deref(), w.payload.al), (WriteKind::Poll, Some("/h/.claude"), None));
    }

    // The board's "Next account" button: the most recent account, then
    // each account, round again. Choosing the account the most recent one
    // shows still counts (the board drops "Auto:"); an account that can't be
    // read is passed over. With nothing else to show it does nothing.
    #[test]
    fn next_account_cycles_through_every_choice() {
        let (claude, cx) = (PathBuf::from("/h/.claude"), PathBuf::from("/h/.codex"));
        let auto = "codex_dirs = ~/.codex\n";
        let mut e = Engine::new(settings(auto));
        e.on_poll_results(T0, vec![(claude.clone(), Ok(reading(10)))]);
        e.on_codex_results(T0, vec![(cx.clone(), codex_ok(30))]);
        assert_eq!(e.status(T0).active_account, Some(claude.clone()), "Claude first, Codex hasn't risen");
        assert_eq!(e.next_device_account(T0), Some(Some(claude.clone())), "Auto: ~/.claude -> ~/.claude");
        e.update_settings(settings("codex_dirs = ~/.codex\ndevice_account = ~/.claude\n"));
        assert_eq!(e.next_device_account(T0), Some(Some(cx.clone())));
        e.update_settings(settings("codex_dirs = ~/.codex\ndevice_account = ~/.codex\n"));
        assert_eq!(e.next_device_account(T0), Some(None), "round to the most recent account");
        // Codex signed out: Auto and ~/.claude alternate.
        e.update_settings(settings("codex_dirs = ~/.codex\ndevice_account = ~/.claude\n"));
        e.on_codex_results(T0 + 300, vec![(cx, Err::<UsageReading, _>(UsageError::TokenExpired).into())]);
        assert_eq!(e.next_device_account(T0), Some(None), "~/.codex passed over");
        // ~/.claude can't be read either: nothing else to show.
        for i in 1..=3 {
            e.on_poll_results(T0 + 300 + i, vec![(claude.clone(), Err(UsageError::Timeout))]);
        }
        e.update_settings(settings(auto));
        assert_eq!(e.next_device_account(T0), None);
        // One account: nothing to choose.
        let mut e = Engine::new(settings(""));
        e.on_poll_results(T0, vec![(claude, Ok(reading(10)))]);
        assert_eq!(e.next_device_account(T0), None);
    }

    // Another Claude account's numbers start the mood over, as on the
    // device a meter that measures something else does: a jump between
    // accounts isn't usage.
    #[test]
    fn another_claude_account_starts_the_mood_over() {
        let (a, b) = two();
        let mut e = Engine::new(settings(TWO));
        e.on_poll_results(T0, vec![(a.clone(), Ok(reading(5))), (b.clone(), Ok(reading(62)))]);
        e.on_poll_results(T0 + 300, vec![(a.clone(), Ok(reading(8)))]);
        assert_eq!(e.status(T0 + 300).active_account, Some(a), "a rose");
        e.update_settings(settings(&format!("{TWO}device_account = ~/b\n")));
        write(&mut e, T0 + 301).unwrap();
        e.on_poll_results(T0 + 600, vec![(b.clone(), Ok(reading(62)))]);
        assert_eq!(e.status(T0 + 600).active_account, Some(b));
        assert_eq!(e.status(T0 + 600).mood, Some(Mood::Idle), "not 8 % to 62 % in five minutes");
    }

    // With no account chosen, fresh numbers still go out as a poll: after
    // a "no data" stretch (the device then shows no account's numbers), and
    // for an automatic switch made while the board was away.
    #[test]
    fn fresh_numbers_after_no_data_or_a_reconnect_are_a_poll() {
        let (claude, cx) = (PathBuf::from("/h/.claude"), PathBuf::from("/h/.codex"));
        let mut e = Engine::new(settings("codex_dirs = ~/.codex\n"));
        e.on_poll_results(T0, vec![(claude.clone(), Ok(reading(40)))]);
        write(&mut e, T0).unwrap();
        e.on_codex_results(T0, vec![(cx.clone(), codex_ok(30))]);
        e.on_codex_results(T0 + 600, vec![(cx.clone(), codex_ok(31))]);
        assert_eq!(e.status(T0 + 600).active_account, Some(cx.clone()));
        write(&mut e, T0 + 600).unwrap();
        e.on_poll_results(T0 + 700, vec![(claude.clone(), Err(UsageError::NotLoggedIn("x".into())))]);
        let _ = write(&mut e, T0 + 700);
        e.on_codex_results(T0 + 900, vec![(cx, Err::<UsageReading, _>(UsageError::TokenExpired).into())]);
        assert_eq!(write(&mut e, T0 + 900).unwrap().kind, WriteKind::NoData);
        e.on_poll_results(T0 + 1000, vec![(claude, Ok(reading(3)))]);
        let w = write(&mut e, T0 + 1000).unwrap();
        assert_eq!((w.kind, w.payload.rp, w.payload.s), (WriteKind::Poll, None, Some(3)));

        let (a, b) = two();
        let mut e = Engine::new(settings(TWO));
        e.on_poll_results(T0, vec![(a.clone(), Ok(reading(10))), (b.clone(), Ok(reading(5)))]);
        assert_eq!(write(&mut e, T0).unwrap().kind, WriteKind::Poll);
        e.on_poll_results(T0 + 300, vec![(a, Ok(reading(10))), (b.clone(), Ok(reading(8)))]);
        assert_eq!(e.status(T0 + 300).active_account, Some(b), "b rose while the board was away");
        e.on_connected();
        assert_eq!(write(&mut e, T0 + 310).unwrap().kind, WriteKind::Poll);
    }

    // With no Codex home, nothing changes: no Codex poll, no `pv`.
    #[test]
    fn no_codex_home_no_codex() {
        let mut e = Engine::new(settings(""));
        assert_eq!(e.begin_codex_poll(T0), None);
        e.on_poll_results(T0, vec![(PathBuf::from("/h/.claude"), Ok(reading(10)))]);
        assert_eq!(write(&mut e, T0).unwrap().payload.pv, None);
    }

    // Claude signed out but Codex reading: the device shows Codex, not
    // "no data"; both signed out is no data. Codex numbers never reach
    // the mood, which follows Claude like the device's rate math.
    #[test]
    fn codex_and_no_data() {
        let mut e = Engine::new(settings("codex_dirs = ~/.codex\n"));
        let (claude, cx) = (PathBuf::from("/h/.claude"), PathBuf::from("/h/.codex"));
        e.on_poll_results(T0, vec![(claude.clone(), Err(UsageError::NotLoggedIn("x".into())))]);
        e.on_codex_results(T0, vec![(cx.clone(), codex_ok(30))]);
        let w = write(&mut e, T0).unwrap();
        assert_eq!((w.kind, w.payload.pv.as_deref()), (WriteKind::Poll, Some("codex")));
        e.on_codex_results(T0 + 600, vec![(cx.clone(), codex_ok(90))]);
        assert_eq!(e.status(T0 + 600).mood, Some(Mood::Idle), "60 points of Codex isn't Claude activity");
        e.on_codex_results(
            T0 + 1200,
            vec![(cx.clone(), Err::<UsageReading, _>(UsageError::NotLoggedIn("x".into())).into())],
        );
        assert_eq!(write(&mut e, T0 + 1200).unwrap().kind, WriteKind::NoData);
        // An expired or refused Codex token is no data too, never its old
        // numbers kept on the device.
        for dead in [UsageError::TokenExpired, UsageError::TokenRejected] {
            let mut e = Engine::new(settings("codex_dirs = ~/.codex\n"));
            e.on_poll_results(T0, vec![(claude.clone(), Err(UsageError::NotLoggedIn("x".into())))]);
            e.on_codex_results(T0, vec![(cx.clone(), codex_ok(30))]);
            write(&mut e, T0).unwrap();
            e.on_codex_results(T0 + 300, vec![(cx.clone(), Err::<UsageReading, _>(dead).into())]);
            assert_eq!(e.status(T0 + 300).reading, None);
            assert_eq!(write(&mut e, T0 + 300).unwrap().kind, WriteKind::NoData);
        }
        // Nothing else to show (Claude blocked, no reading yet): the dead
        // token still ends in "no data", once, not frozen numbers.
        let mut e = Engine::new(settings("codex_dirs = ~/.codex\n"));
        e.on_poll_results(T0, vec![(claude.clone(), Err(UsageError::Throttled { retry_after_secs: Some(3600) }))]);
        e.on_codex_results(T0, vec![(cx.clone(), codex_ok(30))]);
        assert_eq!(write(&mut e, T0).unwrap().payload.pv.as_deref(), Some("codex"));
        e.on_codex_results(T0 + 300, vec![(cx.clone(), Err::<UsageReading, _>(UsageError::TokenExpired).into())]);
        assert!(!e.status(T0 + 300).logged_out, "Claude isn't signed out");
        assert_eq!(write(&mut e, T0 + 300).unwrap().kind, WriteKind::NoData);
        assert!(write(&mut e, T0 + 400).is_none(), "once");
        e.on_codex_results(T0 + 600, vec![(cx.clone(), codex_ok(31))]);
        assert_eq!(write(&mut e, T0 + 600).unwrap().kind, WriteKind::Poll, "back");
        // With Claude working, a dead Codex token hands the device back.
        let mut e = Engine::new(settings("codex_dirs = ~/.codex\n"));
        e.on_poll_results(T0, vec![(claude.clone(), Ok(reading(10)))]);
        e.on_codex_results(T0, vec![(cx.clone(), codex_ok(30))]);
        e.on_codex_results(T0 + 600, vec![(cx.clone(), codex_ok(31))]);
        assert_eq!(e.status(T0 + 600).active_account, Some(cx.clone()));
        e.on_codex_results(T0 + 900, vec![(cx, Err::<UsageReading, _>(UsageError::TokenRejected).into())]);
        assert_eq!(e.status(T0 + 900).active_account, Some(claude));
    }

    // A Codex 429 parks the account for its retry-after, is kept across a
    // restart, and reads as OpenAI's pause.
    #[test]
    fn codex_block_is_openais() {
        let mut e = Engine::new(settings("codex_dirs = ~/.codex\n"));
        let cx = PathBuf::from("/h/.codex");
        e.begin_codex_poll(T0);
        e.on_codex_results(T0, vec![(cx.clone(), codex_ok(30))]);
        e.begin_codex_poll(T0 + 300);
        let throttled = Err::<UsageReading, _>(UsageError::Throttled { retry_after_secs: Some(1800) });
        e.on_codex_results(T0 + 300, vec![(cx.clone(), throttled.into())]);
        assert_eq!(e.begin_codex_poll(T0 + 2000), None, "parked");
        assert!(e.status(T0 + 400).errors[0].message.starts_with("Usage paused by OpenAI until "));
        let blocks = e.blocks(T0 + 400);
        assert_eq!(blocks.get(&cx).map(|b| b.until), Some(T0 + 2100));
        let mut fresh = Engine::new(settings("codex_dirs = ~/.codex\n"));
        fresh.restore_blocks(&blocks, T0 + 500);
        assert_eq!(fresh.begin_codex_poll(T0 + 500), None, "restored");
        assert_eq!(fresh.begin_codex_poll(T0 + 2100), Some(vec![cx]));
    }
}
