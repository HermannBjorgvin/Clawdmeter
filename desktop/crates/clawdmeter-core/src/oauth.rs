//! Usage straight from Claude's usage endpoint, with Claude Code's own
//! sign-in, while no 5-hour window is known to be running.
//!
//! `GET https://api.anthropic.com/api/oauth/usage` with the account's OAuth
//! access token (`Authorization: Bearer …`, `anthropic-beta:
//! oauth-2025-04-20`) answers with the same windows `/usage` prints:
//!
//! ```text
//! {"five_hour": {"utilization": 35.0, "resets_at": "2026-10-14T02:40:00Z"},
//!  "seven_day": {"utilization": 20.0, "resets_at": "…"},
//!  "extra_usage": {…}, "limits": [{"kind": "spend", "group": "monthly",
//!  "percent": 54, "resets_at": "…"}]}
//! ```
//!
//! (`utilization` / `percent` are 0–100.) Sending no message, it never
//! starts a window.
//!
//! The token is only read, never refreshed: Claude Code (or the Claude
//! desktop app) owns it. It lives in `<config dir>/.credentials.json`
//! (`{"claudeAiOauth": {"accessToken", "expiresAt", …}}`) or, on macOS, in
//! the login Keychain under Claude Code's service name ([`keychain_service`]),
//! which is read first there. An expired or refused token isn't used: the
//! account asks `claude -p /usage` instead, which renews it
//! ([`crate::probe::poll_idle`]). A 429 parks the account for exactly the
//! `retry-after` the server sends.

use std::path::Path;
use std::time::Duration;

use chrono::{DateTime, Datelike, Utc};
use serde_json::Value;
use sha2::{Digest, Sha256};
use unicode_normalization::UnicodeNormalization;

use crate::usage::{SessionLimit, Spend, SpendPeriod, UsageError, UsageReading, Window};

/// The usage endpoint.
pub const USAGE_URL: &str = "https://api.anthropic.com/api/oauth/usage";
/// The beta header OAuth calls need.
pub const OAUTH_BETA: &str = "oauth-2025-04-20";
/// The version in the User-Agent: `CLAWDMETER_VERSION` at build time (the
/// release tag), else the crate version.
const VERSION: &str = match option_env!("CLAWDMETER_VERSION") {
    Some(v) => v,
    None => env!("CARGO_PKG_VERSION"),
};

/// The User-Agent sent with the call: `clawdmeter/<version>`.
pub fn user_agent() -> String {
    let v = VERSION.trim();
    let v = v.strip_prefix('v').unwrap_or(v);
    format!("clawdmeter/{}", if v.is_empty() { env!("CARGO_PKG_VERSION") } else { v })
}
/// Timeout for the call.
pub const HTTP_TIMEOUT: Duration = Duration::from_secs(20);

/// One account's OAuth access token, as Claude Code stored it.
#[derive(Clone, PartialEq, Eq)]
pub struct Token {
    /// The bearer token.
    pub access: String,
    /// When it expires (unix milliseconds), when stored.
    pub expires_at_ms: Option<i64>,
}

impl std::fmt::Debug for Token {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.debug_struct("Token").field("access", &"<redacted>").field("expires_at_ms", &self.expires_at_ms).finish()
    }
}

impl Token {
    /// Expired at `now` (unix seconds), with a minute's slack.
    pub fn expired(&self, now: i64) -> bool {
        self.expires_at_ms.is_some_and(|ms| ms / 1000 <= now + 60)
    }
}

/// Pull the access token out of a credentials blob: `{"claudeAiOauth":
/// {"accessToken", "expiresAt"}}`, or the token object itself.
pub fn parse_credentials(text: &str) -> Option<Token> {
    let v: Value = serde_json::from_str(text.trim()).ok()?;
    let o = v.get("claudeAiOauth").unwrap_or(&v);
    let access = o.get("accessToken")?.as_str().filter(|s| !s.is_empty())?.to_owned();
    Some(Token { access, expires_at_ms: o.get("expiresAt").and_then(Value::as_i64) })
}

/// Claude Code's Keychain service name for a config dir (from its
/// `secureStorage`): `Claude Code-credentials` for the default `~/.claude`,
/// run without `CLAUDE_CONFIG_DIR`; otherwise suffixed with `-` and the first
/// 8 hex digits of the SHA-256 of the dir (NFC), as Clawdmeter passes it in
/// `CLAUDE_CONFIG_DIR`.
pub fn keychain_service(config_dir: &Path, home: &Path) -> String {
    if config_dir == home.join(".claude") {
        return "Claude Code-credentials".into();
    }
    let dir: String = config_dir.to_string_lossy().nfc().collect();
    let hash = Sha256::digest(dir.as_bytes());
    let hex: String = hash.iter().take(4).map(|b| format!("{b:02x}")).collect();
    format!("Claude Code-credentials-{hex}")
}

/// `security -w` prints a secret holding non-printable bytes as one hex
/// string; a JSON blob never is valid hex.
fn decode_keychain(raw: &str) -> String {
    let t = raw.trim();
    if !t.is_empty() && t.len().is_multiple_of(2) && t.bytes().all(|b| b.is_ascii_hexdigit()) {
        let bytes: Option<Vec<u8>> =
            (0..t.len()).step_by(2).map(|i| u8::from_str_radix(&t[i..i + 2], 16).ok()).collect();
        if let Some(s) = bytes.and_then(|b| String::from_utf8(b).ok()) {
            return s;
        }
    }
    t.to_owned()
}

/// Of the stored tokens, in order of preference, the first that hasn't
/// expired at `now`, else the first one (expired) so the caller can say so.
fn pick_token(found: impl IntoIterator<Item = Option<Token>>, now: i64) -> Option<Token> {
    let found: Vec<Token> = found.into_iter().flatten().collect();
    found.iter().find(|t| !t.expired(now)).or(found.first()).cloned()
}

fn file_token(config_dir: &Path) -> Option<Token> {
    parse_credentials(&std::fs::read_to_string(config_dir.join(".credentials.json")).ok()?)
}

/// Read one account's token (never refreshing it). macOS: the Keychain,
/// where Claude Code keeps it, then a credentials file (an old one may be
/// left behind); elsewhere the credentials file. `None` when there is none
/// to read.
pub fn read_token(config_dir: &Path, home: &Path, now: i64) -> Option<Token> {
    if cfg!(target_os = "macos") {
        let keychain = keychain_token(config_dir, home);
        if keychain.as_ref().is_some_and(|t| !t.expired(now)) {
            return keychain;
        }
        pick_token([keychain, file_token(config_dir)], now)
    } else {
        file_token(config_dir)
    }
}

fn keychain_token(config_dir: &Path, home: &Path) -> Option<Token> {
    let user = std::env::var("USER").ok().filter(|u| !u.is_empty()).unwrap_or_else(|| "claude-code-user".into());
    let out = std::process::Command::new("security")
        .args(["find-generic-password", "-a", &user, "-w", "-s", &keychain_service(config_dir, home)])
        .stdin(std::process::Stdio::null())
        .stderr(std::process::Stdio::null())
        .output()
        .ok()?;
    if !out.status.success() {
        return None;
    }
    parse_credentials(&decode_keychain(&String::from_utf8_lossy(&out.stdout)))
}

fn window(v: Option<&Value>, pct_key: &str) -> Option<Window> {
    let v = v?;
    let pct = v.get(pct_key)?.as_f64()?;
    let resets_at = v
        .get("resets_at")
        .and_then(Value::as_str)
        .and_then(|s| DateTime::parse_from_rfc3339(s).ok())
        .map(|t| t.with_timezone(&Utc));
    Some(Window { pct: pct.round().max(0.0) as u32, resets_at })
}

/// Spend-capped answers can carry the spend only in the top-level `spend`
/// object (`{"percent": 5, "enabled": true, …}`) or `extra_usage`
/// (`{"is_enabled": true, "monthly_limit": …, "utilization": 4.91}`), with
/// an empty `limits` array and every window null. The endpoint gives no
/// reset date, so the period is taken as the calendar month (UTC), like the
/// spend caps that do report one (`2026-11-01T00:00:00Z`).
fn top_level_spend(v: &Value, now: DateTime<Utc>) -> Option<Spend> {
    // A real window means a subscription account, not a spend cap.
    if ["five_hour", "seven_day"].iter().any(|k| v.get(k).is_some_and(|w| !w.is_null())) {
        return None;
    }
    let flag = |o: Option<&Value>, k: &str| o.and_then(|x| x.get(k)).and_then(Value::as_bool);
    let extra = v.get("extra_usage").filter(|x| flag(Some(x), "is_enabled") == Some(true));
    let spend = v.get("spend").filter(|x| flag(Some(x), "enabled") != Some(false));
    // A percent means nothing without a cap to measure it against.
    let nonnull = |o: Option<&Value>, k: &str| o.is_some_and(|x| x.get(k).is_some_and(|m| !m.is_null()));
    if !(nonnull(extra, "monthly_limit") || nonnull(spend, "limit")) {
        return None;
    }
    let mut pct = window(spend, "percent").or_else(|| window(extra, "utilization"))?.pct.min(9999);
    if flag(extra, "spend_limit_reached") == Some(true) {
        pct = pct.max(100);
    }
    let month = now.date_naive().with_day(1)?.checked_add_months(chrono::Months::new(1))?;
    let resets_at = month.and_hms_opt(0, 0, 0)?.and_utc();
    Some(Spend { pct, resets_at: Some(resets_at), period: Some(SpendPeriod::Monthly) })
}

/// Read a 200 body. A five-hour window whose reset has passed (or with no
/// reset) means the window isn't running.
pub fn parse_usage_json(body: &str, now: DateTime<Utc>) -> Result<UsageReading, UsageError> {
    let v: Value = serde_json::from_str(body).map_err(|e| UsageError::BadOutput(format!("usage endpoint: {e}")))?;
    let session = window(v.get("five_hour"), "utilization").filter(|w| w.resets_at.is_some_and(|t| t > now));
    let week = window(v.get("seven_day"), "utilization");
    let limits = || v.get("limits").and_then(Value::as_array).into_iter().flatten();
    let kind = |l: &Value, k: &str| l.get("kind").and_then(Value::as_str) == Some(k);
    // Model-scoped weekly windows are `limits[]` rows:
    // {"kind":"weekly_scoped","percent":3,"resets_at":…,
    //  "scope":{"model":{"display_name":"Fable"}}}. (Claude Code's SDK
    // projects them as `model_scoped`; the endpoint itself has no such key.)
    let models = limits()
        .filter(|l| kind(l, "weekly_scoped"))
        .filter_map(|l| {
            let name = l.get("scope")?.get("model")?.get("display_name")?.as_str()?;
            Some((name.to_owned(), window(Some(l), "percent")?))
        })
        .collect();
    let limits_spend = limits().find(|l| kind(l, "spend")).and_then(|l| {
        let w = window(Some(l), "percent")?;
        let period = match l.get("group").and_then(Value::as_str) {
            Some("daily") => Some(SpendPeriod::Daily),
            Some("weekly") => Some(SpendPeriod::Weekly),
            Some("monthly") => Some(SpendPeriod::Monthly),
            _ => None,
        };
        Some(Spend { pct: w.pct, resets_at: w.resets_at, period })
    });
    // The top-level spend cap *is* the cap, not extra usage beyond a plan.
    let top_spend = if limits_spend.is_none() { top_level_spend(&v, now) } else { None };
    let from_top = top_spend.is_some();
    let spend = limits_spend.or(top_spend);
    let overage = !from_top
        && v.get("extra_usage").and_then(|x| x.get("is_enabled")).and_then(Value::as_bool).unwrap_or(false)
        && v.get("extra_usage").and_then(|x| x.get("used_credits")).and_then(Value::as_f64).is_some_and(|c| c > 0.0);
    let five_hour_null = v.get("five_hour").is_some_and(Value::is_null);
    let five_hour = v.get("five_hour").is_some_and(|w| !w.is_null());
    let has_any = five_hour || week.is_some() || spend.is_some();
    if !has_any {
        return Err(UsageError::NoUsageLines("usage endpoint: no windows".into()));
    }
    // A five-hour object, even {0 %, no reset}, is a limit with no window
    // running; an explicit null next to a weekly window is no limit at all
    // (verified Ultra accounts). A missing key says nothing.
    let session_limit = if five_hour {
        SessionLimit::Applies
    } else if five_hour_null && week.is_some() {
        SessionLimit::Absent
    } else {
        SessionLimit::Unknown
    };
    Ok(UsageReading { session, week, models, spend, overage, session_limit, ..Default::default() })
}

/// What one endpoint answer means.
pub fn interpret(
    status: u16,
    retry_after: Option<&str>,
    body: &str,
    now: DateTime<Utc>,
) -> Result<UsageReading, UsageError> {
    match status {
        200..=299 => parse_usage_json(body, now),
        401 | 403 => Err(UsageError::TokenRejected),
        429 => Err(UsageError::Throttled {
            retry_after_secs: retry_after.and_then(|r| r.trim().parse::<i64>().ok()).filter(|s| *s > 0),
        }),
        s => Err(UsageError::BadOutput(format!("usage endpoint answered HTTP {s}"))),
    }
}

/// Call the endpoint with `token` (blocking).
pub fn fetch_usage(token: &Token, now: DateTime<Utc>) -> Result<UsageReading, UsageError> {
    let agent: ureq::Agent =
        ureq::Agent::config_builder().http_status_as_error(false).timeout_global(Some(HTTP_TIMEOUT)).build().into();
    let mut resp = agent
        .get(USAGE_URL)
        .header("Authorization", &format!("Bearer {}", token.access))
        .header("anthropic-beta", OAUTH_BETA)
        .header("User-Agent", &user_agent())
        .header("Accept", "application/json")
        .call()
        .map_err(|e| UsageError::Offline(e.to_string()))?;
    let status = resp.status().as_u16();
    let header = |name| resp.headers().get(name).and_then(|v| v.to_str().ok()).map(str::to_owned);
    let (retry_after, date) = (header("retry-after"), header("date"));
    let body = resp.body_mut().read_to_string().unwrap_or_default();
    let reading = interpret(status, retry_after.as_deref(), &body, now)?;
    Ok(UsageReading { clock_right: same_day(date.as_deref(), now), ..reading })
}

/// Whether an answer's `Date` is within a day of `now`.
fn same_day(date: Option<&str>, now: DateTime<Utc>) -> bool {
    let date = date.and_then(|d| DateTime::parse_from_rfc2822(d).ok());
    date.is_some_and(|d| (d.timestamp() - now.timestamp()).abs() <= 86_400)
}

/// Read one account from the endpoint. `Ok(None)` when it has no readable
/// token (the caller falls back to `claude -p /usage`).
pub fn poll_endpoint(config_dir: &Path, home: &Path, now: DateTime<Utc>) -> Option<Result<UsageReading, UsageError>> {
    let token = read_token(config_dir, home, now.timestamp())?;
    if token.expired(now.timestamp()) {
        return Some(Err(UsageError::TokenExpired));
    }
    Some(fetch_usage(&token, now))
}

#[cfg(test)]
mod tests {
    use super::*;

    fn at(s: &str) -> DateTime<Utc> {
        DateTime::parse_from_rfc3339(s).unwrap().with_timezone(&Utc)
    }

    #[test]
    fn credentials_blobs() {
        let nested = r#"{"claudeAiOauth":{"accessToken":"sk-ant-oat01-x","refreshToken":"r","expiresAt":1791950000000,"scopes":["user:inference"]}}"#;
        let t = parse_credentials(nested).unwrap();
        assert_eq!((t.access.as_str(), t.expires_at_ms), ("sk-ant-oat01-x", Some(1_791_950_000_000)));
        assert!(!t.expired(1_791_949_000));
        assert!(t.expired(1_791_949_950), "a minute's slack");
        assert_eq!(parse_credentials(r#"{"accessToken":"d"}"#).unwrap().expires_at_ms, None);
        assert_eq!(parse_credentials(r#"{"claudeAiOauth":{"accessToken":""}}"#), None);
        assert_eq!(parse_credentials("not json"), None);
        assert!(!format!("{t:?}").contains("sk-ant"), "never logged");
    }

    #[test]
    fn keychain_names_match_claude_code() {
        let home = Path::new("/Users/me");
        assert_eq!(keychain_service(Path::new("/Users/me/.claude"), home), "Claude Code-credentials");
        // sha256("/Users/me/.claude-work") = 5a2b…; first 8 hex digits.
        let want = {
            let h = Sha256::digest(b"/Users/me/.claude-work");
            format!("Claude Code-credentials-{:02x}{:02x}{:02x}{:02x}", h[0], h[1], h[2], h[3])
        };
        assert_eq!(keychain_service(Path::new("/Users/me/.claude-work"), home), want);
        assert_eq!(want.len(), "Claude Code-credentials-".len() + 8);
        assert_eq!(decode_keychain("7b2261223a317d"), r#"{"a":1}"#);
        assert_eq!(decode_keychain(r#" {"a":1} "#), r#"{"a":1}"#);
    }

    #[test]
    fn the_date_of_an_answer_checks_the_clock() {
        let date = Some("Wed, 14 Oct 2026 01:20:00 GMT");
        for (now, right) in [
            ("2026-10-14T01:20:03Z", true),
            ("2026-10-13T03:00:00Z", true),
            ("2026-10-17T01:20:00Z", false),
            ("2026-10-11T01:20:00Z", false),
            ("1970-01-01T00:00:00Z", false),
        ] {
            assert_eq!(same_day(date, at(now)), right, "{now}");
        }
        assert!(!same_day(None, at("2026-10-14T01:20:00Z")), "not told is not right");
        assert!(!same_day(Some("today"), at("2026-10-14T01:20:00Z")));
    }

    #[test]
    fn subscription_body() {
        let now = at("2026-10-14T01:20:00Z");
        let body = r#"{"five_hour":{"utilization":35.0,"resets_at":"2026-10-14T02:40:00.123+00:00"},
            "seven_day":{"utilization":20.4,"resets_at":"2026-10-19T00:00:00Z"},
            "seven_day_opus":null,"limits":[{"kind":"weekly_all","group":"weekly","percent":20},
              {"kind":"weekly_scoped","group":"weekly","percent":3,"resets_at":"2026-10-19T00:00:00Z",
               "scope":{"model":{"id":null,"display_name":"Fable"},"surface":null}},
              {"kind":"weekly_scoped","group":"weekly","percent":9,"resets_at":"2026-10-19T00:00:00Z",
               "scope":{"model":{"id":null,"display_name":"Opus"},"surface":null}},
              {"kind":"weekly_scoped","group":"weekly","percent":1,"scope":{"model":null,"surface":"cowork"}}],
            "extra_usage":{"is_enabled":false,"monthly_limit":null,"used_credits":null,"utilization":null}}"#;
        let r = parse_usage_json(body, now).unwrap();
        assert_eq!(r.session.as_ref().map(|w| w.pct), Some(35));
        assert!(r.window_started());
        assert_eq!(r.week, Some(Window { pct: 20, resets_at: Some(at("2026-10-19T00:00:00Z")) }));
        // Other scoped models are kept but not drawn; a row scoped to no
        // model is skipped.
        assert_eq!(r.models.iter().map(|(m, w)| (m.as_str(), w.pct)).collect::<Vec<_>>(), [("Fable", 3), ("Opus", 9)]);
        assert_eq!(r.fable(), Some(&Window { pct: 3, resets_at: Some(at("2026-10-19T00:00:00Z")) }));
        assert_eq!(crate::Payload::from_reading_in(&r, now, &Utc).wf, Some(3));
        assert!(!r.overage && r.spend.is_none());
    }

    // A real answer from a subscription account with no window running:
    // five_hour {utilization 0, resets_at null}, the session limit inactive,
    // the week at 40 %.
    #[test]
    fn real_idle_answer_is_not_started() {
        let body = include_str!("../tests/fixtures/usage-endpoint-idle.json");
        let now = at("2026-10-14T02:30:00Z");
        let r = interpret(200, None, body, now).unwrap();
        assert_eq!(r.session, None, "a null reset is a window that hasn't started, not 0 % of one");
        assert!(!r.window_started());
        assert_eq!(r.week, Some(Window { pct: 40, resets_at: Some(at("2026-10-14T15:00:00.006703Z")) }));
        assert!(r.spend.is_none() && !r.overage);
        // The Fable row is a real 0 %, reset and all.
        assert_eq!(r.fable(), Some(&Window { pct: 0, resets_at: Some(at("2026-10-14T15:00:00.006918Z")) }));
        assert_eq!(r.session_limit, SessionLimit::Applies, "the limit is there, its window isn't");
        let p = crate::Payload::from_reading(&r, now);
        assert_eq!((p.s, p.sr, p.w, p.wr, p.wf), (Some(0), Some(-1), Some(40), Some(750), Some(0)));
        assert_eq!(p.acct.as_deref(), Some("pro"));
        // So the next reading comes from here again, every 12 minutes, not the probe.
        let st = crate::usage::AccountState {
            last: Some(r),
            last_ok_at: Some(now.timestamp()),
            read_started_at: Some(now.timestamp()),
            ..Default::default()
        };
        assert_eq!(crate::probe::choose_source(&st, None, now.timestamp() + 60), crate::probe::Source::Usage);
    }

    // A real answer from a verified Ultra (Max 20x) account: five_hour null,
    // no "session" entry in limits, the week at 48 %.
    #[test]
    fn real_no_session_limit_answer() {
        let body = include_str!("../tests/fixtures/usage-endpoint-no-session-limit.json");
        let now = at("2026-11-01T13:30:00Z");
        let r = interpret(200, None, body, now).unwrap();
        assert_eq!(r.session, None);
        assert!(r.no_session_limit() && !r.window_started() && !r.is_spend_only());
        assert_eq!(r.session_pct(), 48, "the week is the main meter");
        let p = crate::Payload::from_reading(&r, now);
        // 5 d 12 h 29 min 59.88 s to the reset.
        assert_eq!((p.s, p.sr, p.w, p.wr), (Some(0), Some(-1), Some(48), Some(7950)), "older firmware: not started");
        assert_eq!((p.acct.as_deref(), p.st.as_deref()), (Some("week"), Some("allowed")));
        // Fable's weekly_scoped row rides along for the week meter.
        assert_eq!(r.fable(), Some(&Window { pct: 3, resets_at: Some(at("2026-11-07T01:59:59.879751Z")) }));
        assert_eq!(p.wf, Some(3));
        // Never the probe: there's no window to follow.
        let st = crate::usage::AccountState {
            last: Some(r),
            last_ok_at: Some(now.timestamp()),
            read_started_at: Some(now.timestamp()),
            first_activity: Some(now.timestamp() + 30),
            ..Default::default()
        };
        assert_eq!(crate::probe::choose_source(&st, None, now.timestamp() + 60), crate::probe::Source::Usage);
    }

    #[test]
    fn session_limit_from_five_hour() {
        let now = at("2026-10-14T05:00:00Z");
        let week = r#""seven_day":{"utilization":20,"resets_at":"2026-10-19T00:00:00Z"}"#;
        let limit = |body: &str| parse_usage_json(body, now).unwrap().session_limit;
        assert_eq!(limit(&format!(r#"{{"five_hour":null,{week}}}"#)), SessionLimit::Absent);
        assert_eq!(limit(&format!("{{{week}}}")), SessionLimit::Unknown, "only an explicit null");
        assert_eq!(
            limit(&format!(r#"{{"five_hour":{{"utilization":0,"resets_at":null}},{week}}}"#)),
            SessionLimit::Applies
        );
        // No week either (spend-capped): nothing to say about it.
        let spend = r#"{"five_hour":null,"limits":[{"kind":"spend","group":"monthly","percent":5,"resets_at":null}]}"#;
        assert_eq!(limit(spend), SessionLimit::Unknown);
    }

    #[test]
    fn no_running_window() {
        let now = at("2026-10-14T05:00:00Z");
        let passed = r#"{"five_hour":{"utilization":35.0,"resets_at":"2026-10-14T02:40:00Z"},"seven_day":{"utilization":20,"resets_at":"2026-10-19T00:00:00Z"}}"#;
        assert_eq!(parse_usage_json(passed, now).unwrap().session, None);
        let none = r#"{"five_hour":{"utilization":0,"resets_at":null},"seven_day":{"utilization":20,"resets_at":"2026-10-19T00:00:00Z"}}"#;
        let r = parse_usage_json(none, now).unwrap();
        assert!(!r.window_started());
        assert_eq!(r.session_pct(), 0);
    }

    #[test]
    fn spend_capped_body() {
        let body = r#"{"extra_usage":{"is_enabled":true,"monthly_limit":50000,"used_credits":27140,"utilization":54,"currency":"USD"},
            "limits":[{"kind":"spend","group":"monthly","percent":54,"resets_at":"2026-11-01T00:00:00.000Z","severity":"normal","is_active":true}]}"#;
        let r = parse_usage_json(body, at("2026-10-14T01:20:00Z")).unwrap();
        assert!(r.is_spend_only());
        assert_eq!(r.spend.as_ref().map(|s| (s.pct, s.period)), Some((54, Some(SpendPeriod::Monthly))));
        assert_eq!(r.session_pct(), 54);
    }

    // A real spend-capped answer: every window null, `limits` empty, the
    // spend only in `spend` and `extra_usage`.
    #[test]
    fn spend_only_in_top_level_objects() {
        let body = r#"{"five_hour":null,"seven_day":null,"pace":null,"limits":[],
            "extra_usage":{"is_enabled":true,"monthly_limit":20000,"used_credits":982.0,"utilization":4.91,"currency":"USD","spend_limit_reached":false},
            "spend":{"used":{"amount_minor":982,"currency":"USD","exponent":2},"limit":{"amount_minor":20000,"currency":"USD","exponent":2},"percent":5,"severity":"normal","enabled":true}}"#;
        let r = parse_usage_json(body, at("2026-10-14T01:20:00Z")).unwrap();
        assert!(r.is_spend_only());
        assert_eq!(
            r.spend.as_ref().map(|s| (s.pct, s.period, s.resets_at)),
            Some((5, Some(SpendPeriod::Monthly), Some(at("2026-11-01T00:00:00Z"))))
        );
        // Only extra_usage, and a disabled one says nothing.
        let extra = r#"{"five_hour":null,"extra_usage":{"is_enabled":true,"monthly_limit":20000,"utilization":4.91}}"#;
        assert_eq!(parse_usage_json(extra, at("2026-10-14T01:20:00Z")).unwrap().spend.map(|s| s.pct), Some(5));
        // The reset is the first of next month, so the period box means something.
        let p = crate::Payload::from_reading_in(&r, at("2026-10-14T01:20:00Z"), &Utc);
        assert_eq!(
            (p.acct.as_deref(), p.st.as_deref(), p.rd.as_deref(), p.pd),
            (Some("ent"), Some("allowed"), Some("Nov 1"), Some(31))
        );
        // A reached cap reads as limited.
        let hit = body.replace("\"spend_limit_reached\":false", "\"spend_limit_reached\":true");
        assert_eq!(parse_usage_json(&hit, at("2026-10-14T01:20:00Z")).unwrap().spend.map(|s| s.pct), Some(100));
        // Real windows mean a subscription account, not a cap.
        let ultra = r#"{"five_hour":null,"seven_day":{"utilization":48,"resets_at":"2026-10-20T00:00:00Z"},"extra_usage":{"is_enabled":true,"monthly_limit":5000,"utilization":100}}"#;
        assert!(parse_usage_json(ultra, at("2026-10-14T01:20:00Z")).unwrap().spend.is_none());
        let sub = r#"{"five_hour":{"utilization":0,"resets_at":null},"extra_usage":{"is_enabled":true,"monthly_limit":5000,"utilization":9}}"#;
        assert!(parse_usage_json(sub, at("2026-10-14T01:20:00Z")).unwrap().spend.is_none());
        let off = r#"{"five_hour":null,"extra_usage":{"is_enabled":false,"utilization":4.91},"spend":{"percent":5,"enabled":false}}"#;
        assert!(parse_usage_json(off, at("2026-10-14T01:20:00Z")).is_err());
        let uncapped = r#"{"five_hour":null,"spend":{"percent":0,"enabled":true,"limit":null},"extra_usage":{"is_enabled":true,"monthly_limit":null}}"#;
        assert!(parse_usage_json(uncapped, at("2026-10-14T01:20:00Z")).is_err());
    }

    #[test]
    fn a_429_parks_for_exactly_its_retry_after() {
        let mut st = crate::usage::AccountState::default();
        st.record(1000, Err(UsageError::Throttled { retry_after_secs: Some(1353) }));
        assert_eq!(st.backoff.until(), Some(2353));
        // Without a retry-after: the usual 10-minute first step.
        let mut st = crate::usage::AccountState::default();
        st.record(1000, Err(UsageError::Throttled { retry_after_secs: None }));
        assert_eq!(st.backoff.until(), Some(1600));
        // An expired token waits for Claude Code; no backoff, not "logged out".
        let mut st = crate::usage::AccountState::default();
        st.record(1000, Err(UsageError::TokenExpired));
        assert_eq!(st.backoff.until(), None);
        assert!(!UsageError::TokenExpired.is_auth());
    }

    #[test]
    fn a_refused_token_backs_off_on_the_ladder() {
        let mut st = crate::usage::AccountState::default();
        st.record(1000, Err(UsageError::TokenRejected));
        assert_eq!(st.backoff.until(), Some(1600));
        st.record(1600, Err(UsageError::TokenRejected));
        assert_eq!(st.backoff.until(), Some(2800));
    }

    #[test]
    fn the_first_fresh_token_wins() {
        let tok = |a: &str, exp: i64| Some(Token { access: a.into(), expires_at_ms: Some(exp * 1000) });
        let now = 1_000_000;
        // Keychain expired, file fresh: the file.
        assert_eq!(pick_token([tok("kc", now - 10), tok("file", now + 3600)], now).unwrap().access, "file");
        // Both fresh: the first.
        assert_eq!(pick_token([tok("kc", now + 3600), tok("file", now + 3600)], now).unwrap().access, "kc");
        // Both expired: the first, so the caller reports it expired.
        let t = pick_token([None, tok("file", now - 10), tok("x", now - 5)], now).unwrap();
        assert_eq!(t.access, "file");
        assert!(t.expired(now));
        assert_eq!(pick_token([None, None], now), None);
    }

    #[test]
    fn honest_user_agent() {
        let ua = user_agent();
        assert!(ua.starts_with("clawdmeter/") && !ua.contains("claude-cli"), "{ua}");
        assert!(!ua.contains("/v"), "no leading v: {ua}");
    }

    #[test]
    fn status_codes() {
        let now = at("2026-10-14T01:20:00Z");
        assert_eq!(interpret(429, Some("1353"), "", now), Err(UsageError::Throttled { retry_after_secs: Some(1353) }));
        assert_eq!(interpret(429, None, "", now), Err(UsageError::Throttled { retry_after_secs: None }));
        assert_eq!(interpret(429, Some("soon"), "", now), Err(UsageError::Throttled { retry_after_secs: None }));
        assert_eq!(interpret(401, None, "", now), Err(UsageError::TokenRejected));
        assert!(matches!(interpret(500, None, "", now), Err(UsageError::BadOutput(_))));
        assert!(matches!(interpret(200, None, "{}", now), Err(UsageError::NoUsageLines(_))));
        assert!(matches!(interpret(200, None, "<html>", now), Err(UsageError::BadOutput(_))));
    }
}
