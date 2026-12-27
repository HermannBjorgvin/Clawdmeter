//! How the windows see the daemon.
//!
//! The tray process owns the daemon. The app window is its own GPUI process
//! (`clawdmeter --window [page]`), because GPUI ends its event loop when the
//! last window closes on Linux and Windows, and a tray app has no window most
//! of the time. There is only ever one window process (`window.lock`); the
//! tray switches it between pages rather than opening another. The two sides
//! talk through small files in the state dir, the same way the hook and the
//! daemon already do:
//!
//! - `app-status.json`: the tray process rewrites it whenever the status
//!   changes (and at least every few seconds, so the window can tell a live
//!   daemon from a dead one by `updated_at`).
//! - `app-commands`: the window appends one command per line; the tray
//!   process takes the file (rename, read, delete) every tick.
//! - `window-commands`: `show <page>` lines for the window process, taken the
//!   same way: bring the window to the front on that page.

use std::fs;
use std::io::{self, Write as _};
use std::path::PathBuf;

use clawdmeter_core::payload::reset_minute;
use clawdmeter_core::Paths;
use serde::{Deserialize, Serialize};

use crate::art::TrayState;
use crate::daemon::{FirmwareRequest, FirmwareUpdate, LinkState, ShotState, ShotStatus, Status};

/// `DATA_FRESH_MS` in the firmware: no write for this long reads as stale.
pub const DATA_FRESH_SECS: i64 = 90;
/// A status file older than this means the tray process isn't running.
pub const STATUS_ALIVE_SECS: i64 = 12;

/// `<state>/app-status.json`.
pub fn status_file(paths: &Paths) -> PathBuf {
    paths.state_dir.join("app-status.json")
}

/// `<state>/app-commands`.
pub fn commands_file(paths: &Paths) -> PathBuf {
    paths.state_dir.join("app-commands")
}

/// `<cache>/device-firmware.json`: what the last flash, `info` probe or
/// Bluetooth connection saw.
pub fn firmware_record_file(paths: &Paths) -> PathBuf {
    paths.cache_dir.join("device-firmware.json")
}

/// `<state>/firmware-update.json`: the image the window asks the tray to send
/// over Bluetooth (with [`AppCommand::FirmwareUpdate`]).
pub fn firmware_request_file(paths: &Paths) -> PathBuf {
    paths.state_dir.join("firmware-update.json")
}

/// Leave a request for the tray (then send [`AppCommand::FirmwareUpdate`]).
pub fn save_firmware_request(paths: &Paths, req: &FirmwareRequest) -> io::Result<()> {
    fs::create_dir_all(&paths.state_dir)?;
    fs::write(firmware_request_file(paths), serde_json::to_vec(req).map_err(io::Error::other)?)
}

/// The request the window left, if readable.
pub fn load_firmware_request(paths: &Paths) -> Option<FirmwareRequest> {
    serde_json::from_slice(&fs::read(firmware_request_file(paths)).ok()?).ok()
}

/// A screenshot request's outcome, for `clawdmeter screenshot`.
#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize)]
pub struct ShotSnapshot {
    /// The request it belongs to.
    pub id: u64,
    /// `taking` | `done` | `failed`.
    pub state: String,
    /// The picture's size (`done`).
    #[serde(default)]
    pub width: u16,
    /// Its height.
    #[serde(default)]
    pub height: u16,
    /// What went wrong (`failed`).
    #[serde(default)]
    pub error: Option<String>,
}

impl ShotSnapshot {
    fn from_status(s: &ShotStatus) -> Self {
        let base = ShotSnapshot { id: s.id, ..Default::default() };
        match &s.state {
            ShotState::Taking => ShotSnapshot { state: "taking".into(), ..base },
            ShotState::Done { width, height } => {
                ShotSnapshot { state: "done".into(), width: *width, height: *height, ..base }
            }
            ShotState::Failed(e) => ShotSnapshot { state: "failed".into(), error: Some(e.clone()), ..base },
        }
    }
}

/// A firmware update over Bluetooth, for the window.
#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize)]
pub struct UpdateSnapshot {
    /// The request it belongs to (`FirmwareRequest::id`).
    #[serde(default)]
    pub id: u64,
    /// `starting` | `confirming` | `sending` | `verifying` | `restarting` |
    /// `done` | `failed`.
    pub state: String,
    /// The version being installed.
    pub version: String,
    /// Bytes written to the board (while sending).
    #[serde(default)]
    pub done: u32,
    /// Image size (while sending).
    #[serde(default)]
    pub total: u32,
    /// What went wrong (`failed`).
    #[serde(default)]
    pub error: Option<String>,
    /// The board ran `version` before too (`restarting`, `done`).
    #[serde(default)]
    pub reinstall: bool,
}

impl UpdateSnapshot {
    fn from_update(id: u64, u: &FirmwareUpdate) -> Self {
        let s = |state: &str, version: &str| UpdateSnapshot {
            id,
            state: state.into(),
            version: version.into(),
            ..Default::default()
        };
        match u {
            FirmwareUpdate::Starting { version } => s("starting", version),
            FirmwareUpdate::Confirming { version } => s("confirming", version),
            FirmwareUpdate::Sending { version, done, total } => {
                UpdateSnapshot { done: *done, total: *total, ..s("sending", version) }
            }
            FirmwareUpdate::Verifying { version } => s("verifying", version),
            FirmwareUpdate::Restarting { version, reinstall, .. } => {
                UpdateSnapshot { reinstall: *reinstall, ..s("restarting", version) }
            }
            FirmwareUpdate::Done { version, reinstall, .. } => {
                UpdateSnapshot { reinstall: *reinstall, ..s("done", version) }
            }
            FirmwareUpdate::Failed { version, error, .. } => {
                UpdateSnapshot { error: Some(error.clone()), ..s("failed", version) }
            }
        }
    }

    /// Still going.
    pub fn running(&self) -> bool {
        !matches!(self.state.as_str(), "done" | "failed")
    }

    /// Share of the way through, 0 to 1.
    pub fn fraction(&self) -> f32 {
        match self.state.as_str() {
            "sending" if self.total > 0 => self.done as f32 / self.total as f32,
            "verifying" | "restarting" | "done" => 1.,
            _ => 0.,
        }
    }
}

/// One account's last poll error. A status file from an older build (errors
/// as `[dir, message]` pairs) still reads, as not retrying.
#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize)]
pub struct AccountError {
    /// Config dir.
    pub dir: String,
    /// What to tell the user.
    pub message: String,
    /// The app retries on its own (shown as "Retrying"); otherwise the user
    /// has to act.
    #[serde(default)]
    pub retrying: bool,
}

/// The window-facing view of [`Status`].
#[derive(Debug, Clone, Default, PartialEq, Serialize, Deserialize)]
pub struct StatusSnapshot {
    /// Unix seconds this snapshot was written.
    pub updated_at: i64,
    /// `connected` | `connecting` | `searching` | `no_adapter` | `starting`.
    pub link: String,
    /// Device address / id when connected.
    pub device_key: Option<String>,
    /// Device name when connected.
    pub device_name: Option<String>,
    /// Adapter problem text (`no_adapter`).
    pub link_detail: Option<String>,
    /// Account the device shows.
    pub account: Option<String>,
    /// Session % (`None` with no 5-hour limit).
    pub session_pct: Option<u32>,
    /// Weekly %.
    pub week_pct: Option<u32>,
    /// The session window has started.
    pub window_started: bool,
    /// The account has no 5-hour limit (verified Ultra): no session meter.
    #[serde(default)]
    pub no_session_limit: bool,
    /// Unix seconds the numbers were read (age = now - this).
    pub read_at: Option<i64>,
    /// Shown account missed three polls.
    pub stale: bool,
    /// Every account is logged out.
    pub logged_out: bool,
    /// Per-account errors.
    pub errors: Vec<AccountError>,
    /// Attention alert up.
    pub attention: bool,
    /// Hook activity 0-3.
    pub activity: u8,
    /// Sessions active in the last 5 min.
    pub sessions: u32,
    /// Hook events have been seen.
    pub hooks: bool,
    /// `claude` CLI in use.
    pub claude: Option<String>,
    /// Last successful device write.
    pub last_write_at: Option<i64>,
    /// Latest firmware release, when the update check found one.
    pub latest_firmware: Option<String>,
    /// Firmware the device last reported (flash or `info`).
    pub device_firmware: Option<String>,
    /// Tray state name (see [`TrayState`]).
    pub tray: String,
    /// The earliest a refresh can poll the shown account (the per-account
    /// gap and backoff); `None`: right away.
    #[serde(default)]
    pub refresh_at: Option<i64>,
    /// The usage endpoint blocked the shown account until then (a 429).
    #[serde(default)]
    pub paused_until: Option<i64>,
    /// The shown account is being polled.
    #[serde(default)]
    pub polling: bool,
    /// No tray icon: the window is the app, and closing it quits.
    #[serde(default)]
    pub windowed: bool,
    /// Unix seconds the session window resets (`None`: not started).
    #[serde(default)]
    pub session_resets_at: Option<i64>,
    /// Unix seconds the weekly window resets (`None`: unknown).
    #[serde(default)]
    pub week_resets_at: Option<i64>,
    /// Fable's weekly % of its own limit, drawn inside the weekly meter
    /// (`None`: unknown, no Fable limit, or a spend-capped account).
    #[serde(default)]
    pub fable_pct: Option<u32>,
    /// A spend-capped account: `session_pct` is the spend % (it can pass
    /// 100), and there is no session or weekly window to show.
    #[serde(default)]
    pub spend: bool,
    /// Unix seconds the spend period resets (`None`: unknown).
    #[serde(default)]
    pub spend_resets_at: Option<i64>,
    /// The shown account is a Codex account (a trial).
    #[serde(default)]
    pub codex: bool,
    /// Its reset credits held, when known.
    #[serde(default)]
    pub resets_held: Option<u32>,
    /// Unix seconds each held reset credit expires, soonest first (at most
    /// `ResetCredits::MAX_EXPIRIES`); empty when unknown.
    #[serde(default)]
    pub resets_expiries: Vec<i64>,
    /// The connected board's env, from its INFO characteristic (`None`: not
    /// connected, or firmware from before Bluetooth updates).
    #[serde(default)]
    pub device_env: Option<String>,
    /// The connected board's firmware version, from INFO.
    #[serde(default)]
    pub device_ver: Option<String>,
    /// The connected board's revision from INFO. Custom boards encode their display profile here.
    #[serde(default)]
    pub device_rev: Option<String>,
    /// The connected board takes firmware updates over Bluetooth (`None`:
    /// unknown, as for `device_env`).
    #[serde(default)]
    pub device_ota: Option<bool>,
    /// Its update slot in bytes (0: one app slot, USB only). With a slot
    /// and `device_ota` false, the board speaks a newer update protocol
    /// than this app.
    #[serde(default)]
    pub device_ota_slot: Option<u32>,
    /// It can draw Voxel World (`None`: unknown, as for `device_env`).
    #[serde(default)]
    pub device_voxel: Option<bool>,
    /// A firmware update over Bluetooth, running or just finished.
    #[serde(default)]
    pub firmware_update: Option<UpdateSnapshot>,
    /// Screenshot requests (`clawdmeter screenshot`), running or finished in
    /// the last minute.
    #[serde(default, skip_serializing_if = "Vec::is_empty")]
    pub screenshots: Vec<ShotSnapshot>,
}

impl StatusSnapshot {
    /// Build from the daemon's status.
    pub fn from_status(s: &Status, now: i64) -> Self {
        let (link, device_key, device_name, link_detail) = match &s.link {
            LinkState::Starting => ("starting", None, None, None),
            LinkState::NoAdapter(e) => ("no_adapter", None, None, Some(e.clone())),
            LinkState::Searching => ("searching", None, None, None),
            LinkState::Connecting => ("connecting", None, None, None),
            LinkState::Connected { key, name } => ("connected", Some(key.clone()), name.clone(), None),
        };
        let e = &s.engine;
        let reading = e.reading.as_ref();
        // Credits that expired since the poll are gone (`ResetCredits::at`).
        let resets = reading
            .and_then(|r| r.resets.as_ref())
            .map(|c| chrono::DateTime::from_timestamp(now, 0).map_or_else(|| c.clone(), |at| c.at(at)));
        StatusSnapshot {
            updated_at: now,
            link: link.into(),
            device_key,
            device_name,
            link_detail,
            account: e.active_account.as_ref().map(|p| p.display().to_string()),
            session_pct: reading.filter(|r| !r.no_session_limit()).map(|r| r.session_pct()),
            week_pct: reading.and_then(|r| r.week.as_ref()).map(|w| w.pct),
            window_started: reading.is_some_and(|r| r.window_started()),
            no_session_limit: reading.is_some_and(|r| r.no_session_limit()),
            read_at: e.age_secs.map(|a| now - a),
            stale: e.stale,
            logged_out: e.logged_out,
            errors: e
                .errors
                .iter()
                .map(|x| AccountError {
                    dir: x.dir.display().to_string(),
                    message: x.message.clone(),
                    retrying: x.retrying,
                })
                .collect(),
            attention: e.attention,
            activity: e.activity,
            sessions: e.sessions,
            hooks: e.hooks,
            claude: s.claude.as_ref().map(|p| p.display().to_string()),
            last_write_at: s.last_write_at,
            latest_firmware: None,
            device_firmware: None,
            tray: format!("{:?}", tray_state(s, now)),
            refresh_at: e.refresh_at,
            paused_until: e.paused_until,
            polling: e.polling,
            windowed: false,
            session_resets_at: reading.and_then(|r| r.session.as_ref()).and_then(|w| w.resets_at).map(reset_minute),
            week_resets_at: reading.and_then(|r| r.week.as_ref()).and_then(|w| w.resets_at).map(reset_minute),
            fable_pct: reading.filter(|r| !r.is_spend_only()).and_then(|r| r.fable()).map(|w| w.pct),
            spend: reading.is_some_and(|r| r.meter_kind() == clawdmeter_core::usage::MeterKind::Spend),
            spend_resets_at: reading
                .filter(|r| r.meter_kind() == clawdmeter_core::usage::MeterKind::Spend)
                .and_then(|r| r.spend.as_ref())
                .and_then(|sp| sp.resets_at)
                .map(reset_minute),
            codex: reading.is_some_and(|r| r.provider == clawdmeter_core::usage::Provider::Codex),
            resets_held: resets.as_ref().map(|c| c.held),
            resets_expiries: resets.map(|c| c.expiries.iter().map(|t| t.timestamp()).collect()).unwrap_or_default(),
            device_env: s.device.as_ref().map(|d| d.env.clone()),
            device_ver: s.device.as_ref().map(|d| d.ver.clone()),
            device_rev: s.device.as_ref().filter(|d| !d.rev.is_empty()).map(|d| d.rev.clone()),
            device_ota: s.device.as_ref().map(clawdmeter_ble::DeviceInfo::can_update),
            device_ota_slot: s.device.as_ref().map(|d| d.ota_slot),
            device_voxel: s.device.as_ref().map(clawdmeter_ble::DeviceInfo::can_voxel),
            firmware_update: s.firmware_update.as_ref().map(|u| UpdateSnapshot::from_update(s.firmware_update_id, u)),
            screenshots: s.screenshots.iter().map(ShotSnapshot::from_status).collect(),
        }
    }

    /// The reset credits held, where every surface shows them (the device's
    /// Resets card, the Overview, both trays): a weekly-only Codex plan
    /// whose count is known. With a 5-hour window the week takes that place.
    pub fn shown_resets(&self) -> Option<u32> {
        self.resets_held.filter(|_| self.codex && self.no_session_limit)
    }

    /// Fable's % for the strip inside the Weekly bar, where the Overview and
    /// the macOS tray panel draw it (as the device does): a Claude account's
    /// weekly meter, never a Codex account's (Fable is Claude's) or a
    /// spend-capped one's (no weekly bar).
    pub fn shown_fable(&self) -> Option<u32> {
        self.fable_pct.filter(|_| !self.codex && !self.spend)
    }

    /// Fable's own number beside the Weekly meter, "Fable 40%": on the
    /// Overview and the macOS tray panel at the right of its reset line, in
    /// the Linux/Windows Weekly row, in the tray icon's tooltip and, with
    /// `menu_bar_usage`, in the menu bar. The strip's rule
    /// ([`Self::shown_fable`]), beside a weekly reading only, and at 0 %
    /// too, where the strip has nothing to draw.
    pub fn fable_label(&self) -> Option<String> {
        self.week_pct?;
        self.shown_fable().map(|p| format!("Fable {p}%"))
    }

    /// Seconds since the numbers were read.
    pub fn age(&self, now: i64) -> Option<i64> {
        self.read_at.map(|t| (now - t).max(0))
    }

    /// Equal apart from `updated_at`.
    pub fn same_content(&self, other: &StatusSnapshot) -> bool {
        StatusSnapshot { updated_at: 0, ..self.clone() } == StatusSnapshot { updated_at: 0, ..other.clone() }
    }

    /// The tray process is alive (the file was refreshed recently).
    pub fn alive(&self, now: i64) -> bool {
        now - self.updated_at <= STATUS_ALIVE_SECS
    }

    /// Parsed tray state.
    pub fn tray_state(&self) -> TrayState {
        match self.tray.as_str() {
            "Connected" => TrayState::Connected,
            "Stale" => TrayState::Stale,
            "AuthError" => TrayState::AuthError,
            "Attention" => TrayState::Attention,
            _ => TrayState::Searching,
        }
    }

    /// An update is available for the device.
    pub fn update_available(&self) -> Option<&str> {
        self.update_for(self.device_firmware.as_deref())
    }

    /// Compare against the selected board, which may be on USB while another is paired.
    pub(crate) fn update_for(&self, installed: Option<&str>) -> Option<&str> {
        let latest = self.latest_firmware.as_deref()?;
        use clawdmeter_flash::release;
        release::check_firmware(release::installer_version(), latest).ok()?;
        match installed {
            // Local builds report `dev` (CLAWD_VERSION's default): not a
            // release, so nothing to compare against.
            Some(have) if !have.trim_start_matches(['v', 'V']).starts_with(|c: char| c.is_ascii_digit()) => None,
            Some(have) if !clawdmeter_flash::manifest::is_newer(latest, have) => None,
            Some(_) => Some(latest),
            None => None,
        }
    }

    /// The tag of a release newer than this app at `app_version`. The update
    /// check stores one tag for the firmware and the app: they ship together.
    pub fn app_update(&self, app_version: &str) -> Option<String> {
        let latest = clawdmeter_flash::release::release_tag(self.latest_firmware.as_deref()?)?;
        clawdmeter_flash::manifest::is_newer(&latest, app_version).then_some(latest)
    }
}

/// Attention wins, then auth, then the link, then freshness.
pub fn tray_state(s: &Status, now: i64) -> TrayState {
    if s.engine.attention {
        return TrayState::Attention;
    }
    if s.engine.logged_out {
        return TrayState::AuthError;
    }
    if !matches!(s.link, LinkState::Connected { .. }) {
        return TrayState::Searching;
    }
    let fresh = s.last_write_at.is_some_and(|t| now - t <= DATA_FRESH_SECS);
    if s.engine.stale || s.engine.reading.is_none() || !fresh {
        TrayState::Stale
    } else {
        TrayState::Connected
    }
}

/// Write atomically (tmp + rename).
pub fn write_status(paths: &Paths, snap: &StatusSnapshot) -> io::Result<()> {
    fs::create_dir_all(&paths.state_dir)?;
    let path = status_file(paths);
    let tmp = path.with_extension("json.tmp");
    fs::write(&tmp, serde_json::to_vec(snap).map_err(io::Error::other)?)?;
    fs::rename(tmp, path)
}

/// Read the latest snapshot (None when missing or unreadable).
pub fn read_status(paths: &Paths) -> Option<StatusSnapshot> {
    serde_json::from_slice(&fs::read(status_file(paths)).ok()?).ok()
}

/// Requests a window sends to the tray process.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum AppCommand {
    /// Poll `/usage` now.
    Refresh,
    /// Drop the BLE link and look again.
    Reconnect,
    /// Forget the cached device address, then look again.
    Forget,
    /// Open the app window on a page (see [`crate::Page::parse`]).
    Open(String),
    /// Re-run the firmware update check now.
    CheckUpdate,
    /// The config file changed: re-read it now, not at the next periodic
    /// re-read, so a device setting reaches the device at once.
    SettingsChanged,
    /// Send the firmware in [`firmware_request_file`] to the board over
    /// Bluetooth.
    FirmwareUpdate,
    /// Stop that update.
    CancelFirmwareUpdate,
    /// Take a screenshot of the board over Bluetooth into
    /// [`shot_file`]; the outcome shows in the status under `id`.
    Screenshot {
        /// Tells the outcome apart from other requests'.
        id: u64,
    },
    /// Stop the daemon and exit.
    Quit,
}

impl AppCommand {
    /// Wire form, one line.
    pub fn encode(&self) -> String {
        match self {
            AppCommand::Refresh => "refresh".into(),
            AppCommand::Reconnect => "reconnect".into(),
            AppCommand::Forget => "forget".into(),
            AppCommand::Open(w) => format!("open {w}"),
            AppCommand::CheckUpdate => "check-update".into(),
            AppCommand::SettingsChanged => "settings-changed".into(),
            AppCommand::FirmwareUpdate => "firmware-update".into(),
            AppCommand::CancelFirmwareUpdate => "cancel-firmware-update".into(),
            AppCommand::Screenshot { id } => format!("screenshot {id}"),
            AppCommand::Quit => "quit".into(),
        }
    }

    /// Parse one line.
    pub fn decode(line: &str) -> Option<Self> {
        let mut it = line.split_whitespace();
        Some(match (it.next()?, it.next()) {
            ("refresh", None) => AppCommand::Refresh,
            ("reconnect", None) => AppCommand::Reconnect,
            ("forget", None) => AppCommand::Forget,
            ("open", Some(w)) if crate::Page::parse(w).is_some() => AppCommand::Open(w.to_owned()),
            ("check-update", None) => AppCommand::CheckUpdate,
            // Nothing after the id: a path there is a form no app reads.
            ("screenshot", Some(id)) if it.clone().next().is_none() => AppCommand::Screenshot { id: id.parse().ok()? },
            ("settings-changed", None) => AppCommand::SettingsChanged,
            ("firmware-update", None) => AppCommand::FirmwareUpdate,
            ("cancel-firmware-update", None) => AppCommand::CancelFirmwareUpdate,
            ("quit", None) => AppCommand::Quit,
            _ => return None,
        })
    }
}

/// Append a command for the tray process.
pub fn send_command(paths: &Paths, cmd: &AppCommand) -> io::Result<()> {
    fs::create_dir_all(&paths.state_dir)?;
    let mut f = fs::OpenOptions::new().create(true).append(true).open(commands_file(paths))?;
    writeln!(f, "{}", cmd.encode())
}

/// Take every pending command. The file is renamed first, so a window that
/// opens it after the rename starts a fresh one; a window that opened it
/// just before can still lose its line to the removal. For
/// `settings-changed` that only means waiting for the daemon's periodic
/// re-read.
pub fn take_commands(paths: &Paths) -> Vec<AppCommand> {
    let path = commands_file(paths);
    let taking = path.with_extension("taking");
    if fs::rename(&path, &taking).is_err() {
        return Vec::new();
    }
    let text = fs::read_to_string(&taking).unwrap_or_default();
    let _ = fs::remove_file(&taking);
    text.lines().filter_map(AppCommand::decode).collect()
}

/// `<state>/screenshot-<id>.png`: where the tray saves the screenshot
/// `clawdmeter screenshot` asked for under `id`, for the command to move
/// where it's wanted. The tray writes only into its own state dir, so the
/// command's path never has to cross the queue, and macOS never asks the app
/// for a protected folder.
pub fn shot_file(paths: &Paths, id: u64) -> PathBuf {
    paths.state_dir.join(format!("screenshot-{id}.png"))
}

/// `<state>/app.lock`: held for the life of the process that runs the daemon.
pub fn lock_file(paths: &Paths) -> PathBuf {
    paths.state_dir.join("app.lock")
}

/// Take the single-instance lock. `Ok(None)` means another tray or
/// `--daemon` process already runs the daemon (two would fight over the BLE
/// link and the command file). Keep the returned file open; the OS releases
/// the lock when the process exits, however it exits.
pub fn acquire_instance_lock(paths: &Paths) -> io::Result<Option<fs::File>> {
    fs::create_dir_all(&paths.state_dir)?;
    let f = fs::OpenOptions::new().create(true).truncate(false).write(true).open(lock_file(paths))?;
    match f.try_lock() {
        Ok(()) => Ok(Some(f)),
        Err(fs::TryLockError::WouldBlock) => Ok(None),
        Err(fs::TryLockError::Error(e)) => Err(e),
    }
}

/// `<state>/window-commands`.
pub fn window_commands_file(paths: &Paths) -> PathBuf {
    paths.state_dir.join("window-commands")
}

/// `<state>/window.lock`: held by the app window process.
pub fn window_lock_file(paths: &Paths) -> PathBuf {
    paths.state_dir.join("window.lock")
}

/// Ask the running window process to come to the front on `page`.
pub fn send_window_command(paths: &Paths, page: crate::Page) -> io::Result<()> {
    fs::create_dir_all(&paths.state_dir)?;
    let mut f = fs::OpenOptions::new().create(true).append(true).open(window_commands_file(paths))?;
    writeln!(f, "show {}", page.as_str())
}

/// Take every pending `show <page>` (rename first, as [`take_commands`]).
pub fn take_window_commands(paths: &Paths) -> Vec<crate::Page> {
    let path = window_commands_file(paths);
    let taking = path.with_extension("taking");
    if fs::rename(&path, &taking).is_err() {
        return Vec::new();
    }
    let text = fs::read_to_string(&taking).unwrap_or_default();
    let _ = fs::remove_file(&taking);
    text.lines().filter_map(|l| l.strip_prefix("show ")).filter_map(|p| crate::Page::parse(p.trim())).collect()
}

/// Take the window lock. `Ok(None)`: a window process is already running
/// (send it a [`send_window_command`] instead). Keep the file open.
pub fn acquire_window_lock(paths: &Paths) -> io::Result<Option<fs::File>> {
    fs::create_dir_all(&paths.state_dir)?;
    let f = fs::OpenOptions::new().create(true).truncate(false).write(true).open(window_lock_file(paths))?;
    match f.try_lock() {
        Ok(()) => Ok(Some(f)),
        Err(fs::TryLockError::WouldBlock) => Ok(None),
        Err(fs::TryLockError::Error(e)) => Err(e),
    }
}

/// Whether some process has the app window open (holds the window lock).
pub fn window_open_elsewhere(paths: &Paths) -> bool {
    matches!(acquire_window_lock(paths), Ok(None))
}

/// What the device last told us about its firmware.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct FirmwareRecord {
    /// Stable board preset ID reported as `env`.
    pub env: String,
    /// Version.
    pub ver: String,
    /// It can draw Voxel World. Only INFO over Bluetooth says so.
    #[serde(default)]
    pub voxel: bool,
}

impl FirmwareRecord {
    /// A board seen or flashed over USB, which doesn't say whether it can
    /// draw Voxel World: as last known for the same board, unless its
    /// firmware is now older than the one that could.
    pub fn over_usb(paths: &Paths, env: String, ver: String) -> Self {
        let voxel = load_firmware_record(paths).is_some_and(|known| {
            known.voxel && known.env == env && !clawdmeter_flash::manifest::is_newer(&known.ver, &ver)
        });
        FirmwareRecord { env, ver, voxel }
    }
}

/// Remember what the device said (on a connection, after a flash or an `info` probe).
pub fn save_firmware_record(paths: &Paths, rec: &FirmwareRecord) -> io::Result<()> {
    fs::create_dir_all(&paths.cache_dir)?;
    fs::write(firmware_record_file(paths), serde_json::to_vec(rec).map_err(io::Error::other)?)
}

/// The remembered firmware, if any.
pub fn load_firmware_record(paths: &Paths) -> Option<FirmwareRecord> {
    let mut rec: FirmwareRecord = serde_json::from_slice(&fs::read(firmware_record_file(paths)).ok()?).ok()?;
    rec.env = clawdmeter_flash::manifest::current_env(&rec.env).to_owned();
    Some(rec)
}

/// `<cache>/latest-release`: tag of the last release the update check saw.
pub fn latest_release_file(paths: &Paths) -> PathBuf {
    paths.cache_dir.join("latest-release")
}

/// Read the cached latest release tag.
pub fn load_latest_release(paths: &Paths) -> Option<String> {
    fs::read_to_string(latest_release_file(paths)).ok().map(|s| s.trim().to_owned()).filter(|s| !s.is_empty())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn window_open_elsewhere_follows_the_lock() {
        let dir = std::env::temp_dir().join(format!("clawdmeter-winlock-{}", std::process::id()));
        let paths = Paths::under(&dir);
        assert!(!window_open_elsewhere(&paths));
        let held = acquire_window_lock(&paths).unwrap().expect("free");
        assert!(window_open_elsewhere(&paths));
        drop(held);
        assert!(!window_open_elsewhere(&paths));
        let _ = fs::remove_dir_all(dir);
    }
    use clawdmeter_core::usage::{SessionLimit, UsageReading, Window};
    use clawdmeter_core::EngineStatus;

    fn status(link: LinkState, reading: bool, last_write: Option<i64>) -> Status {
        Status {
            link,
            engine: EngineStatus {
                reading: reading.then(|| UsageReading {
                    session: Some(Window { pct: 3, resets_at: None }),
                    week: Some(Window { pct: 12, resets_at: None }),
                    ..Default::default()
                }),
                ..Default::default()
            },
            last_write_at: last_write,
            ..Default::default()
        }
    }

    fn connected() -> LinkState {
        LinkState::Connected { key: "AA:BB".into(), name: Some("Clawdmeter".into()) }
    }

    #[test]
    fn reset_credits_show_on_a_weekly_only_codex_plan_until_they_expire() {
        use clawdmeter_core::usage::{Provider, ResetCredits, SessionLimit};
        let day =
            |d: u32| chrono::NaiveDate::from_ymd_opt(2026, 12, d).unwrap().and_hms_opt(12, 0, 0).unwrap().and_utc();
        let mut s = status(connected(), true, None);
        s.engine.reading = Some(UsageReading {
            week: Some(Window { pct: 20, resets_at: None }),
            session_limit: SessionLimit::Absent,
            provider: Provider::Codex,
            resets: Some(ResetCredits { held: 3, expiries: vec![day(1), day(5), day(12)] }),
            ..Default::default()
        });
        let snap = StatusSnapshot::from_status(&s, day(1).timestamp() - 60);
        assert_eq!((snap.shown_resets(), snap.resets_expiries.len()), (Some(3), 3));
        // Kept past the soonest expiry (no poll since): that credit is gone.
        let later = StatusSnapshot::from_status(&s, day(2).timestamp());
        assert_eq!(
            (later.shown_resets(), later.resets_expiries),
            (Some(2), vec![day(5).timestamp(), day(12).timestamp()])
        );
        // Only a weekly-only Codex plan with a known count shows them.
        assert_eq!(StatusSnapshot { no_session_limit: false, ..snap.clone() }.shown_resets(), None);
        assert_eq!(StatusSnapshot { codex: false, ..snap.clone() }.shown_resets(), None);
        assert_eq!(StatusSnapshot { resets_held: None, ..snap }.shown_resets(), None);
    }

    #[test]
    fn tray_state_priorities() {
        let now = 1_000;
        assert_eq!(tray_state(&status(connected(), true, Some(now - 10)), now), TrayState::Connected);
        assert_eq!(tray_state(&status(connected(), true, Some(now - 91)), now), TrayState::Stale);
        assert_eq!(tray_state(&status(connected(), false, Some(now)), now), TrayState::Stale);
        assert_eq!(tray_state(&status(LinkState::Searching, true, Some(now)), now), TrayState::Searching);
        let mut s = status(connected(), true, Some(now));
        s.engine.logged_out = true;
        assert_eq!(tray_state(&s, now), TrayState::AuthError);
        s.engine.attention = true;
        assert_eq!(tray_state(&s, now), TrayState::Attention);
    }

    #[test]
    fn account_error_reads_old_pairs() {
        let old: Vec<AccountError> = serde_json::from_str(r#"[["/h/.claude","Not logged in."]]"#).unwrap();
        assert_eq!(
            old[0],
            AccountError { dir: "/h/.claude".into(), message: "Not logged in.".into(), retrying: false }
        );
        let e = AccountError { dir: "/d".into(), message: "m".into(), retrying: true };
        let back: AccountError = serde_json::from_str(&serde_json::to_string(&e).unwrap()).unwrap();
        assert_eq!(back, e);
    }

    #[test]
    fn snapshot_roundtrip() {
        let dir = std::env::temp_dir().join(format!("clawdmeter-ipc-{}", std::process::id()));
        let paths = Paths::under(&dir);
        let snap = StatusSnapshot::from_status(&status(connected(), true, Some(990)), 1_000);
        assert_eq!(snap.tray_state(), TrayState::Connected);
        assert_eq!((snap.session_pct, snap.week_pct), (Some(3), Some(12)));
        write_status(&paths, &snap).unwrap();
        let back = read_status(&paths).unwrap();
        assert_eq!(back, snap);
        assert!(back.alive(1_003));
        assert!(!back.alive(1_000 + STATUS_ALIVE_SECS + 1));
        let _ = fs::remove_dir_all(dir);
    }

    #[test]
    fn fable_rides_with_the_week() {
        let mut s = status(connected(), true, Some(990));
        let r = s.engine.reading.as_mut().unwrap();
        r.models = vec![
            ("Opus".into(), Window { pct: 9, resets_at: None }),
            ("FABLE".into(), Window { pct: 40, resets_at: None }),
        ];
        let snap = StatusSnapshot::from_status(&s, 1_000);
        assert_eq!(snap.fable_pct, Some(40));
        assert_eq!(snap.shown_fable(), Some(40), "drawn in the Weekly bar");
        // Never on a Codex account's bar or a spend-capped one's, whatever
        // the snapshot carries.
        assert_eq!(StatusSnapshot { codex: true, ..snap.clone() }.shown_fable(), None);
        assert_eq!(StatusSnapshot { spend: true, ..snap.clone() }.shown_fable(), None);
        // Its number goes where the strip goes, a real 0 % included (no
        // strip there), and only beside a weekly reading.
        assert_eq!(snap.fable_label().as_deref(), Some("Fable 40%"));
        assert_eq!(StatusSnapshot { fable_pct: Some(0), ..snap.clone() }.fable_label().as_deref(), Some("Fable 0%"));
        assert_eq!(
            StatusSnapshot { fable_pct: Some(104), ..snap.clone() }.fable_label().as_deref(),
            Some("Fable 104%")
        );
        assert_eq!(StatusSnapshot { fable_pct: None, ..snap.clone() }.fable_label(), None, "unknown is never 0 %");
        assert_eq!(StatusSnapshot { week_pct: None, ..snap.clone() }.fable_label(), None);
        assert_eq!(StatusSnapshot { codex: true, ..snap.clone() }.fable_label(), None);
        assert_eq!(StatusSnapshot { spend: true, ..snap.clone() }.fable_label(), None);
        // A status file from before the field reads as unknown.
        let mut old = serde_json::to_value(&snap).unwrap();
        old.as_object_mut().unwrap().remove("fable_pct");
        assert_eq!(serde_json::from_value::<StatusSnapshot>(old).unwrap().fable_pct, None);
        // A spend-capped account has no weekly meter.
        let r = s.engine.reading.as_mut().unwrap();
        (r.session, r.week) = (None, None);
        r.spend = Some(clawdmeter_core::usage::Spend { pct: 20, resets_at: None, period: None });
        assert_eq!(StatusSnapshot::from_status(&s, 1_000).fable_pct, None);
    }

    #[test]
    fn no_session_limit_has_no_session_meter() {
        let mut s = status(connected(), true, Some(990));
        let r = s.engine.reading.as_mut().unwrap();
        (r.session, r.session_limit) = (None, SessionLimit::Absent);
        let snap = StatusSnapshot::from_status(&s, 1_000);
        assert!(snap.no_session_limit);
        assert_eq!((snap.session_pct, snap.week_pct), (None, Some(12)));
        assert_eq!(snap.fable_pct, None, "no Fable window: no overlay");
        // A snapshot from before the field: an ordinary account.
        let mut old = serde_json::to_value(&snap).unwrap();
        old.as_object_mut().unwrap().remove("no_session_limit");
        assert!(!serde_json::from_value::<StatusSnapshot>(old).unwrap().no_session_limit);
    }

    #[test]
    fn screenshot_outcomes_reach_the_status_file() {
        use crate::daemon::{ShotState, ShotStatus};
        let mut s = status(connected(), true, None);
        let snap = StatusSnapshot::from_status(&s, 1000);
        assert!(snap.screenshots.is_empty());
        assert!(!String::from_utf8(serde_json::to_vec(&snap).unwrap()).unwrap().contains("screenshots"));
        s.screenshots = vec![
            ShotStatus { id: 1, state: ShotState::Done { width: 480, height: 368 }, at: 990 },
            ShotStatus { id: 2, state: ShotState::Failed("nope".into()), at: 995 },
            ShotStatus { id: 3, state: ShotState::Taking, at: 999 },
        ];
        let snap = StatusSnapshot::from_status(&s, 1000);
        let got: Vec<_> =
            snap.screenshots.iter().map(|x| (x.id, x.state.as_str(), x.width, x.height, x.error.as_deref())).collect();
        assert_eq!(
            got,
            vec![(1, "done", 480, 368, None), (2, "failed", 0, 0, Some("nope")), (3, "taking", 0, 0, None)]
        );
        let back: StatusSnapshot = serde_json::from_slice(&serde_json::to_vec(&snap).unwrap()).unwrap();
        assert_eq!(back, snap);
    }

    #[test]
    fn bluetooth_revision_reaches_the_device_page() {
        let mut s = status(connected(), true, None);
        s.device =
            clawdmeter_ble::DeviceInfo::parse(br#"{"env":"diy_esp32","ver":"dev","rev":"spi1-000612170f020420ab"}"#);
        let snap = StatusSnapshot::from_status(&s, 1000);
        assert_eq!(snap.device_rev.as_deref(), Some("spi1-000612170f020420ab"));

        // Older trays did not include the revision.
        let mut old = serde_json::to_value(&snap).unwrap();
        old.as_object_mut().unwrap().remove("device_rev");
        assert_eq!(serde_json::from_value::<StatusSnapshot>(old).unwrap().device_rev, None);
    }

    #[test]
    fn a_boards_voxel_world_is_remembered() {
        let mut s = status(connected(), true, None);
        s.device = clawdmeter_ble::DeviceInfo::parse(br#"{"env":"waveshare_amoled_175","ver":"v3.1.0","vw":1}"#);
        let snap = StatusSnapshot::from_status(&s, 1000);
        assert_eq!(snap.device_voxel, Some(true));
        s.device = clawdmeter_ble::DeviceInfo::parse(br#"{"env":"waveshare_amoled_175","ver":"v3.0.0"}"#);
        assert_eq!(StatusSnapshot::from_status(&s, 1000).device_voxel, Some(false));
        s.device = None;
        assert_eq!(StatusSnapshot::from_status(&s, 1000).device_voxel, None);

        let dir = std::env::temp_dir().join(format!("clawdmeter-voxelrec-{}", std::process::id()));
        let paths = Paths::under(&dir);
        let usb = |env: &str, ver: &str| FirmwareRecord::over_usb(&paths, env.into(), ver.into()).voxel;
        assert!(!usb("waveshare_amoled_175", "3.1.0"), "nothing known yet");
        // A record from before the field.
        fs::create_dir_all(&paths.cache_dir).unwrap();
        fs::write(firmware_record_file(&paths), br#"{"env":"waveshare_amoled_175","ver":"v3.1.0"}"#).unwrap();
        assert!(!load_firmware_record(&paths).unwrap().voxel);
        let rec = FirmwareRecord { env: "waveshare_amoled_175".into(), ver: "v3.1.0".into(), voxel: true };
        save_firmware_record(&paths, &rec).unwrap();
        assert_eq!(load_firmware_record(&paths), Some(rec));
        assert!(usb("waveshare_amoled_175", "3.1.0") && usb("waveshare_amoled_175", "3.2.0"));
        assert!(!usb("waveshare_amoled_175", "3.0.0"), "flashed back to one that may not have it");
        assert!(!usb("waveshare_lcd_4", "3.1.0"), "another board");
        let _ = fs::remove_dir_all(dir);
    }

    #[test]
    fn a_bluetooth_update_reaches_the_window() {
        let info = clawdmeter_ble::DeviceInfo::parse(
            br#"{"env":"waveshare_amoled_216","ver":"v1.9.0","ota":3342336,"otav":1}"#,
        );
        let mut s = status(connected(), true, None);
        s.device = info;
        s.firmware_update = Some(FirmwareUpdate::Sending { version: "v1.10.0".into(), done: 512, total: 2048 });
        s.firmware_update_id = 42;
        let snap = StatusSnapshot::from_status(&s, 1000);
        assert_eq!(snap.device_env.as_deref(), Some("waveshare_amoled_216"));
        assert_eq!(snap.device_ver.as_deref(), Some("v1.9.0"));
        assert_eq!(snap.device_ota, Some(true));
        let u = snap.firmware_update.clone().unwrap();
        assert_eq!((u.id, u.state.as_str(), u.fraction()), (42, "sending", 0.25));
        assert!(u.running());
        let back: StatusSnapshot = serde_json::from_slice(&serde_json::to_vec(&snap).unwrap()).unwrap();
        assert_eq!(back, snap);

        s.firmware_update = Some(FirmwareUpdate::Failed { version: "v1.10.0".into(), error: "nope".into(), at: 1 });
        let u = StatusSnapshot::from_status(&s, 1000).firmware_update.unwrap();
        assert_eq!((u.state.as_str(), u.error.as_deref(), u.running()), ("failed", Some("nope"), false));
        s.device = None;
        assert_eq!(StatusSnapshot::from_status(&s, 1000).device_ota, None, "unknown, not USB-only");

        let dir = std::env::temp_dir().join(format!("clawdmeter-fwreq-{}", std::process::id()));
        let paths = Paths::under(&dir);
        assert_eq!(load_firmware_request(&paths), None);
        let req = FirmwareRequest {
            device_key: "AA".into(),
            image: dir.join("a b/fw.bin"),
            env: "waveshare_amoled_216".into(),
            version: "v1.10.0".into(),
            sha256: "00".into(),
            id: 7,
        };
        save_firmware_request(&paths, &req).unwrap();
        assert_eq!(load_firmware_request(&paths), Some(req), "a path with a space survives");
        let _ = fs::remove_dir_all(dir);
    }

    #[test]
    fn commands_roundtrip_and_take() {
        let dir = std::env::temp_dir().join(format!("clawdmeter-cmd-{}", std::process::id()));
        let paths = Paths::under(&dir);
        let cmds = [
            AppCommand::Refresh,
            AppCommand::Open("hooks".into()),
            AppCommand::Forget,
            AppCommand::SettingsChanged,
            AppCommand::FirmwareUpdate,
            AppCommand::CancelFirmwareUpdate,
            AppCommand::Screenshot { id: 7 },
            AppCommand::Quit,
        ];
        for c in &cmds {
            assert_eq!(AppCommand::decode(&c.encode()).as_ref(), Some(c));
            send_command(&paths, c).unwrap();
        }
        assert_eq!(AppCommand::decode("open nowhere"), None);
        assert_eq!(AppCommand::decode("rm -rf"), None);
        assert_eq!(AppCommand::decode("screenshot 7 /tmp/a.png"), None);
        assert_eq!(AppCommand::decode("screenshot seven"), None);
        assert_eq!(take_commands(&paths), cmds.to_vec());
        assert!(take_commands(&paths).is_empty());
        let _ = fs::remove_dir_all(dir);
    }

    #[test]
    fn window_commands_and_lock() {
        let dir = std::env::temp_dir().join(format!("clawdmeter-win-{}", std::process::id()));
        let paths = Paths::under(&dir);
        send_window_command(&paths, crate::Page::Hooks).unwrap();
        send_window_command(&paths, crate::Page::Flash).unwrap();
        assert_eq!(take_window_commands(&paths), [crate::Page::Hooks, crate::Page::Flash]);
        assert!(take_window_commands(&paths).is_empty());
        let first = acquire_window_lock(&paths).unwrap();
        assert!(first.is_some());
        assert!(acquire_window_lock(&paths).unwrap().is_none());
        drop(first);
        let _ = fs::remove_dir_all(dir);
    }

    #[test]
    fn instance_lock_is_exclusive() {
        let dir = std::env::temp_dir().join(format!("clawdmeter-lock-{}", std::process::id()));
        let paths = Paths::under(&dir);
        let first = acquire_instance_lock(&paths).unwrap();
        assert!(first.is_some());
        assert!(acquire_instance_lock(&paths).unwrap().is_none());
        drop(first);
        // A process another test starts at this moment (the hooks tests run
        // `sh`) can hold the lock's open file until it is under way, so the
        // lock may outlive the drop by a moment (about 0.4 ms, measured).
        let start = std::time::Instant::now();
        while acquire_instance_lock(&paths).unwrap().is_none() {
            assert!(start.elapsed() < std::time::Duration::from_secs(5), "the lock outlived its file");
            std::thread::sleep(std::time::Duration::from_millis(1));
        }
        let _ = fs::remove_dir_all(dir);
    }

    #[test]
    fn update_available_needs_a_known_device_version() {
        let mut s = StatusSnapshot { latest_firmware: Some("v3.0.0".into()), ..Default::default() };
        assert_eq!(s.update_available(), None);
        s.device_firmware = Some("2.8.2".into());
        assert_eq!(s.update_available(), Some("v3.0.0"));
        s.device_firmware = Some("3.0.0".into());
        assert_eq!(s.update_available(), None);
        assert_eq!(s.update_for(Some("2.9.1")), Some("v3.0.0"));
        s.latest_firmware = Some("v4.0.0".into());
        assert_eq!(s.update_available(), None, "only the desktop update is available");
        assert_eq!(s.update_for(Some("2.9.1")), None, "the selected USB board also needs a compatible app");
        assert_eq!(s.app_update("3.0.0").as_deref(), Some("v4.0.0"));
        s.latest_firmware = Some("v2.9.1".into());
        assert_eq!(s.update_for(Some("2.8.0")), None, "ignore a cached legacy catalog");
        s.latest_firmware = Some("v3.0.0".into());
        s.device_firmware = Some("dev".into());
        assert_eq!(s.update_available(), None, "a local build is not offered a release");
    }

    #[test]
    fn app_update_is_a_newer_release_than_the_app() {
        let mut s = StatusSnapshot::default();
        assert_eq!(s.app_update("2.4.0"), None, "nothing checked yet");
        s.latest_firmware = Some("v2.5.0".into());
        assert_eq!(s.app_update("2.4.0").as_deref(), Some("v2.5.0"));
        assert_eq!(s.app_update("v2.5.0"), None);
        assert_eq!(s.app_update("2.6.0"), None);
        assert_eq!(s.app_update("2.5.0-rc.2").as_deref(), Some("v2.5.0"), "a release is newer than its candidates");
        s.latest_firmware = Some("2.5.0".into());
        assert_eq!(s.app_update("2.4.0").as_deref(), Some("v2.5.0"));
        s.latest_firmware = Some("9.0.0/../x".into());
        assert_eq!(s.app_update("2.4.0"), None, "not a version");
    }
}
