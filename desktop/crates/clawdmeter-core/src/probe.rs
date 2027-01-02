//! Usage from one tiny message's rate-limit headers, and the rule for when
//! sending that message is allowed.
//!
//! `/usage` asks Claude Code's usage endpoint, which rate-limits per token
//! (a 429 blanks its limits for ~10 min). Every normal API response carries
//! the same numbers in its headers, and `claude -p --output-format
//! stream-json --verbose` prints them as a `rate_limit_event`:
//!
//! ```text
//! {"type":"rate_limit_event","rate_limit_info":{"status":"allowed",…,
//!  "isUsingOverage":false,"unifiedWindows":{
//!    "five_hour":{"utilization":0.32,"resetsAt":1791945600},
//!    "seven_day":{"utilization":0.2,"resetsAt":1792360800}}}}
//! ```
//!
//! Claude Code also reads a third window, `seven_day_overage_included` (the
//! `anthropic-ratelimit-unified-7d_oi-*` headers), which it calls the "Fable
//! limit"; it's read as Fable's weekly window when an answer carries it. A
//! Haiku answer usually doesn't, so a probe reading keeps the last known
//! model-scoped windows ([`carry_models`]).
//!
//! The probe ([`probe_command`]) sends one short Haiku message with no
//! tools, hooks, MCP servers, memory or saved session, from a fixed working
//! directory.
//!
//! **A message starts the 5-hour window when none is running**, and usage
//! monitoring must never do that. [`choose_source`] allows the probe only
//! while the account's window is known to be running: its last known reset
//! is still ahead (by [`PROBE_MARGIN_SECS`]), or the user's own prompt or
//! tool activity from that account started one after it. A window that
//! ended with no activity since needs no call at all: the session is not
//! started ([`not_started`]). Anything less certain goes to `/usage`, which
//! answers locally and starts nothing, on a slower cadence
//! ([`crate::cadence::Cadence::no_window`]). An account with no 5-hour limit
//! (verified Ultra) has no window to follow and never gets the probe.

use std::path::Path;
use std::process::Command;
use std::time::Duration;

use chrono::{DateTime, Utc};
use serde_json::Value;

use crate::usage::{self, AccountState, SessionLimit, UsageError, UsageReading, Window};

/// The session window's length.
pub const WINDOW_SECS: i64 = 5 * 3600;
/// How close to a window's end the probe stops: a message that lands after
/// the reset would start the next window. `/usage` covers the gap.
pub const PROBE_MARGIN_SECS: i64 = 5 * 60;
/// Consecutive probe misses after which a window inferred from activity
/// alone is left to the idle source ([`choose_source`]).
pub const PROBE_MISS_LIMIT: u32 = 3;
/// The message the probe sends.
pub const PROBE_PROMPT: &str = "Reply with just: ok";
/// Claude Code settings for the probe: none of the user's hooks (they would
/// feed our own events log), no auto memory.
pub const PROBE_SETTINGS: &str = r#"{"disableAllHooks":true,"autoMemoryEnabled":false}"#;

/// Where one account's next reading comes from.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Source {
    /// Send the probe message: the window is known to be running.
    Probe,
    /// Run `/usage` (no message; under the account's backoff).
    Usage,
    /// No call: the window ended and nothing started another. The reading
    /// is [`not_started`] of the last one.
    NotStarted(UsageReading),
}

/// The time after which the last reading no longer tells whether a window
/// is running: its session reset, or when it was read if no window was
/// running then. Activity after this started a window. `None` before the
/// first reading.
pub fn anchor(st: &AccountState) -> Option<i64> {
    let last = st.last.as_ref()?;
    let read = st.read_started_at.or(st.last_ok_at)?;
    let reset = last.session.as_ref().and_then(|w| w.resets_at).map(|t| t.timestamp());
    Some(reset.map_or(read, |r| r.max(read)))
}

/// Pick the source for one account at `now`. `unattributed` is the latest
/// prompt or tool activity that couldn't be tied to an account.
pub fn choose_source(st: &AccountState, unattributed: Option<i64>, now: i64) -> Source {
    let Some(last) = &st.last else { return Source::Usage };
    // Spend-capped accounts: the headers carry no spend cap. No 5-hour
    // limit: no window to follow, and the endpoint has the weekly numbers.
    if last.is_spend_only() || last.no_session_limit() {
        return Source::Usage;
    }
    let anchor = anchor(st).unwrap_or(now);
    if let Some(reset) = last.session.as_ref().and_then(|w| w.resets_at).map(|t| t.timestamp()) {
        if reset - now > PROBE_MARGIN_SECS {
            return Source::Probe;
        }
        if reset > now {
            return Source::Usage;
        }
    }
    // Signed out: a prompt reached nobody and started nothing, and someone may
    // have signed in again since. Only the idle source can tell without
    // sending a message.
    if matches!(st.last_error, Some(UsageError::NotLoggedIn(_))) {
        return Source::Usage;
    }
    if let Some(first) = st.first_activity {
        // That activity started a window; it runs WINDOW_SECS from there.
        // A probe that keeps missing on that inference alone stops: the
        // idle source answers instead.
        let probe = now < first + WINDOW_SECS - PROBE_MARGIN_SECS && st.probe_misses < PROBE_MISS_LIMIT;
        return if probe { Source::Probe } else { Source::Usage };
    }
    // The known window just ended and nothing here started another: show
    // it over at once. After that, `/usage` keeps watch (a window can start
    // on another computer, where no hook of ours runs).
    if last.window_started() && unattributed.is_none_or(|t| t <= anchor) {
        return Source::NotStarted(not_started(last, now));
    }
    Source::Usage
}

/// A weekly window as of `now`: back at 0 % with no reset once its reset has
/// passed.
fn rolled_over(w: &Window, now: i64) -> Window {
    if w.resets_at.is_some_and(|t| t.timestamp() <= now) {
        Window { pct: 0, resets_at: None }
    } else {
        w.clone()
    }
}

/// `last` with the session window over: not started, and any weekly window
/// whose reset has passed back at 0 % with no reset.
pub fn not_started(last: &UsageReading, now: i64) -> UsageReading {
    let reset = |w: &Window| rolled_over(w, now);
    UsageReading {
        session: None,
        week: last.week.as_ref().map(reset),
        models: last.models.iter().map(|(m, w)| (m.clone(), reset(w))).collect(),
        spend: last.spend.clone(),
        overage: false,
        session_limit: last.session_limit,
        ..Default::default()
    }
}

/// Give a probe reading the model-scoped weekly windows it lacks (the
/// headers rarely carry Fable's) from `last`, the account's previous
/// reading, rolled over like [`not_started`]'s. The idle sources list every
/// scoped window the account has, so only probe readings take this.
pub fn carry_models(r: &mut UsageReading, last: Option<&UsageReading>, now: i64) {
    for (m, w) in last.map(|l| l.models.as_slice()).unwrap_or_default() {
        if !r.models.iter().any(|(n, _)| n.eq_ignore_ascii_case(m)) {
            r.models.push((m.clone(), rolled_over(w, now)));
        }
    }
}

/// The probe for one account, run from `cwd` (a fixed directory, so Claude
/// Code keeps no per-project state for each place the app starts from).
pub fn probe_command(claude: &Path, config_dir: &Path, home: &Path, cwd: &Path) -> Command {
    let mut cmd = Command::new(claude);
    cmd.args([
        "-p",
        "--model",
        "haiku",
        "--output-format",
        "stream-json",
        "--verbose",
        "--no-session-persistence",
        "--strict-mcp-config",
        "--tools",
        "",
        "--settings",
        PROBE_SETTINGS,
        PROBE_PROMPT,
    ])
    .current_dir(cwd);
    usage::for_account(&mut cmd, config_dir, home);
    cmd
}

/// Read the last `rate_limit_event` with `unifiedWindows` out of the
/// probe's stream-json output.
pub fn parse_stream(stdout: &str) -> Result<UsageReading, UsageError> {
    let info = stdout
        .lines()
        .rev()
        .filter_map(|l| serde_json::from_str::<Value>(l.trim()).ok())
        .filter(|v| v.get("type").and_then(Value::as_str) == Some("rate_limit_event"))
        .filter_map(|v| v.get("rate_limit_info").cloned())
        .find(|i| i.get("unifiedWindows").is_some_and(Value::is_object));
    let Some(info) = info else {
        return Err(usage::classify_auth(stdout)
            .unwrap_or_else(|| UsageError::BadOutput("no rate_limit_event with unifiedWindows".into())));
    };
    let windows = &info["unifiedWindows"];
    let window = |key: &str| -> Option<Window> {
        let w = windows.get(key)?;
        let used = w.get("utilization")?.as_f64()?;
        let resets_at = w.get("resetsAt").and_then(Value::as_i64).and_then(|t| DateTime::<Utc>::from_timestamp(t, 0));
        Some(Window { pct: (used * 100.0).round().max(0.0) as u32, resets_at })
    };
    let reading = UsageReading {
        session: window("five_hour"),
        // A session window means the limit applies (`AccountState::record`
        // says so). Without one the answer can't say why (the window ended
        // as it was sent, or the account has no 5-hour limit any more):
        // [`poll`] asks the usage endpoint, which can tell.
        session_limit: SessionLimit::Unknown,
        week: window("seven_day"),
        models: window("seven_day_overage_included").map(|w| (usage::FABLE_MODEL.to_owned(), w)).into_iter().collect(),
        spend: None,
        overage: info.get("isUsingOverage").and_then(Value::as_bool).unwrap_or(false),
        ..Default::default()
    };
    if reading.session.is_none() && reading.week.is_none() {
        return Err(UsageError::BadOutput("rate_limit_event without five_hour or seven_day".into()));
    }
    Ok(reading)
}

/// Send the probe for one account (blocking) and parse it.
pub fn run_probe(
    claude: &Path,
    config_dir: &Path,
    home: &Path,
    cwd: &Path,
    timeout: Duration,
) -> Result<UsageReading, UsageError> {
    parse_stream(&usage::run_cli(probe_command(claude, config_dir, home, cwd), timeout)?)
}

/// What [`poll`] does, chosen by the engine.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Plan {
    /// The probe; on a miss, the idle source when `usage_fallback` (the
    /// account isn't backing off).
    Probe {
        /// Fall back to the idle source when the probe misses.
        usage_fallback: bool,
    },
    /// The idle source: the usage endpoint ([`crate::oauth`]), or
    /// `claude -p /usage` when no token is readable.
    Usage,
    /// This reading, no call ([`Source::NotStarted`]).
    Known(UsageReading),
}

/// `claude` pointed at a listed folder that doesn't exist would create it,
/// with Claude Code's state inside, so nothing runs there: the engine plans
/// the idle source for it ([`crate::Engine::set_missing_folders`]), and with
/// no token that reads as signed out. The endpoint can still answer from a
/// Keychain token (macOS keeps it apart from the folder). `~/.claude` is
/// exempt: the CLI runs it as its own default, with `CLAUDE_CONFIG_DIR` unset.
pub fn cli_may_run(config_dir: &Path, home: &Path) -> Result<(), UsageError> {
    if config_dir.is_dir() || config_dir == home.join(".claude") {
        Ok(())
    } else {
        Err(UsageError::NotLoggedIn(format!("{} doesn't exist", config_dir.display())))
    }
}

/// The idle source for one account: the usage endpoint with Claude Code's
/// token, else (no readable token) `claude -p /usage`. An expired or
/// refused token also goes to `/usage`: Claude Code renews its own sign-in
/// there, and `/usage` sends no message.
pub fn poll_idle(
    claude: Option<&Path>,
    config_dir: &Path,
    home: &Path,
    now: DateTime<Utc>,
) -> Result<UsageReading, UsageError> {
    match (crate::oauth::poll_endpoint(config_dir, home, now), claude) {
        (Some(Err(e @ (UsageError::TokenExpired | UsageError::TokenRejected))), Some(c)) => {
            if cli_may_run(config_dir, home).is_err() {
                // No `/usage` in a folder that isn't there: the endpoint's own
                // miss stands, so a refused token backs the account off.
                log::info!("{}: {e}; not asking claude /usage, the folder doesn't exist", config_dir.display());
                return Err(e);
            }
            log::info!("{}: {e}; asking claude /usage", config_dir.display());
            ask_cli(c, config_dir, home, now)
        }
        (Some(r), _) => r,
        (None, Some(c)) => {
            cli_may_run(config_dir, home)?;
            ask_cli(c, config_dir, home, now)
        }
        (None, None) => Err(UsageError::Spawn("no Claude Code sign-in or claude CLI found".into())),
    }
}

/// `claude -p /usage`, whose answer without limits doesn't say why. The
/// stored sign-in it leaves behind helps: a subscription whose token is still
/// expired wasn't renewed (offline), and one Claude Code emptied may not be
/// renewed any more, so the account needs `/login`. Anything else stays an
/// ordinary miss: a folder on Bedrock or an API key prints the same cost
/// summary as a signed-out one, and works.
fn ask_cli(claude: &Path, config_dir: &Path, home: &Path, now: DateTime<Utc>) -> Result<UsageReading, UsageError> {
    let answer = usage::poll_account(claude, config_dir, home, now);
    let Err(UsageError::NoUsageLines(text)) = &answer else { return answer };
    if text.contains("using your subscription") {
        let token = crate::oauth::read_token(config_dir, home, now.timestamp());
        if token.is_some_and(|t| t.expired(now.timestamp())) {
            return Err(UsageError::NotRenewed);
        }
    } else if crate::oauth::sign_in_emptied(config_dir, home) && !other_sign_in(config_dir) {
        return Err(UsageError::NotLoggedIn("Claude Code emptied the stored sign-in".into()));
    }
    answer
}

/// The folder's settings have Claude Code use something other than the stored
/// sign-in: a cloud provider, an API key or an `apiKeyHelper` (which empties
/// an old expired sign-in all the same).
fn other_sign_in(config_dir: &Path) -> bool {
    const ENV: [&str; 5] = [
        "CLAUDE_CODE_USE_BEDROCK",
        "CLAUDE_CODE_USE_VERTEX",
        "CLAUDE_CODE_USE_FOUNDRY",
        "ANTHROPIC_API_KEY",
        "ANTHROPIC_AUTH_TOKEN",
    ];
    std::fs::read_to_string(config_dir.join("settings.json"))
        .ok()
        .and_then(|t| serde_json::from_str::<Value>(&t).ok())
        .is_some_and(|s| s.get("apiKeyHelper").is_some() || ENV.iter().any(|k| s["env"].get(k).is_some()))
}

/// One account's poll outcome, with where it came from.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Polled {
    /// The reading, or the miss that ended the poll.
    pub result: Result<UsageReading, UsageError>,
    /// The result is the idle source's (the endpoint or `/usage`), whose
    /// misses back the account off.
    pub idle: bool,
    /// What the probe did (the idle source may have answered after it).
    pub probe: ProbeRun,
    /// The usage endpoint missed after the probe had answered (an answer
    /// without five_hour, see [`poll`]): `result` is the probe's reading,
    /// and the miss still backs the account off.
    pub idle_miss: Option<UsageError>,
}

/// What the probe did in one poll.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub enum ProbeRun {
    /// It didn't run.
    #[default]
    NotRun,
    /// It answered, even if the endpoint's reading replaced its own.
    Answered,
    /// It missed.
    Missed,
}

impl From<Result<UsageReading, UsageError>> for Polled {
    /// An idle-source result.
    fn from(result: Result<UsageReading, UsageError>) -> Self {
        Polled { result, idle: true, probe: ProbeRun::NotRun, idle_miss: None }
    }
}

/// A probe answer without five_hour, and the usage endpoint's answer after
/// it (`None`: no token to ask it with). The endpoint's reading replaces the
/// probe's; when it can't give one, the probe's stands and the miss rides
/// along.
fn after_week_only_probe(probe: UsageReading, endpoint: Option<Result<UsageReading, UsageError>>) -> Polled {
    let (result, idle, idle_miss) = match endpoint {
        Some(Ok(r)) => (Ok(r), true, None),
        Some(Err(e)) => (Ok(probe), false, Some(e)),
        None => (Ok(probe), false, None),
    };
    Polled { result, idle, probe: ProbeRun::Answered, idle_miss }
}

/// Read one account by `plan`. `cwd` is where the probe runs; without a
/// `claude` binary the probe can't run and the idle source answers.
pub fn poll(
    claude: Option<&Path>,
    config_dir: &Path,
    home: &Path,
    cwd: &Path,
    plan: &Plan,
    now: DateTime<Utc>,
) -> Polled {
    let probe = |result, probe| Polled { result, idle: false, probe, idle_miss: None };
    match (plan, claude) {
        (Plan::Known(r), _) => probe(Ok(r.clone()), ProbeRun::NotRun),
        (Plan::Usage, _) | (Plan::Probe { .. }, None) => poll_idle(claude, config_dir, home, now).into(),
        // The engine plans the idle source for a missing folder; one gone
        // since the plan (the daemon looks every few seconds) still gets no
        // probe, which would create it. The idle source answers instead,
        // unless the account is backing off: then nothing is asked.
        (Plan::Probe { usage_fallback }, Some(_)) if cli_may_run(config_dir, home).is_err() => {
            if *usage_fallback {
                poll_idle(claude, config_dir, home, now).into()
            } else {
                let gone = format!("{} doesn't exist", config_dir.display());
                probe(Err(UsageError::Spawn(gone)), ProbeRun::NotRun)
            }
        }
        (Plan::Probe { usage_fallback }, Some(c)) => match run_probe(c, config_dir, home, cwd, usage::CLI_TIMEOUT) {
            // No five_hour: the window just ended, or the account has no
            // 5-hour limit any more. Only the usage endpoint can tell, so ask
            // it when it may be asked; `/usage` drops the session line either
            // way, so it isn't asked. While the endpoint is backing off, has
            // no token to be asked with, or misses, the answer is kept as it
            // is (not started), which stops the probe until the next prompt;
            // the miss still backs the account off.
            Ok(r) if r.session.is_none() && *usage_fallback => {
                log::info!("{}: probe answer has no 5-hour window; asking the usage endpoint", config_dir.display());
                let endpoint = crate::oauth::poll_endpoint(config_dir, home, now);
                match &endpoint {
                    Some(Ok(_)) => {}
                    Some(Err(e)) => {
                        log::info!("{}: usage endpoint missed ({e}); keeping the probe's answer", config_dir.display());
                    }
                    None => log::info!(
                        "{}: no token for the usage endpoint; keeping the probe's answer",
                        config_dir.display()
                    ),
                }
                after_week_only_probe(r, endpoint)
            }
            Ok(r) => probe(Ok(r), ProbeRun::Answered),
            Err(e) if e.is_auth() || !usage_fallback => probe(Err(e), ProbeRun::Missed),
            Err(e) => {
                log::info!("{}: probe missed ({e}); asking the usage endpoint", config_dir.display());
                Polled { probe: ProbeRun::Missed, ..poll_idle(claude, config_dir, home, now).into() }
            }
        },
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    // An expired token goes to `claude -p /usage` (a stand-in script here),
    // which renews it; without a CLI the expiry is reported. A listed folder
    // that doesn't exist runs neither the CLI nor the probe (they would
    // create it): with no token it reads as signed out. The folder isn't
    // `<home>/.claude`, whose Keychain entry is the real default one on macOS.
    #[cfg(unix)]
    #[test]
    fn expired_token_asks_the_cli() {
        use std::os::unix::fs::PermissionsExt;
        let dir = std::env::temp_dir().join(format!("cm-idle-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        let cfg = dir.join("cfg");
        std::fs::create_dir_all(&cfg).unwrap();
        std::fs::write(cfg.join(".credentials.json"), r#"{"claudeAiOauth":{"accessToken":"t","expiresAt":1000}}"#)
            .unwrap();
        let fixture = Path::new(env!("CARGO_MANIFEST_DIR")).join("tests/fixtures/pro.json");
        let fake = dir.join("claude");
        std::fs::write(&fake, format!("#!/bin/sh\ncat '{}'\n", fixture.display())).unwrap();
        std::fs::set_permissions(&fake, std::fs::Permissions::from_mode(0o755)).unwrap();
        let now = Utc::now();
        assert_eq!(poll_idle(None, &cfg, &dir, now), Err(UsageError::TokenExpired));
        assert!(poll_idle(Some(&fake), &cfg, &dir, now).is_ok());
        let missing = dir.join("never-signed-in");
        assert!(matches!(poll_idle(Some(&fake), &missing, &dir, now), Err(UsageError::NotLoggedIn(_))));
        let probed = poll(Some(&fake), &missing, &dir, &dir, &Plan::Probe { usage_fallback: true }, now);
        assert!(probed.idle && matches!(probed.result, Err(UsageError::NotLoggedIn(_))), "{probed:?}");
        assert!(!missing.exists());
        let _ = std::fs::remove_dir_all(&dir);
    }

    // `/usage` without limits, with stand-ins for what Claude Code 2.1.354
    // does. A refused renewal empties the stored sign-in and prints the cost
    // summary; unreachable, it leaves the token as it is and prints only the
    // header.
    #[cfg(unix)]
    #[test]
    fn a_sign_in_claude_code_couldnt_renew() {
        use std::os::unix::fs::PermissionsExt;
        let dir = std::env::temp_dir().join(format!("cm-signed-out-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        let cfg = dir.join("cfg");
        std::fs::create_dir_all(&cfg).unwrap();
        let (creds, settings) = (cfg.join(".credentials.json"), cfg.join("settings.json"));
        let fake = dir.join("claude");
        let now = Utc::now();
        const EXPIRED: &str = r#"{"claudeAiOauth":{"accessToken":"t","expiresAt":1000}}"#;
        const EMPTIED: &str = r#"{"claudeAiOauth":{"accessToken":"","refreshToken":"","expiresAt":0}}"#;
        const HEADER: &str = "You are currently using your subscription to power your Claude Code usage";
        const COST: &str = "Estimated cost:        $0.0000\nTotal duration (API):  0s";
        // One poll of a sign-in that `claude` leaves as `after`, printing `result`.
        let ask = |before: Option<&str>, after: Option<&str>, result: &str| {
            let _ = std::fs::remove_file(&creds);
            if let Some(b) = before {
                std::fs::write(&creds, b).unwrap();
            }
            let store = after.map(|a| format!("printf '%s' '{a}' > '{}'\n", creds.display())).unwrap_or_default();
            let out = serde_json::json!({"is_error": false, "result": result});
            std::fs::write(&fake, format!("#!/bin/sh\n{store}cat <<'END'\n{out}\nEND\n")).unwrap();
            std::fs::set_permissions(&fake, std::fs::Permissions::from_mode(0o755)).unwrap();
            poll_idle(Some(&fake), &cfg, &dir, now).unwrap_err()
        };
        let ordinary = |e: UsageError| assert!(matches!(e, UsageError::NoUsageLines(_)), "{e:?}");
        // Refused now, and refused earlier.
        for (before, after) in [(EXPIRED, Some(EMPTIED)), (EMPTIED, None)] {
            let e = ask(Some(before), after, COST);
            assert!(matches!(e, UsageError::NotLoggedIn(_)), "{before} {after:?}: {e:?}");
        }
        // Too old for `/usage`, whatever the sign-in.
        for before in [None, Some(EXPIRED), Some(EMPTIED)] {
            assert_eq!(ask(before, None, "Unknown skill: usage"), UsageError::TooOld);
        }
        // Not renewed, but not refused either (offline): tried again on the
        // ladder, with no claim that the account is signed out.
        let e = ask(Some(EXPIRED), None, HEADER);
        assert!(e == UsageError::NotRenewed && e.is_transient() && !e.is_auth(), "{e:?}");
        // Renewed, or a sign-in only Claude Code can read: a miss like any other.
        let renewed = EXPIRED.replace("1000", &(now.timestamp_millis() + 8 * 3600 * 1000).to_string());
        ordinary(ask(Some(EXPIRED), Some(&renewed), HEADER));
        ordinary(ask(None, None, HEADER));
        // Bedrock or an API key, with no sign-in stored (they can also come
        // from the environment) or an old one beside it, which an
        // apiKeyHelper folder empties too.
        ordinary(ask(None, None, COST));
        ordinary(ask(Some(EXPIRED), None, COST));
        for s in [r#"{"apiKeyHelper":"get-key"}"#, r#"{"env":{"CLAUDE_CODE_USE_BEDROCK":"1"}}"#] {
            std::fs::write(&settings, s).unwrap();
            ordinary(ask(Some(EXPIRED), Some(EMPTIED), COST));
        }
        let _ = std::fs::remove_dir_all(&dir);
    }

    // A probe answer without five_hour asks the usage endpoint alone:
    // `claude -p /usage` can't tell either, and would run on every prompt.
    // With no token to ask it with, an expired one, or while it's backing
    // off, the probe's own answer is kept (not started). The folder isn't
    // `<home>/.claude` (the real default Keychain entry on macOS), so no
    // token is found and nothing reaches the network.
    #[cfg(unix)]
    #[test]
    fn probe_without_five_hour_asks_only_the_endpoint() {
        use std::os::unix::fs::PermissionsExt;
        let dir = std::env::temp_dir().join(format!("cm-probe-week-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        let cfg = dir.join("cfg");
        std::fs::create_dir_all(&cfg).unwrap();
        let usage = Path::new(env!("CARGO_MANIFEST_DIR")).join("tests/fixtures/not-started.json");
        let stream = dir.join("stream.jsonl");
        std::fs::write(
            &stream,
            "{\"type\":\"rate_limit_event\",\"rate_limit_info\":{\"unifiedWindows\":{\"seven_day\":{\"utilization\":0.48,\"resetsAt\":1791990000}}}}\n",
        )
        .unwrap();
        let ran_usage = dir.join("ran-usage");
        let fake = dir.join("claude");
        let script = format!(
            "#!/bin/sh\ncase \"$*\" in *\"/usage\"*) touch '{}'; cat '{}' ;; *) cat '{}' ;; esac\n",
            ran_usage.display(),
            usage.display(),
            stream.display()
        );
        std::fs::write(&fake, script).unwrap();
        std::fs::set_permissions(&fake, std::fs::Permissions::from_mode(0o755)).unwrap();
        let now = Utc::now();
        let week_only = |p: &Polled| {
            let r = p.result.as_ref().unwrap();
            (r.session.clone(), r.week.as_ref().map(|w| w.pct)) == (None, Some(48))
        };
        // No token.
        let p = poll(Some(&fake), &cfg, &dir, &dir, &Plan::Probe { usage_fallback: true }, now);
        assert!(!p.idle && p.probe == ProbeRun::Answered && p.idle_miss.is_none() && week_only(&p), "{p:?}");
        // Backing off: the endpoint isn't asked.
        let p = poll(Some(&fake), &cfg, &dir, &dir, &Plan::Probe { usage_fallback: false }, now);
        assert!(!p.idle && p.probe == ProbeRun::Answered && p.idle_miss.is_none() && week_only(&p), "{p:?}");
        // An expired token: the probe's answer stands, the expiry rides along.
        std::fs::write(cfg.join(".credentials.json"), r#"{"claudeAiOauth":{"accessToken":"t","expiresAt":1000}}"#)
            .unwrap();
        let p = poll(Some(&fake), &cfg, &dir, &dir, &Plan::Probe { usage_fallback: true }, now);
        assert!(!p.idle && p.idle_miss == Some(UsageError::TokenExpired) && week_only(&p), "{p:?}");
        assert!(!ran_usage.exists(), "claude -p /usage never ran");
        let pro =
            UsageReading { session_limit: SessionLimit::Applies, ..reading(Some((30, Some(T0))), Some((40, None))) };
        let mut st = state(pro, T0 - 600);
        st.record_polled(T0 + 60, p);
        let last = st.last.as_ref().unwrap();
        assert_eq!((last.session.clone(), last.week.as_ref().map(|w| w.pct)), (None, Some(48)), "not started");
        assert!(!last.no_session_limit(), "an account with the limit keeps it");
        assert_eq!((st.misses, st.last_error.clone()), (0, Some(UsageError::TokenExpired)));
        assert!(!st.backoff.active(T0 + 60), "an expired token never reached the endpoint");
        let _ = std::fs::remove_dir_all(&dir);
    }

    // What the endpoint said after a probe answer without five_hour.
    #[test]
    fn the_endpoint_decides_after_a_week_only_probe() {
        let probe = reading(None, Some((48, Some(T0 + 86_400))));
        let pro =
            || UsageReading { session_limit: SessionLimit::Applies, ..reading(Some((30, Some(T0))), Some((40, None))) };
        // It answered: its reading, as the idle source's.
        let ultra = UsageReading { session_limit: SessionLimit::Absent, ..reading(None, Some((48, None))) };
        let p = after_week_only_probe(probe.clone(), Some(Ok(ultra)));
        assert!(p.idle && p.probe == ProbeRun::Answered && p.idle_miss.is_none(), "{p:?}");
        let mut st = state(pro(), T0 - 600);
        st.record_polled(T0 + 60, p);
        assert!(st.last.as_ref().unwrap().no_session_limit());
        // The probe answered, so its earlier misses are over, even when an
        // activity during the poll keeps the window inferred.
        let mut st = state(pro(), T0 - 600);
        st.last_attempt_at = Some(T0);
        st.first_activity = Some(T0 + 30);
        st.probe_misses = PROBE_MISS_LIMIT - 1;
        let endpoint = UsageReading { session_limit: SessionLimit::Applies, ..reading(None, Some((48, None))) };
        st.record_polled(T0 + 60, after_week_only_probe(probe.clone(), Some(Ok(endpoint))));
        assert_eq!((st.first_activity, st.probe_misses), (Some(T0 + 30), 0));
        // A transient miss, and a refused token, back the account off on the
        // ladder and are reported; the probe's reading stands.
        for e in [UsageError::Offline("down".into()), UsageError::TokenRejected] {
            let mut st = state(pro(), T0 - 600);
            st.record_polled(T0 + 60, after_week_only_probe(probe.clone(), Some(Err(e.clone()))));
            assert_eq!(st.backoff.until(), Some(T0 + 660), "{e}");
            assert_eq!((st.misses, st.last_error.clone()), (0, Some(e)));
            assert_eq!(st.last.as_ref().unwrap().session, None);
        }
    }

    // The endpoint is 429-parked after a probe answer without five_hour; the
    // user keeps prompting, so the probe answers again. That answer doesn't
    // end the block, or the next one would fall back to the endpoint inside
    // it. Once a pause has run out, a probe answer clears its strikes, so
    // hours on the probe don't lengthen the next one; endpoint misses in a
    // row still climb the ladder.
    #[test]
    fn a_probe_answer_keeps_a_running_backoff() {
        let week = || reading(None, Some((48, Some(T0 + 86_400))));
        let answered = |idle_miss| Polled { result: Ok(week()), idle: false, probe: ProbeRun::Answered, idle_miss };
        let mut st = state(reading(Some((30, Some(T0))), Some((48, Some(T0 + 86_400)))), T0 - 600);
        st.record_polled(T0 + 60, answered(Some(UsageError::Throttled { retry_after_secs: Some(589) })));
        assert_eq!(st.backoff.until(), Some(T0 + 649));
        st.record_polled(T0 + 180, answered(None));
        assert_eq!(st.backoff.until(), Some(T0 + 649), "still parked: no fallback to the endpoint");
        assert!(st.backoff.throttled());
        assert_eq!((st.misses, st.last_error.clone()), (0, None), "the probe's reading is fresh");
        st.record_polled(T0 + 700, answered(None));
        assert_eq!((st.backoff.until(), st.backoff.strikes()), (None, 0), "run out: its strikes go too");
        // A timeout (strike 1); the endpoint missing again once that has run
        // out is strike 2.
        st.record_polled(T0 + 800, Polled { probe: ProbeRun::Missed, ..Err(UsageError::Timeout).into() });
        assert_eq!(st.backoff.until(), Some(T0 + 1400));
        st.record_polled(T0 + 1000, answered(None));
        assert_eq!(st.backoff.until(), Some(T0 + 1400), "kept while it runs");
        st.record_polled(T0 + 1500, answered(Some(UsageError::Offline("down".into()))));
        assert_eq!((st.backoff.until(), st.backoff.strikes()), (Some(T0 + 2700), 2), "misses in a row climb");
        // The endpoint's own answer ends it at once.
        st.record_polled(T0 + 2000, Ok(week()).into());
        assert_eq!((st.backoff.until(), st.backoff.strikes()), (None, 0));
    }

    #[test]
    fn a_prompt_while_signed_out_starts_no_window() {
        for session in [None, Some((30, Some(T0 - 60)))] {
            let mut st = state(reading(session, None), T0 - 600);
            st.record(T0, Err(UsageError::NotLoggedIn("x".into())));
            assert_eq!(choose_source(&st, None, T0 + 60), Source::Usage, "an ended window isn't news either");
            st.note_activity(T0 + 60);
            assert_eq!(choose_source(&st, None, T0 + 60), Source::Usage);
            // Signed in again: the failed prompt doesn't count, a new one does.
            st.last_attempt_at = Some(T0 + 600);
            st.record(T0 + 600, Ok(reading(None, None)));
            assert_eq!(choose_source(&st, None, T0 + 660), Source::Usage);
            st.note_activity(T0 + 700);
            assert_eq!(choose_source(&st, None, T0 + 700), Source::Probe);
        }
        // The probe can't start a window that is known to be running.
        let mut st = state(reading(Some((30, Some(T0 + 3600))), None), T0 - 600);
        st.record(T0, Err(UsageError::NotLoggedIn("x".into())));
        assert_eq!(choose_source(&st, None, T0 + 60), Source::Probe);
    }

    #[test]
    fn probe_misses_on_activity_alone_hand_over_to_the_idle_source() {
        let mut st = state(reading(None, Some((20, Some(T0 + 86_400)))), T0);
        st.first_activity = Some(T0 + 60);
        assert_eq!(choose_source(&st, None, T0 + 120), Source::Probe);
        let miss =
            || Polled { result: Err(UsageError::Timeout), idle: false, probe: ProbeRun::Missed, idle_miss: None };
        for _ in 0..PROBE_MISS_LIMIT {
            st.record_polled(T0 + 120, miss());
        }
        assert_eq!(st.backoff.until(), None, "a probe miss doesn't block the idle source");
        assert_eq!(choose_source(&st, None, T0 + 300), Source::Usage);
        // A known reset ahead still allows the probe.
        let mut known = state(reading(Some((5, Some(T0 + 3600))), None), T0);
        known.probe_misses = PROBE_MISS_LIMIT;
        assert_eq!(choose_source(&known, None, T0 + 120), Source::Probe);
    }

    const T0: i64 = 1_791_930_000;

    fn ts(t: i64) -> Option<DateTime<Utc>> {
        DateTime::from_timestamp(t, 0)
    }

    fn reading(session: Option<(u32, Option<i64>)>, week: Option<(u32, Option<i64>)>) -> UsageReading {
        let w = |(pct, r): (u32, Option<i64>)| Window { pct, resets_at: r.and_then(ts) };
        UsageReading { session: session.map(w), week: week.map(w), ..Default::default() }
    }

    fn state(last: UsageReading, read_at: i64) -> AccountState {
        AccountState {
            last: Some(last),
            last_ok_at: Some(read_at),
            read_started_at: Some(read_at),
            ..Default::default()
        }
    }

    #[test]
    fn parses_the_sample_stream() {
        let text = include_str!("../tests/fixtures/probe-stream.jsonl");
        let r = parse_stream(text).unwrap();
        assert_eq!(r.session, Some(Window { pct: 32, resets_at: ts(1_791_945_600) }));
        assert_eq!(r.week, Some(Window { pct: 20, resets_at: ts(1_792_360_800) }));
        assert!(!r.overage);
        assert!(r.window_started());
        // The session window makes it `Applies` once recorded.
        let mut st = AccountState::default();
        st.record(T0, Ok(r));
        assert_eq!(st.last.unwrap().session_limit, SessionLimit::Applies);
    }

    #[test]
    fn stream_edge_cases() {
        let ev = |info: &str| {
            format!("{{\"type\":\"system\"}}\n{{\"type\":\"rate_limit_event\",\"rate_limit_info\":{info}}}\n")
        };
        // The last event with windows wins; rounding; over 100 %.
        let two = ev(r#"{"unifiedWindows":{"five_hour":{"utilization":0.1,"resetsAt":10}}}"#)
            + &ev(r#"{"isUsingOverage":true,"unifiedWindows":{"five_hour":{"utilization":1.054,"resetsAt":20}}}"#)
            + &ev(r#"{"status":"allowed"}"#);
        let r = parse_stream(&two).unwrap();
        assert_eq!(r.session, Some(Window { pct: 105, resets_at: ts(20) }));
        assert_eq!(r.week, None);
        assert!(r.overage);
        // The week alone can't say whether the limit is gone ([`poll`] asks
        // the endpoint).
        let week_only =
            parse_stream(&ev(r#"{"unifiedWindows":{"seven_day":{"utilization":0.48,"resetsAt":30}}}"#)).unwrap();
        assert_eq!((week_only.session, week_only.session_limit), (None, SessionLimit::Unknown));
        // No event, an event without windows, empty windows: a miss.
        assert!(matches!(parse_stream("{\"type\":\"result\"}\n"), Err(UsageError::BadOutput(_))));
        assert!(matches!(parse_stream(&ev(r#"{"status":"allowed"}"#)), Err(UsageError::BadOutput(_))));
        assert!(matches!(parse_stream(&ev(r#"{"unifiedWindows":{}}"#)), Err(UsageError::BadOutput(_))));
        assert!(parse_stream("not json\n").is_err());
        // A login problem says so.
        assert!(parse_stream("Not logged in · Please run /login\n").unwrap_err().is_auth());
    }

    #[test]
    fn stream_reads_the_fable_window() {
        let line = |windows: &str| {
            format!(
                r#"{{"type":"rate_limit_event","rate_limit_info":{{"status":"allowed","unifiedWindows":{windows}}}}}"#
            )
        };
        // Claude Code's "Fable limit": seven_day_overage_included.
        let windows = concat!(
            r#"{"five_hour":{"utilization":0.32,"resetsAt":10},"seven_day":{"utilization":0.6,"resetsAt":30},"#,
            r#""seven_day_overage_included":{"utilization":0.4,"resetsAt":30}}"#
        );
        let r = parse_stream(&line(windows)).unwrap();
        assert_eq!(r.fable(), Some(&Window { pct: 40, resets_at: ts(30) }));
        // The real probe answer (Haiku) has none.
        let fixture = include_str!("../tests/fixtures/probe-stream.jsonl");
        assert_eq!(parse_stream(fixture).unwrap().fable(), None);
    }

    #[test]
    fn probe_answers_keep_the_last_fable_window() {
        let fable = |pct, reset| ("Fable".to_owned(), Window { pct, resets_at: ts(reset) });
        let probe_answer =
            |r: UsageReading| Polled { result: Ok(r), idle: false, probe: ProbeRun::Answered, idle_miss: None };
        let week = Some((60, Some(T0 + 86_400)));
        // The endpoint's reading had Fable at 40 %.
        let mut st = AccountState::default();
        st.record(
            T0,
            Ok(UsageReading { models: vec![fable(40, T0 + 86_400)], ..reading(Some((30, Some(T0 + 3600))), week) }),
        );
        // A probe answer without the window keeps it, reset and all.
        st.record_polled(T0 + 600, probe_answer(reading(Some((35, Some(T0 + 3600))), week)));
        let last = st.last.clone().unwrap();
        assert_eq!(
            (last.session.as_ref().map(|w| w.pct), last.fable()),
            (Some(35), Some(&Window { pct: 40, resets_at: ts(T0 + 86_400) }))
        );
        // One that carries it wins.
        let with = UsageReading { models: vec![fable(45, T0 + 86_400)], ..reading(Some((36, Some(T0 + 3600))), week) };
        st.record_polled(T0 + 900, probe_answer(with));
        assert_eq!(st.last.as_ref().unwrap().fable().map(|w| w.pct), Some(45));
        // Past Fable's reset: back at 0 % with no reset, like the week.
        let after = reading(Some((5, Some(T0 + 86_400 + 3600))), Some((1, Some(T0 + 8 * 86_400))));
        st.record_polled(T0 + 86_400 + 60, probe_answer(after));
        assert_eq!(st.last.as_ref().unwrap().fable(), Some(&Window { pct: 0, resets_at: None }));
        // Nothing known, nothing made up; the idle sources aren't topped up.
        let mut fresh = AccountState::default();
        fresh.record_polled(T0, probe_answer(reading(Some((30, Some(T0 + 3600))), week)));
        assert_eq!(fresh.last.unwrap().fable(), None);
        st.record(T0 + 86_400 + 120, Ok(reading(Some((5, Some(T0 + 86_400 + 3600))), week)));
        assert_eq!(st.last.unwrap().fable(), None, "an idle reading without Fable has none");
        // The window ending quietly keeps it too.
        let ended = UsageReading { models: vec![fable(40, T0 + 86_400)], ..reading(Some((30, Some(T0))), week) };
        let Source::NotStarted(r) = choose_source(&state(ended, T0 - 600), None, T0 + 60) else { panic!() };
        assert_eq!(r.fable().map(|w| w.pct), Some(40));
    }

    #[test]
    fn unknown_or_spend_capped_accounts_use_usage() {
        assert_eq!(choose_source(&AccountState::default(), None, T0), Source::Usage);
        let spend = UsageReading {
            spend: Some(usage::Spend { pct: 40, resets_at: ts(T0 + 86_400), period: None }),
            ..Default::default()
        };
        assert_eq!(choose_source(&state(spend, T0 - 60), None, T0), Source::Usage);
    }

    #[test]
    fn no_session_limit_never_probes() {
        let ultra =
            UsageReading { session_limit: SessionLimit::Absent, ..reading(None, Some((48, Some(T0 + 86_400)))) };
        let mut st = state(ultra, T0 - 60);
        // A prompt would open the probe for an account with the limit.
        st.note_activity(T0 - 30);
        assert_eq!(st.first_activity, Some(T0 - 30));
        assert_eq!(choose_source(&st, None, T0), Source::Usage);
        // The same activity on an account with the limit, no window running: the probe.
        st.last.as_mut().unwrap().session_limit = SessionLimit::Applies;
        assert_eq!(choose_source(&st, None, T0), Source::Probe);
        // Verified while that window ran: the probe's answer has the week
        // alone, so the endpoint answers in the same poll ([`poll`]).
        let endpoint = UsageReading { session_limit: SessionLimit::Absent, ..reading(None, Some((48, None))) };
        st.record_polled(T0 + 60, Ok(endpoint).into());
        assert!(st.last.as_ref().unwrap().no_session_limit());
        st.note_activity(T0 + 90);
        assert_eq!(choose_source(&st, None, T0 + 120), Source::Usage);
    }

    #[test]
    fn probes_only_while_the_window_runs() {
        let st = state(reading(Some((30, Some(T0 + 3600))), Some((10, Some(T0 + 86_400)))), T0 - 60);
        assert_eq!(choose_source(&st, None, T0), Source::Probe);
        // Inside the margin before the reset: a message could land after it.
        assert_eq!(choose_source(&st, None, T0 + 3600 - PROBE_MARGIN_SECS), Source::Usage);
        assert_eq!(choose_source(&st, None, T0 + 3600 - PROBE_MARGIN_SECS - 1), Source::Probe);
        assert_eq!(choose_source(&st, None, T0 + 3599), Source::Usage);
    }

    #[test]
    fn a_window_that_ended_quietly_needs_no_call() {
        let st = state(reading(Some((30, Some(T0))), Some((10, Some(T0 + 86_400)))), T0 - 600);
        // At the reset second and after: over.
        for now in [T0, T0 + 1, T0 + 7200] {
            let Source::NotStarted(r) = choose_source(&st, None, now) else { panic!("{now}") };
            assert_eq!(r.session, None);
            assert_eq!(r.week, Some(Window { pct: 10, resets_at: ts(T0 + 86_400) }), "weekly kept");
        }
        // Past the weekly reset too: back at 0 % with no reset.
        let Source::NotStarted(r) = choose_source(&st, None, T0 + 86_400) else { panic!() };
        assert_eq!(r.week, Some(Window { pct: 0, resets_at: None }));
        let mut limited = st.clone();
        limited.last.as_mut().unwrap().session_limit = SessionLimit::Applies;
        let Source::NotStarted(r) = choose_source(&limited, None, T0) else { panic!() };
        assert_eq!(r.session_limit, SessionLimit::Applies, "kept");
        // Already not started at the last reading: /usage keeps watch.
        let idle = state(reading(None, Some((10, Some(T0 + 86_400)))), T0 - 600);
        assert_eq!(choose_source(&idle, None, T0), Source::Usage);
    }

    #[test]
    fn the_users_own_activity_opens_the_probe() {
        let mut st = state(reading(Some((30, Some(T0))), None), T0 - 600);
        // Activity at or before the reset belongs to the old window.
        st.note_activity(T0 - 5);
        st.note_activity(T0);
        assert_eq!(st.first_activity, None);
        assert!(matches!(choose_source(&st, None, T0 + 60), Source::NotStarted(_)));
        st.note_activity(T0 + 30);
        st.note_activity(T0 + 90);
        assert_eq!(st.first_activity, Some(T0 + 30), "the first one started the window");
        assert_eq!(choose_source(&st, None, T0 + 60), Source::Probe);
        // That window ends 5 h after it began; near its end, /usage.
        assert_eq!(choose_source(&st, None, T0 + 30 + WINDOW_SECS - PROBE_MARGIN_SECS - 1), Source::Probe);
        assert_eq!(choose_source(&st, None, T0 + 30 + WINDOW_SECS - PROBE_MARGIN_SECS), Source::Usage);
        assert_eq!(choose_source(&st, None, T0 + 30 + WINDOW_SECS + 60), Source::Usage);
    }

    #[test]
    fn activity_from_an_unknown_account_means_usage() {
        let st = state(reading(Some((30, Some(T0 - 60))), None), T0 - 600);
        assert!(matches!(choose_source(&st, Some(T0 - 61), T0), Source::NotStarted(_)), "before the reset");
        assert_eq!(choose_source(&st, Some(T0 - 30), T0), Source::Usage);
    }

    #[test]
    fn a_new_reading_moves_the_anchor() {
        let mut st = state(reading(None, None), T0 - 600);
        st.last_attempt_at = Some(T0 - 600);
        st.note_activity(T0 - 300);
        assert_eq!(st.first_activity, Some(T0 - 300));
        // The next reading saw the window that activity started.
        st.last_attempt_at = Some(T0 - 10);
        st.record(T0, Ok(reading(Some((5, Some(T0 + 4 * 3600))), None)));
        assert_eq!(st.first_activity, None);
        assert_eq!(anchor(&st), Some(T0 + 4 * 3600));
        assert_eq!(choose_source(&st, None, T0 + 60), Source::Probe);
        // A not-started reading keeps activity that came after its poll began.
        let mut st = state(reading(None, None), T0 - 600);
        st.note_activity(T0 - 5);
        st.last_attempt_at = Some(T0 - 10);
        st.record(T0, Ok(reading(None, None)));
        assert_eq!(st.first_activity, Some(T0 - 5));
    }
}
