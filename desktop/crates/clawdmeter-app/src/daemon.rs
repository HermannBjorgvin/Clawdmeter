//! The daemon runtime: drives [`clawdmeter_core::Engine`] with real I/O
//! (the `claude` CLI, events.log, attention files, the BLE link).
//!
//! It runs on its own thread with a current-thread tokio runtime, so the GUI
//! event loop never shares a reactor with it. The UI talks to it through a
//! [`DaemonHandle`]: commands in, a [`Status`] snapshot out.

use std::path::PathBuf;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Mutex};
use std::time::{Duration, SystemTime};

use clawdmeter_ble::{
    should_wake, AddressCache, Bluetooth, DeviceEvent, DeviceEvents, DeviceInfo, DeviceLink, LinkError, LinkOptions,
    Reconnect, Screenshot, ShotError, Sighting, UpdateError, UpdateProgress, MAX_WRITE, SHOT_BUDGET,
};
use clawdmeter_core::attention::AttentionInbox;
use clawdmeter_core::backoff;
use clawdmeter_core::codex::{self, CodexCache};
use clawdmeter_core::engine::PollPlan;
use clawdmeter_core::events::EventTail;
use clawdmeter_core::history::prompts_by_day;
use clawdmeter_core::platform::AppearanceWatch;
use clawdmeter_core::probe;
use clawdmeter_core::town::{self, LocalTime, Town};
use clawdmeter_core::usage;
use clawdmeter_core::{unix_now, Engine, EngineStatus, HostClock, Paths, Settings, WriteKind};
use serde::{Deserialize, Serialize};
use tokio::sync::{mpsc, watch};
use tokio::task::JoinHandle;

/// Loop tick: events reach the device within about this long.
const TICK: Duration = Duration::from_millis(500);
/// Config re-read interval (s).
const SETTINGS_EVERY: i64 = 5;
/// Connection check interval (s).
const LINK_CHECK_EVERY: i64 = 5;
/// How long a board that restarted into new firmware has to come back (s).
const UPDATE_RECONNECT_SECS: i64 = 180;
/// Until this long after DONE, a link to the old version may still be the
/// old firmware in the second before its restart (s).
const UPDATE_SETTLE_SECS: i64 = 20;
/// How long a finished or failed update stays in the status (s).
const UPDATE_SHOWN_SECS: i64 = 600;
/// While the device stays missing, say so in the log this often (s); the
/// retries in between are quiet.
const NOT_FOUND_LOG_EVERY: i64 = 300;

/// Requests from the UI.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Command {
    /// Poll `/usage` now.
    RefreshNow,
    /// Drop the link and look for the device again (e.g. after pairing).
    Reconnect,
    /// Forget the cached device address, then look again (after swapping boards).
    Forget,
    /// Re-read the config now (the window saved it), not at the next
    /// periodic re-read.
    ReloadSettings,
    /// Send a firmware image to the connected board over Bluetooth.
    UpdateFirmware(FirmwareRequest),
    /// Stop the update in progress.
    CancelFirmwareUpdate,
    /// Take a screenshot of the board over Bluetooth and save it as a PNG.
    Screenshot(ShotRequest),
    /// Stop the daemon thread.
    Shutdown,
}

/// A firmware image the window has fetched and checked, to send over
/// Bluetooth (`<state>/firmware-update.json`, see `ipc::firmware_request_file`).
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct FirmwareRequest {
    /// Peripheral key from the status snapshot used to select this board.
    pub device_key: String,
    /// The application image (not the merged one).
    pub image: PathBuf,
    /// The board it was built for.
    pub env: String,
    /// Its release version.
    pub version: String,
    /// SHA-256 of `image`, hex: the file must still be what was checked.
    pub sha256: String,
    /// Tells this request's progress apart from an earlier one's in the
    /// status (the window picks it; unix milliseconds).
    #[serde(default)]
    pub id: u64,
}

/// A firmware update over Bluetooth, as far as it has got.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum FirmwareUpdate {
    /// Asking the board to start.
    Starting {
        /// The version being installed.
        version: String,
    },
    /// The board asks on its screen; waiting for someone to allow it there.
    Confirming {
        /// The version being installed.
        version: String,
    },
    /// Writing: `done` of `total` bytes are in the board's flash.
    Sending {
        /// The version being installed.
        version: String,
        /// Bytes written.
        done: u32,
        /// Image size.
        total: u32,
    },
    /// Every byte is in; the board checks the image.
    Verifying {
        /// The version being installed.
        version: String,
    },
    /// The board accepted it and restarts; waiting for it to reconnect
    /// with the new version.
    Restarting {
        /// The original peripheral must return after the reboot.
        key: String,
        /// Preset expected after migration or restart.
        env: String,
        /// The version being installed.
        version: String,
        /// Unix seconds it started restarting.
        since: i64,
        /// The board already ran `version` (see `Done`).
        reinstall: bool,
    },
    /// The board came back running `version`.
    Done {
        /// The version installed.
        version: String,
        /// Unix seconds.
        at: i64,
        /// A successful reinstall requires the same explicit boot acceptance.
        reinstall: bool,
    },
    /// It stopped.
    Failed {
        /// The version that was being installed.
        version: String,
        /// What to tell the user.
        error: String,
        /// Unix seconds.
        at: i64,
    },
}

impl FirmwareUpdate {
    /// Still going (no new update may start).
    pub fn running(&self) -> bool {
        !matches!(self, FirmwareUpdate::Done { .. } | FirmwareUpdate::Failed { .. })
    }
}

/// Versions match, with or without a leading `v`.
fn same_version(a: &str, b: &str) -> bool {
    a.trim_start_matches(['v', 'V']) == b.trim_start_matches(['v', 'V'])
}

/// Only a fresh INFO read on the original peripheral can authorize the new boot.
/// An early connection can still be the old application winding down.
fn restart_target(
    key: &str,
    env: &str,
    version: &str,
    age: i64,
    actual_key: &str,
    info: &DeviceInfo,
) -> Result<bool, String> {
    if key.is_empty() || !actual_key.eq_ignore_ascii_case(key) {
        return Err("A different board connected during the update.".into());
    }
    if info.env != env {
        return Err(format!("Expected {env} after restart, but the board reports {}.", info.env));
    }
    if !same_version(&info.ver, version) {
        if age < UPDATE_SETTLE_SECS {
            return Ok(false);
        }
        return Err(format!("The update didn't take: the board still runs {}.", info.ver));
    }
    Ok(true)
}

type Acceptance = JoinHandle<Result<(), UpdateError>>;

enum BootAction {
    Reconnect,
    Finished(FirmwareUpdate),
}

/// Poll one post-boot exchange without blocking the daemon. An ATT write
/// response or normal payload ACK cannot confirm persistence. Only the
/// firmware's ACCEPTED notification completes the update. On a lost reply,
/// re-check the link and issue another idempotent request.
async fn confirm_restart(
    state: &FirmwareUpdate,
    link: Option<&DeviceLink>,
    task: &mut Option<Acceptance>,
    now: i64,
) -> Option<BootAction> {
    let FirmwareUpdate::Restarting { key, env, version, since, reinstall } = state else { return None };
    let failed =
        |error: String| Some(BootAction::Finished(FirmwareUpdate::Failed { version: version.clone(), error, at: now }));
    if task.as_ref().is_some_and(JoinHandle::is_finished) {
        match task.take().expect("checked").await {
            Ok(Ok(())) => {
                return Some(BootAction::Finished(FirmwareUpdate::Done {
                    version: version.clone(),
                    at: now,
                    reinstall: *reinstall,
                }))
            }
            Ok(Err(e @ (UpdateError::Link(_) | UpdateError::Timeout(_)))) => {
                log::info!("firmware update: {e} reconnecting to retry confirmation");
                return Some(BootAction::Reconnect);
            }
            Ok(Err(e)) => return failed(e.to_string()),
            Err(e) => return failed(e.to_string()),
        }
    }
    let age = now - since;
    if age >= UPDATE_RECONNECT_SECS {
        if let Some(t) = task.take() {
            t.abort();
        }
        return failed(
            "The board didn't confirm the new firmware. Reconnect and check the version on the Device page.".into(),
        );
    }
    if task.is_some() {
        return None;
    }
    let link = link?;
    match restart_target(key, env, version, age, link.key(), link.info()?) {
        Err(error) => return failed(error),
        Ok(false) => return None,
        Ok(true) => {}
    }
    let Some(updater) = link.updater() else { return Some(BootAction::Reconnect) };
    *task = Some(tokio::spawn(async move {
        tokio::time::timeout(Duration::from_secs(10), updater.accept_boot())
            .await
            .unwrap_or(Err(UpdateError::Timeout("confirming the new firmware")))
    }));
    None
}

/// A screenshot of the board over Bluetooth (`clawdmeter screenshot`),
/// saved as [`crate::ipc::shot_file`] for the command to take.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ShotRequest {
    /// Tells this request's result apart from others' in the status.
    pub id: u64,
}

/// Where a screenshot request stands.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum ShotState {
    /// On its way from the board.
    Taking,
    /// Saved, this size.
    Done {
        /// Width in pixels.
        width: u16,
        /// Height in pixels.
        height: u16,
    },
    /// Why there's none.
    Failed(String),
}

/// One screenshot request's outcome, kept a while for whoever asked.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ShotStatus {
    /// The [`ShotRequest::id`].
    pub id: u64,
    /// How it went.
    pub state: ShotState,
    /// Unix seconds it last changed.
    pub at: i64,
}

/// How long a finished screenshot's outcome stays in the status.
const SHOT_SHOWN_SECS: i64 = 60;
/// Payload writes wait for a screenshot this long at most: one takes a
/// couple of seconds, and a heartbeat held much longer would let the board
/// read its data as stale (the firmware keeps buffers for writes anyway).
const SHOT_HOLDS_WRITES_SECS: i64 = 10;

/// A screenshot the daemon is fetching.
struct ShotRun {
    id: u64,
    path: PathBuf,
    /// Unix seconds it started.
    started: i64,
    task: JoinHandle<Result<Screenshot, ShotError>>,
}

/// Check a screenshot request against the link and start fetching it.
fn start_shot(
    paths: &Paths,
    link: Option<&DeviceLink>,
    updating: bool,
    req: &ShotRequest,
    now: i64,
) -> Result<ShotRun, String> {
    if updating {
        return Err("The board is installing a firmware update.".into());
    }
    let link = link.ok_or("The board isn't connected over Bluetooth.")?;
    let shooter = link.shooter()?;
    log::info!("screenshot: asking the board for one");
    // Past its own budget only if a Bluetooth call hangs.
    let task = tokio::spawn(async move {
        tokio::time::timeout(SHOT_BUDGET + Duration::from_secs(10), shooter.take())
            .await
            .unwrap_or(Err(ShotError::Slow))
    });
    Ok(ShotRun { id: req.id, path: crate::ipc::shot_file(paths, req.id), started: now, task })
}

/// Write `shot` to `path` as a PNG: to a file beside it first, so a reader
/// never sees half of one.
fn save_png(path: &std::path::Path, shot: &Screenshot) -> Result<(), String> {
    let png = shot.to_png().map_err(|e| format!("Couldn't encode the PNG: {e}"))?;
    let name = path.file_name().ok_or_else(|| format!("{} names no file.", path.display()))?;
    let part = path.with_file_name(format!(".{}.part", name.to_string_lossy()));
    std::fs::write(&part, png).and_then(|()| std::fs::rename(&part, path)).map_err(|e| {
        let _ = std::fs::remove_file(&part);
        format!("Couldn't save {}. {}", path.display(), crate::errors::io_message(&e))
    })
}

/// An update task the daemon is running.
struct UpdateRun {
    key: String,
    env: String,
    task: JoinHandle<Result<(), UpdateError>>,
    progress: Arc<Mutex<UpdateProgress>>,
    cancel: Arc<AtomicBool>,
    version: String,
    /// The board already runs `version`.
    reinstall: bool,
}

/// Check a request against the link and start sending it.
fn start_update(link: Option<&DeviceLink>, req: &FirmwareRequest) -> Result<UpdateRun, String> {
    use clawdmeter_flash::release;
    // The tray and window are separate processes and can span an app upgrade.
    release::check_firmware(release::installer_version(), &req.version).map_err(|e| e.to_string())?;
    let link = link.ok_or("The board isn't connected over Bluetooth.")?;
    if req.device_key.is_empty() || !req.device_key.eq_ignore_ascii_case(link.key()) {
        return Err("The connected Bluetooth board changed. Reconnect and try again.".into());
    }
    let updater = link.updater().ok_or(match link.info() {
        Some(i) if i.ota_slot > 0 => {
            "The board's firmware uses a newer update protocol. Update Clawdmeter on this \
                                      computer first, or install over USB."
        }
        _ => "This board's firmware can't be updated over Bluetooth.",
    })?;
    let reinstall = same_version(&updater.info().ver, &req.version);
    if updater.info().env != req.env {
        return Err(format!("This firmware is for {}, but the connected board is {}.", req.env, updater.info().env));
    }
    let image = std::fs::read(&req.image).map_err(|e| {
        format!("Couldn't read the firmware ({}). {}", req.image.display(), crate::errors::io_message(&e))
    })?;
    if !clawdmeter_flash::release::sha256_hex(&image).eq_ignore_ascii_case(&req.sha256) {
        return Err("The firmware file changed after it was checked. Try again.".into());
    }
    let info = updater.info();
    if !clawdmeter_flash::delivery::can_update(&info.env, &info.ver, &req.version, info.ota_slot, image.len())
        || !clawdmeter_flash::delivery::matches_app(&info.env, &image)
    {
        return Err("This application cannot be installed on the connected board over Bluetooth. Use USB.".into());
    }
    let progress = Arc::new(Mutex::new(UpdateProgress::Starting));
    let cancel = Arc::new(AtomicBool::new(false));
    let (p, c, env) = (progress.clone(), cancel.clone(), req.env.clone());
    log::info!("firmware update: sending {} ({} bytes) to the board", req.version, image.len());
    let task = tokio::spawn(async move {
        updater
            .run(
                &image,
                &env,
                |u| {
                    if let Ok(mut g) = p.lock() {
                        *g = u;
                    }
                },
                &c,
            )
            .await
    });
    Ok(UpdateRun {
        key: link.key().to_owned(),
        env: req.env.clone(),
        task,
        progress,
        cancel,
        version: req.version.clone(),
        reinstall,
    })
}

/// The BLE side, for the tray's status dot.
#[derive(Debug, Clone, PartialEq, Eq, Default)]
pub enum LinkState {
    /// Not tried yet.
    #[default]
    Starting,
    /// No adapter, or Bluetooth is off.
    NoAdapter(String),
    /// No paired device found; retrying.
    Searching,
    /// Connecting to a known device.
    Connecting,
    /// Connected.
    Connected {
        /// Cache key (address).
        key: String,
        /// Device name.
        name: Option<String>,
    },
}

/// Everything the tray needs, updated every tick.
#[derive(Debug, Clone, Default)]
pub struct Status {
    /// BLE link.
    pub link: LinkState,
    /// Usage / hooks / attention.
    pub engine: EngineStatus,
    /// Unix seconds of the last successful device write.
    pub last_write_at: Option<i64>,
    /// `claude` CLI path in use (None = not found).
    pub claude: Option<PathBuf>,
    /// What the connected board's INFO characteristic says (firmware
    /// before Bluetooth updates has none).
    pub device: Option<DeviceInfo>,
    /// A firmware update over Bluetooth, running or just finished.
    pub firmware_update: Option<FirmwareUpdate>,
    /// The [`FirmwareRequest::id`] it belongs to.
    pub firmware_update_id: u64,
    /// Screenshot requests, running or finished in the last minute.
    pub screenshots: Vec<ShotStatus>,
}

/// Handle held by the UI.
#[derive(Debug)]
pub struct DaemonHandle {
    /// Send commands.
    pub commands: mpsc::UnboundedSender<Command>,
    /// Watch status.
    pub status: watch::Receiver<Status>,
    thread: Option<std::thread::JoinHandle<()>>,
}

impl DaemonHandle {
    /// Ask the daemon to stop and wait for it.
    pub fn shutdown(mut self) {
        let _ = self.commands.send(Command::Shutdown);
        if let Some(t) = self.thread.take() {
            let _ = t.join();
        }
    }
}

/// Start the daemon on a background thread.
pub fn spawn(paths: Paths) -> DaemonHandle {
    let (cmd_tx, cmd_rx) = mpsc::unbounded_channel();
    let (st_tx, st_rx) = watch::channel(Status::default());
    let thread = std::thread::Builder::new()
        .name("clawdmeter-daemon".into())
        .spawn(move || {
            let rt = tokio::runtime::Builder::new_current_thread().enable_all().build().expect("tokio runtime");
            rt.block_on(run(paths, cmd_rx, st_tx));
        })
        .expect("spawn daemon thread");
    DaemonHandle { commands: cmd_tx, status: st_rx, thread: Some(thread) }
}

/// Re-read the config into the engine, finding `claude` again when its path
/// changed (or it wasn't found). An unreadable file keeps the settings in
/// use.
fn reload_settings(paths: &Paths, engine: &mut Engine, claude: &mut Option<PathBuf>) {
    let Ok(s) = Settings::load(paths) else { return };
    if s.claude_path != engine.settings().claude_path || claude.is_none() {
        *claude = usage::find_claude(s.claude_path.as_deref(), &paths.home);
    }
    engine.update_settings(s);
    engine.set_claude_found(claude.is_some());
    note_missing_folders(paths, engine);
}

/// What the device has said since the last time, in order.
fn hear_device(events: &mut DeviceEvents, paths: &Paths, engine: &mut Engine, claude: &mut Option<PathBuf>, now: i64) {
    while let Ok(ev) = events.try_recv() {
        match ev {
            DeviceEvent::Refresh => {
                log::info!("refresh requested by device");
                engine.on_device_empty(now);
            }
            DeviceEvent::Dismissed => {
                log::info!("attention alert dismissed on the device");
                engine.on_device_dismissed();
            }
            DeviceEvent::NextAccount => next_device_account(paths, engine, claude, now),
            DeviceEvent::Ack => engine.on_device_accepted(),
            DeviceEvent::Rejected => {
                if engine.on_device_rejected() {
                    log::warn!("the device couldn't read the last write; sending it again");
                }
            }
        }
    }
}

/// Tell the engine which listed folders don't exist, so it plans the idle
/// source for them (the probe would create them). Checked with the settings,
/// every few seconds.
fn note_missing_folders(paths: &Paths, engine: &mut Engine) {
    let missing =
        engine.settings().config_dirs.iter().filter(|d| probe::cli_may_run(d, &paths.home).is_err()).cloned().collect();
    engine.set_missing_folders(missing);
}

/// The board's "Next account" button: save the next choice
/// ([`Engine::next_device_account`]: the most recent account, then each
/// account, round again, passing over one that wouldn't change what the
/// device shows), then take it at once so its numbers go out now. The file is read first, so a choice made a moment ago
/// in the window or the tray is the one stepped from. This works headless
/// too; with a tray, `write_settings` also tells it, and the Overview reads
/// the file twice a second.
fn next_device_account(paths: &Paths, engine: &mut Engine, claude: &mut Option<PathBuf>, now: i64) {
    reload_settings(paths, engine, claude);
    let Some(next) = engine.next_device_account(now) else {
        log::info!("next account asked for by the device, with no other account to show");
        return;
    };
    let shown = next.as_ref().map_or_else(|| "the most recent account".to_owned(), |d| d.display().to_string());
    match crate::ui::settings::write_settings(paths, move |s, _| s.device_account = next) {
        Ok(()) => {
            log::info!("next account asked for by the device: {shown}");
            reload_settings(paths, engine, claude);
        }
        Err(e) => log::warn!("couldn't save the account the device asked for: {e}"),
    }
}

type PollResults = Vec<(PathBuf, probe::Polled)>;
/// A Codex poll's results, and the reset-credit cache it carried.
type CodexResults = (PollResults, CodexCache);
type ConnectResult = Result<(DeviceLink, DeviceEvents), LinkError>;

/// Read each account of a poll plan: the probe, `/usage`, or a reading known
/// without a call. The probe runs from `cwd` (the state dir).
fn poll_all(claude: Option<PathBuf>, plan: PollPlan, home: PathBuf, cwd: PathBuf) -> PollResults {
    let now = chrono::Utc::now();
    plan.accounts
        .into_iter()
        .zip(plan.plans)
        .map(|(d, p)| {
            let r = probe::poll(claude.as_deref(), &d, &home, &cwd, &p, now);
            (d, r)
        })
        .collect()
}

/// Read each Codex account due (blocking; the endpoint is slow).
fn poll_codex(dirs: Vec<PathBuf>, mut cache: CodexCache) -> CodexResults {
    let now = chrono::Utc::now();
    let results = dirs.into_iter().map(|d| (d.clone(), codex::poll(&d, now, &mut cache))).collect();
    (results, cache)
}

/// The daemon loop. Returns on [`Command::Shutdown`] or when every command
/// sender is dropped.
pub async fn run(paths: Paths, mut commands: mpsc::UnboundedReceiver<Command>, status: watch::Sender<Status>) {
    let settings = Settings::load(&paths).unwrap_or_else(|e| {
        log::warn!("config unreadable ({e}); using defaults");
        Settings::from_config(&Default::default(), &paths, None)
    });
    log::info!(
        "accounts: {}",
        settings.config_dirs.iter().map(|d| d.display().to_string()).collect::<Vec<_>>().join(", ")
    );
    if !settings.codex_dirs.is_empty() {
        log::info!(
            "Codex accounts (trial): {}",
            settings.codex_dirs.iter().map(|d| d.display().to_string()).collect::<Vec<_>>().join(", ")
        );
    }
    let mut engine = Engine::new(settings);
    engine.set_home(paths.home.clone());
    // Blocks the usage endpoint set survive restarts (a call during one
    // lengthens it).
    engine.restore_blocks(&backoff::load_blocks(&paths.usage_blocks_file()), unix_now());
    let mut saved_blocks = engine.blocks(unix_now());
    let host = HostClock { utc_offset_secs: 0, prefers_12h: clawdmeter_core::platform::prefers_12h() };
    // System's Dark or Light (and Solarized's) follows the OS.
    // The engine has Dark until the first answer (no write goes out before a
    // link and a poll anyway).
    let appearance = AppearanceWatch::spawn();
    let mut shown_appearance = None;
    let inbox = AttentionInbox::new(&paths.state_dir);
    let mut kept_town = KeptTown { board: paths.town_file().exists(), ..Default::default() };
    kept_town.follow(&paths, &mut engine);
    let (mut tail, seed) = EventTail::open(paths.events_log());
    engine.seed_events(&seed, unix_now());
    engine.set_hooks_installed(tail.exists());
    let cache = AddressCache::new(paths.ble_address_file());
    let link_opts = LinkOptions::default();

    let mut claude = usage::find_claude(engine.settings().claude_path.as_deref(), &paths.home);
    match &claude {
        Some(c) => log::info!("claude CLI: {}", c.display()),
        None => log::warn!(
            "claude CLI not found (set claude_path in {}); usage comes from the usage endpoint every 12 min",
            paths.config_file.display()
        ),
    }
    engine.set_claude_found(claude.is_some());
    note_missing_folders(&paths, &mut engine);

    let mut link: Option<DeviceLink> = None;
    let mut device_events: Option<DeviceEvents> = None;
    let mut connecting: Option<JoinHandle<ConnectResult>> = None;
    let mut polling: Option<JoinHandle<PollResults>> = None;
    // Codex accounts poll on their own task, so a slow endpoint never holds
    // up a Claude account. The credits cache travels with it.
    let mut codex_polling: Option<JoinHandle<CodexResults>> = None;
    let mut credits = Some(CodexCache::default());
    let mut link_state = LinkState::Starting;
    let mut reconnect = Reconnect::default();
    let mut not_found_since: Option<i64> = None;
    let mut not_found_logged_at = 0;
    let bt = Bluetooth::default();
    let mut wakeups = clawdmeter_ble::spawn_watcher(bt.clone());
    let mut last_settings = unix_now();
    let mut last_link_check = unix_now();
    let mut last_write_at = None;
    let mut device: Option<DeviceInfo> = None;
    let mut update: Option<UpdateRun> = None;
    let mut firmware_update: Option<FirmwareUpdate> = None;
    let mut firmware_update_id = 0;
    let mut shot: Option<ShotRun> = None;
    let mut screenshots: Vec<ShotStatus> = Vec::new();
    let mut acceptance: Option<Acceptance> = None;
    let mut ticker = tokio::time::interval(TICK);
    ticker.set_missed_tick_behavior(tokio::time::MissedTickBehavior::Skip);

    loop {
        ticker.tick().await;
        let now = unix_now();

        // ---- commands ----
        loop {
            match commands.try_recv() {
                Ok(Command::RefreshNow) => engine.request_refresh(now),
                Ok(cmd @ (Command::Reconnect | Command::Forget)) => {
                    if let Some(l) = link.take() {
                        l.close().await;
                    }
                    if cmd == Command::Forget {
                        if let Some(key) = cache.load() {
                            cache.invalidate(&key);
                        }
                    }
                    device_events = None;
                    device = None;
                    link_state = LinkState::Searching;
                    reconnect.retry_in(now, 0);
                }
                Ok(Command::ReloadSettings) => {
                    // This tick's write check sees the new settings.
                    last_settings = now;
                    reload_settings(&paths, &mut engine, &mut claude);
                }
                Ok(Command::UpdateFirmware(req)) => {
                    // A restart is still part of the current transfer.
                    if firmware_update.as_ref().is_some_and(FirmwareUpdate::running) {
                        log::warn!("firmware update: one is already sending; ignoring {}", req.version);
                        continue;
                    }
                    firmware_update_id = req.id;
                    firmware_update = Some(match start_update(link.as_ref(), &req) {
                        Ok(run) => {
                            let version = run.version.clone();
                            update = Some(run);
                            // The update has the link to itself (the board
                            // stops a screenshot's stream too).
                            if let Some(run) = shot.take() {
                                run.task.abort();
                                let error = "A firmware update started.".to_owned();
                                log::warn!("screenshot: {error}");
                                if let Some(s) = screenshots.iter_mut().find(|s| s.id == run.id) {
                                    *s = ShotStatus { id: run.id, state: ShotState::Failed(error), at: now };
                                }
                            }
                            FirmwareUpdate::Starting { version }
                        }
                        Err(error) => {
                            log::warn!("firmware update: {error}");
                            FirmwareUpdate::Failed { version: req.version, error, at: now }
                        }
                    });
                }
                Ok(Command::CancelFirmwareUpdate) => {
                    if let Some(u) = &update {
                        log::info!("firmware update: cancelling");
                        u.cancel.store(true, Ordering::Relaxed);
                    }
                }
                Ok(Command::Screenshot(req)) => {
                    let state = if shot.is_some() {
                        ShotState::Failed("Another screenshot is on its way. Try again in a moment.".into())
                    } else {
                        // A restart waiting for its confirmation counts too.
                        let updating = firmware_update.as_ref().is_some_and(FirmwareUpdate::running);
                        match start_shot(&paths, link.as_ref(), updating, &req, now) {
                            Ok(run) => {
                                shot = Some(run);
                                ShotState::Taking
                            }
                            Err(error) => ShotState::Failed(error),
                        }
                    };
                    if let ShotState::Failed(e) = &state {
                        log::warn!("screenshot: {e}");
                    }
                    screenshots.push(ShotStatus { id: req.id, state, at: now });
                }
                Ok(Command::Shutdown) | Err(mpsc::error::TryRecvError::Disconnected) => {
                    if let Some(l) = link.take() {
                        l.close().await;
                    }
                    log::info!("daemon stopped");
                    return;
                }
                Err(mpsc::error::TryRecvError::Empty) => break,
            }
        }

        // ---- config (re-read every SETTINGS_EVERY, and on ReloadSettings:
        // this catches hand edits and a `--daemon` with no tray) ----
        if now - last_settings >= SETTINGS_EVERY {
            last_settings = now;
            reload_settings(&paths, &mut engine, &mut claude);
        }
        kept_town.follow(&paths, &mut engine);

        // ---- fast clock ----
        if let Some(a) = appearance.known().filter(|a| shown_appearance != Some(*a)) {
            log::info!("system appearance: {a:?}");
            shown_appearance = Some(a);
            engine.set_appearance(a);
        }
        engine.set_utc_offset(clawdmeter_core::platform::utc_offset_secs());
        for ev in tail.poll() {
            log::debug!("hook {:?} {}", ev.kind, ev.session);
            engine.on_hook_event(&ev, now);
        }
        engine.set_hooks_installed(tail.exists());
        let alert = inbox.take_alert(SystemTime::now());
        let clears = inbox.take_clears();
        if alert.is_some() || !clears.is_empty() {
            engine.on_attention(alert, &clears);
        }
        if engine.take_desktop_chime() {
            crate::chime::play();
        }
        if engine.expire_attention(SystemTime::now()) {
            log::info!("attention alert expired");
        }

        // ---- slow clock ----
        if let Some(rx) = device_events.as_mut() {
            hear_device(rx, &paths, &mut engine, &mut claude, now);
        }
        if polling.as_ref().is_some_and(JoinHandle::is_finished) {
            if let Ok(results) = polling.take().expect("checked").await {
                for (d, r) in &results {
                    if let Err(e) = &r.result {
                        log::warn!("{}: {e}", d.display());
                    }
                }
                engine.on_poll_results(unix_now(), results);
                kept_town.count_histories(&mut engine);
                kept_town.save(&paths, &engine);
                let blocks = engine.blocks(unix_now());
                if blocks != saved_blocks {
                    if let Err(e) = backoff::save_blocks(&paths.usage_blocks_file(), &blocks) {
                        log::warn!("couldn't save usage blocks: {e}");
                    }
                    saved_blocks = blocks;
                }
            }
        }
        if polling.is_none() {
            if let Some(plan) = engine.begin_poll(now) {
                log::debug!(
                    "polling ({:?}): {:?}",
                    plan.reason,
                    plan.accounts.iter().zip(&plan.plans).collect::<Vec<_>>()
                );
                let (c, home, cwd) = (claude.clone(), paths.home.clone(), paths.state_dir.clone());
                polling = Some(tokio::task::spawn_blocking(move || poll_all(c, plan, home, cwd)));
            }
        }
        if codex_polling.as_ref().is_some_and(JoinHandle::is_finished) {
            match codex_polling.take().expect("checked").await {
                Ok((results, cache)) => {
                    credits = Some(cache);
                    for (d, r) in &results {
                        if let Err(e) = &r.result {
                            log::warn!("{}: {e}", d.display());
                        } else if let Some(e) = &r.idle_miss {
                            log::warn!("{}: {e}; using the Codex session log", d.display());
                        }
                    }
                    engine.on_codex_results(unix_now(), results);
                    let blocks = engine.blocks(unix_now());
                    if blocks != saved_blocks {
                        if let Err(e) = backoff::save_blocks(&paths.usage_blocks_file(), &blocks) {
                            log::warn!("couldn't save usage blocks: {e}");
                        }
                        saved_blocks = blocks;
                    }
                }
                Err(e) => {
                    log::error!("Codex poll task failed: {e}");
                    credits = Some(CodexCache::default());
                }
            }
        }
        if codex_polling.is_none() {
            if let Some(dirs) = engine.begin_codex_poll(now) {
                log::debug!("polling Codex: {dirs:?}");
                let cache = credits.take().unwrap_or_default();
                codex_polling = Some(tokio::task::spawn_blocking(move || poll_codex(dirs, cache)));
            }
        }

        // ---- link ----
        if connecting.as_ref().is_some_and(JoinHandle::is_finished) {
            match connecting.take().expect("checked").await {
                Ok(Ok((l, rx))) => {
                    log::info!("connected to {} ({})", l.name().unwrap_or("device"), l.key());
                    device = l.info().cloned();
                    link_state = LinkState::Connected { key: l.key().to_owned(), name: l.name().map(str::to_owned) };
                    link = Some(l);
                    device_events = Some(rx);
                    reconnect.connected();
                    not_found_since = None;
                    take_board(&paths, &mut engine, &mut kept_town, device.as_ref(), firmware_update.as_ref());
                    // A board that restarted has asked for everything while
                    // the link was opened: heard after the first write, it
                    // would get an alert in that twice.
                    if let Some(rx) = device_events.as_mut() {
                        hear_device(rx, &paths, &mut engine, &mut claude, now);
                    }
                }
                Ok(Err(e)) => {
                    link_state = match &e {
                        LinkError::NoAdapter(s) => LinkState::NoAdapter(s.clone()),
                        _ => LinkState::Searching,
                    };
                    let wait = reconnect.failed(now, e.reached_device());
                    let since = matches!(e, LinkError::NotFound).then(|| *not_found_since.get_or_insert(now));
                    if since.is_none() {
                        log::info!("{e}; retrying in {wait}s");
                    } else if let Some(since) =
                        since.filter(|_| wait == 1 || now - not_found_logged_at >= NOT_FOUND_LOG_EVERY)
                    {
                        if now - since >= 60 {
                            log::info!("{e} for {} min; still retrying", (now - since) / 60);
                        } else {
                            log::info!("{e}; retrying in {wait}s");
                        }
                        not_found_logged_at = now;
                    }
                }
                Err(e) => log::error!("connect task failed: {e}"),
            }
        }
        // The OS saw the device come back (BlueZ reconnected the bonded
        // device, or a scan saw it advertise): don't sit out the wait.
        while let Ok(w) = wakeups.try_recv() {
            if link.is_some() || !should_wake(&w, cache.load().as_deref()) {
                continue;
            }
            if reconnect.wake(now, connecting.is_some(), w.sighting) {
                let how = match w.sighting {
                    Sighting::Connected => "connected at the OS level",
                    Sighting::Advertising => "advertising",
                };
                log::info!("device {} {how}; reconnecting now", w.key);
            }
        }
        if update.is_none() && link.is_none() && connecting.is_none() && reconnect.due(now) {
            if link_state == LinkState::Starting {
                link_state = LinkState::Connecting;
            }
            let (bt, cache, mut opts) = (bt.clone(), cache.clone(), link_opts.clone());
            if let Some(FirmwareUpdate::Restarting { key, .. }) = &firmware_update {
                opts.required_key = Some(key.clone());
            }
            connecting = Some(tokio::spawn(async move { DeviceLink::open(&bt, &cache, &opts).await }));
        }
        if let Some(l) = &mut link {
            if now - last_link_check >= LINK_CHECK_EVERY {
                last_link_check = now;
                if !l.is_connected().await {
                    log::info!("device disconnected, reconnecting...");
                    drop_link(&mut link).await;
                    device_events = None;
                    device = None;
                    link_state = LinkState::Searching;
                    reconnect.retry_in(now, 2);
                } else if let Some(i) = l.late_info().await {
                    device = Some(i.clone());
                    take_board(&paths, &mut engine, &mut kept_town, device.as_ref(), firmware_update.as_ref());
                }
            }
        }

        // ---- firmware update ----
        if let Some(u) = &update {
            if u.task.is_finished() {
                let u = update.take().expect("checked");
                let (version, reinstall) = (u.version.clone(), u.reinstall);
                let result = u.task.await.unwrap_or_else(|e| Err(UpdateError::Link(e.to_string())));
                firmware_update = Some(match result {
                    // The board restarts into it (and drops the link): wait
                    // for it to come back and say which version it runs.
                    Ok(()) | Err(UpdateError::LostAfterEnd) => {
                        log::info!("firmware update: {version} sent; the board restarts into it");
                        if let Some(l) = link.take() {
                            l.close().await;
                        }
                        device_events = None;
                        device = None;
                        link_state = LinkState::Searching;
                        reconnect.retry_in(now, 3);
                        FirmwareUpdate::Restarting { key: u.key, env: u.env, version, since: now, reinstall }
                    }
                    Err(e) => {
                        log::warn!("firmware update: {e}");
                        FirmwareUpdate::Failed { version, error: e.to_string(), at: now }
                    }
                });
            } else {
                let p = u.progress.lock().map(|g| *g).unwrap_or(UpdateProgress::Starting);
                let version = u.version.clone();
                firmware_update = Some(match p {
                    UpdateProgress::Starting => FirmwareUpdate::Starting { version },
                    UpdateProgress::Confirming { .. } => FirmwareUpdate::Confirming { version },
                    UpdateProgress::Sending { done, total } => FirmwareUpdate::Sending { version, done, total },
                    UpdateProgress::Verifying => FirmwareUpdate::Verifying { version },
                });
            }
        }
        // ---- screenshot ----
        if shot.as_ref().is_some_and(|s| s.task.is_finished()) {
            let run = shot.take().expect("checked");
            let state = match run.task.await.unwrap_or_else(|e| Err(ShotError::Link(e.to_string()))) {
                Ok(picture) => match save_png(&run.path, &picture) {
                    Ok(()) => {
                        log::info!("screenshot: saved {}", run.path.display());
                        ShotState::Done { width: picture.width, height: picture.height }
                    }
                    Err(e) => ShotState::Failed(e),
                },
                Err(e) => ShotState::Failed(e.to_string()),
            };
            if let ShotState::Failed(e) = &state {
                log::warn!("screenshot: {e}");
            }
            if let Some(s) = screenshots.iter_mut().find(|s| s.id == run.id) {
                *s = ShotStatus { id: run.id, state, at: now };
            }
        }
        screenshots.retain(|s| s.state == ShotState::Taking || now - s.at <= SHOT_SHOWN_SECS);

        match &firmware_update {
            Some(state @ FirmwareUpdate::Restarting { env, .. }) => {
                match confirm_restart(state, link.as_ref(), &mut acceptance, now).await {
                    Some(BootAction::Finished(next)) => {
                        if let FirmwareUpdate::Done { version, .. } = &next {
                            let voxel = device.as_ref().is_some_and(DeviceInfo::can_voxel);
                            record_firmware(&paths, env, version, voxel);
                        }
                        log::info!("firmware update: {next:?}");
                        firmware_update = Some(next);
                    }
                    Some(BootAction::Reconnect) => {
                        // The OS can still report a connection after TX stops.
                        // Recreate discovery and subscriptions before retrying.
                        if let Some(l) = link.take() {
                            l.close().await;
                        }
                        device_events = None;
                        device = None;
                        link_state = LinkState::Searching;
                        reconnect.retry_in(now, 2);
                    }
                    None => {}
                }
            }
            Some(FirmwareUpdate::Done { at, .. } | FirmwareUpdate::Failed { at, .. })
                if now - at > UPDATE_SHOWN_SECS =>
            {
                firmware_update = None
            }
            _ => {}
        }

        // ---- write ----
        // Reserve the link through the post-restart confirmation, and for a
        // screenshot's first seconds (it keeps some of the board's buffers
        // queued, and usually ends by then).
        let updating = firmware_update.as_ref().is_some_and(FirmwareUpdate::running);
        let shot_holds = shot.as_ref().is_some_and(|s| now - s.started < SHOT_HOLDS_WRITES_SECS);
        if let Some(l) = link.as_ref().filter(|_| !updating && !shot_holds) {
            if let Some(w) = engine
                .next_write(now, HostClock { utc_offset_secs: clawdmeter_core::platform::utc_offset_secs(), ..host })
            {
                let bytes = w.payload.encode(MAX_WRITE);
                let label = match w.kind {
                    WriteKind::Poll => "Sending",
                    WriteKind::Heartbeat => "Heartbeat",
                    WriteKind::Attention => "Attention",
                    WriteKind::Event => "Event",
                    WriteKind::NoData => "No data",
                };
                log::info!("{label}: {}", String::from_utf8_lossy(&bytes));
                match l.write(&bytes).await {
                    Ok(()) => {
                        engine.mark_written(now, &w);
                        last_write_at = Some(now);
                    }
                    Err(e) => {
                        log::warn!("write failed: {e}");
                        if !l.is_connected().await {
                            drop_link(&mut link).await;
                            device_events = None;
                            device = None;
                            link_state = LinkState::Searching;
                            reconnect.retry_in(now, 2);
                        }
                    }
                }
            }
        }

        let _ = status.send(Status {
            link: link_state.clone(),
            engine: engine.status(now),
            last_write_at,
            claude: claude.clone(),
            device: device.clone(),
            firmware_update: firmware_update.clone(),
            firmware_update_id,
            screenshots: screenshots.clone(),
        });
    }
}

/// The town of Voxel World and its file.
#[derive(Default)]
struct KeptTown {
    /// What the file holds.
    saved: String,
    /// There is or was a board that can draw it.
    board: bool,
    /// And Voxel World is on, so it is counted ([`KeptTown::follow`]).
    wanted: bool,
    /// Its file can't be used: said once, and left alone.
    given_up: bool,
    /// That no answer shows the date was said.
    told: bool,
}

/// Now, on this computer's clock.
fn local_time() -> LocalTime {
    LocalTime { now: unix_now(), utc_offset_secs: clawdmeter_core::platform::utc_offset_secs() }
}

impl KeptTown {
    /// Count while Voxel World is on, for a board that can draw it. While it is
    /// off neither the history nor the file is touched, and nothing is counted;
    /// switched on again, the history says what was done meanwhile.
    fn follow(&mut self, paths: &Paths, engine: &mut Engine) {
        if self.board && engine.settings().voxel_world {
            self.open(paths, engine);
        } else if self.wanted {
            self.wanted = false;
            engine.drop_town();
        }
    }

    /// Go on with the town in the file, and catch up with the days nobody
    /// counted: Claude Code's history says on which of them it was prompted
    /// ([`clawdmeter_core::history`]).
    fn open(&mut self, paths: &Paths, engine: &mut Engine) {
        if self.given_up || self.wanted {
            return;
        }
        self.saved.clear();
        let file = paths.town_file();
        match town::load(&file) {
            Ok(Some(mut t)) => {
                self.saved = t.to_json();
                let at = local_time();
                let mut dirs = engine.settings().config_dirs.clone();
                dirs.retain(|d| t.has_counted(d));
                t.remember(&prompts_by_day(&dirs, at), at);
                log::info!("town: {:?}", t.shown());
                engine.set_utc_offset(at.utc_offset_secs);
                engine.set_town(t);
            }
            Ok(None) => {}
            Err(town::LoadError::Damaged) => {
                log::warn!("{} is damaged; the town begins anew", file.display());
                let _ = std::fs::rename(&file, file.with_extension("json.damaged"));
            }
            Err(e) => {
                log::warn!("{}: {e}; the town isn't counted", file.display());
                self.given_up = true;
                return;
            }
        }
        self.wanted = true;
        self.count_histories(engine);
        self.save(paths, engine);
    }

    /// The history of every account that hasn't been counted yet: of all of
    /// them when the town begins, and later of one that was added. Once each,
    /// and only when Claude has shown that the clock is right; until then the
    /// board is told nothing and keeps what it has.
    fn count_histories(&mut self, engine: &mut Engine) {
        if self.no_date(engine) {
            log::info!(
                "the town isn't counted until the usage endpoint's answer shows this computer's date is right; \
                 `claude -p /usage` doesn't tell"
            );
        }
        let dirs = engine.settings().config_dirs.clone();
        let counted = |t: &Town| dirs.iter().all(|d| t.has_counted(d));
        if !self.wanted || engine.clock_right() != Some(true) || engine.town().is_some_and(counted) {
            return;
        }
        let at = local_time();
        let prompts = prompts_by_day(&dirs, at);
        let mut town = match engine.town().cloned() {
            Some(mut t) => {
                let before: Vec<PathBuf> = dirs.iter().filter(|d| t.has_counted(d)).cloned().collect();
                t.add_history(&prompts, &prompts_by_day(&before, at), at);
                t
            }
            None => Town::begin(&prompts, at),
        };
        town.counts(&dirs);
        log::info!("town: {:?}, prompts on {} days", town.shown(), prompts.len());
        engine.set_town(town);
    }

    /// Whether to say now that Claude answered without showing the date right:
    /// once.
    fn no_date(&mut self, engine: &Engine) -> bool {
        let tell = self.wanted && !self.told && engine.clock_right() == Some(false);
        self.told |= tell;
        tell
    }

    /// Write it when it has changed.
    fn save(&mut self, paths: &Paths, engine: &Engine) {
        let Some(json) = engine.town().map(Town::to_json).filter(|j| *j != self.saved) else { return };
        match town::save(&paths.town_file(), &json) {
            Ok(()) => self.saved = json,
            Err(e) => log::warn!("couldn't save the town: {e}"),
        }
    }
}

/// The link is up, or its board has only now said what it is (`None`: it
/// hasn't): remember it, and send it everything it has a use for.
fn take_board(
    paths: &Paths,
    engine: &mut Engine,
    kept_town: &mut KeptTown,
    info: Option<&DeviceInfo>,
    update: Option<&FirmwareUpdate>,
) {
    if let Some(i) = info {
        log::info!("board: {} {}{}", i.env, i.ver, if i.can_update() { ", updates over Bluetooth" } else { "" });
        // A pending boot must not replace the last known good record.
        if !matches!(update, Some(FirmwareUpdate::Restarting { .. })) {
            record_firmware(paths, &i.env, &i.ver, i.can_voxel());
        }
    }
    let voxel = info.is_some_and(DeviceInfo::can_voxel);
    if voxel {
        kept_town.board = true;
        kept_town.follow(paths, engine);
    }
    engine.set_voxel_board(voxel);
    engine.on_connected();
}

fn record_firmware(paths: &Paths, env: &str, version: &str, voxel: bool) {
    let rec = crate::ipc::FirmwareRecord { env: env.into(), ver: version.into(), voxel };
    if let Err(e) = crate::ipc::save_firmware_record(paths, &rec) {
        log::warn!("couldn't save the board's firmware version: {e}");
    }
}

/// Drop a link that stopped working. BlueZ still reports a zombie
/// connected, so it is disconnected first (bounded at 5 s), or the next
/// attempt would find it connected and reuse it.
async fn drop_link(link: &mut Option<DeviceLink>) {
    if let Some(l) = link.take().filter(DeviceLink::is_zombie) {
        l.close().await;
    }
}

/// One poll of every account, printed as the payload the device would get
/// (`clawdmeter --once`). No BLE.
pub fn once(paths: &Paths) -> i32 {
    let settings = match Settings::load(paths) {
        Ok(s) => s,
        Err(e) => {
            eprintln!("config: {e}");
            return 1;
        }
    };
    let claude = usage::find_claude(settings.claude_path.as_deref(), &paths.home);
    let now = unix_now();
    let mut engine = Engine::new(settings.clone());
    engine.set_home(paths.home.clone());
    engine.set_appearance(clawdmeter_core::platform::system_appearance().unwrap_or_default());
    engine.restore_blocks(&backoff::load_blocks(&paths.usage_blocks_file()), now);
    // A blocked account isn't asked: a call during a block lengthens it.
    let blocked = engine.blocks(now);
    for (d, b) in &blocked {
        let provider = if settings.codex_dirs.contains(d) { usage::Provider::Codex } else { usage::Provider::Claude };
        let paused = usage::paused_message_by(provider, b.until, clawdmeter_core::platform::utc_offset_secs());
        println!("{}: {paused}", d.display());
    }
    // Nothing is known yet, so the idle source for every account (no message).
    let accounts: Vec<PathBuf> = settings.config_dirs.iter().filter(|d| !blocked.contains_key(*d)).cloned().collect();
    let plan = PollPlan {
        reason: clawdmeter_core::cadence::PollReason::Startup,
        plans: vec![probe::Plan::Usage; accounts.len()],
        accounts,
    };
    let results = poll_all(claude, plan, paths.home.clone(), paths.state_dir.clone());
    let codex_dirs: Vec<PathBuf> = settings.codex_dirs.iter().filter(|d| !blocked.contains_key(*d)).cloned().collect();
    let (codex_results, _) = poll_codex(codex_dirs, CodexCache::default());
    let mut ok = false;
    for (d, r) in &results {
        match &r.result {
            Ok(r) if r.is_spend_only() => {
                ok = true;
                println!("{}: spend limit {}% used", d.display(), r.session_pct());
            }
            Ok(r) if r.no_session_limit() => {
                ok = true;
                println!("{}: no 5-hour limit, week {}%", d.display(), r.session_pct());
            }
            Ok(r) => {
                ok = true;
                println!(
                    "{}: session {}%{}, week {}%",
                    d.display(),
                    r.session_pct(),
                    if r.window_started() { "" } else { " (window not started)" },
                    r.week.as_ref().map_or(0, |w| w.pct)
                );
            }
            Err(e) => println!("{}: {e}", d.display()),
        }
    }
    for (d, polled) in &codex_results {
        match &polled.result {
            Ok(r) => {
                ok = true;
                let resets = r.resets.as_ref().map_or_else(
                    || "reset credits unknown".to_owned(),
                    |c| {
                        let mut s = format!("{} reset credit(s) held", c.held);
                        if let Some(t) = c.next_expiry() {
                            s += &format!(", next expires {}", t.format("%Y-%m-%d %H:%M UTC"));
                        }
                        s
                    },
                );
                let windows = match &r.session {
                    Some(w) => format!("5-hour {}%, week {}%", w.pct, r.week.as_ref().map_or(0, |w| w.pct)),
                    None => format!("no 5-hour limit, week {}%", r.session_pct()),
                };
                let source = match &polled.idle_miss {
                    Some(e) => format!(" (from the session log: {e})"),
                    None => String::new(),
                };
                println!("{} (Codex): {windows}, {resets}{source}", d.display());
                println!(
                    "  Codex payload: {}",
                    clawdmeter_core::Payload::from_reading(r, chrono::Utc::now()).to_json()
                );
            }
            Err(e) => println!("{} (Codex): {e}", d.display()),
        }
    }
    engine.on_poll_results(now, results);
    engine.on_codex_results(now, codex_results);
    if let Err(e) = backoff::save_blocks(&paths.usage_blocks_file(), &engine.blocks(unix_now())) {
        eprintln!("couldn't save usage blocks: {e}");
    }
    let host = HostClock {
        utc_offset_secs: clawdmeter_core::platform::utc_offset_secs(),
        prefers_12h: clawdmeter_core::platform::prefers_12h(),
    };
    if let Some(w) = engine.next_write(now, host) {
        println!("{}", String::from_utf8_lossy(&w.payload.encode(MAX_WRITE)));
    }
    if ok {
        0
    } else {
        1
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn info(ver: &str) -> DeviceInfo {
        DeviceInfo {
            env: "waveshare_amoled_216".into(),
            ver: ver.into(),
            rev: String::new(),
            ota_slot: 1,
            ota_proto: 1,
            voxel: 0,
            shot: None,
        }
    }

    #[test]
    fn acceptance_is_bound_to_the_peripheral_preset_and_version() {
        let check =
            |key: &str, i: &DeviceInfo, age| restart_target("AA", "waveshare_amoled_216", "v3.0.0", age, key, i);
        let new = info("3.0.0");
        assert_eq!(check("aa", &new, 5), Ok(true));
        assert!(check("BB", &new, 5).is_err());
        let other = DeviceInfo { env: "waveshare_amoled_18".into(), ..new };
        assert!(check("AA", &other, 5).is_err());
        assert_eq!(check("AA", &info("2.9.1"), 5), Ok(false));
        assert!(check("AA", &info("2.9.1"), 21).is_err());
    }

    #[tokio::test]
    async fn only_the_persisted_boot_reply_finishes_a_restart() {
        let state = FirmwareUpdate::Restarting {
            key: "AA".into(),
            env: "waveshare_amoled_216".into(),
            version: "v3.0.0".into(),
            since: 100,
            reinstall: true,
        };
        let mut task = None;
        assert!(confirm_restart(&state, None, &mut task, 200).await.is_none());
        task = Some(tokio::spawn(async { Err(UpdateError::Timeout("lost notification")) }));
        tokio::task::yield_now().await;
        assert!(matches!(confirm_restart(&state, None, &mut task, 210).await, Some(BootAction::Reconnect)));
        assert!(task.is_none(), "can retry");
        task = Some(tokio::spawn(async { Err(UpdateError::Board(7)) }));
        tokio::task::yield_now().await;
        assert!(
            matches!(
                confirm_restart(&state, None, &mut task, 211).await,
                Some(BootAction::Finished(FirmwareUpdate::Failed { .. }))
            ),
            "a rollback to the same version must not count as a reinstall"
        );
        task = Some(tokio::spawn(async { Ok(()) }));
        tokio::task::yield_now().await;
        assert!(matches!(
            confirm_restart(&state, None, &mut task, 215).await,
            Some(BootAction::Finished(FirmwareUpdate::Done { reinstall: true, .. }))
        ));
        assert!(matches!(
            confirm_restart(&state, None, &mut task, 280).await,
            Some(BootAction::Finished(FirmwareUpdate::Failed { .. }))
        ));
    }

    #[test]
    fn only_a_finished_update_lets_another_start() {
        let v = || "v1".to_string();
        assert!(FirmwareUpdate::Starting { version: v() }.running());
        assert!(FirmwareUpdate::Confirming { version: v() }.running());
        assert!(FirmwareUpdate::Restarting {
            key: "AA".into(),
            env: "waveshare_amoled_216".into(),
            version: v(),
            since: 0,
            reinstall: false
        }
        .running());
        assert!(!FirmwareUpdate::Done { version: v(), at: 0, reinstall: false }.running());
        assert!(!FirmwareUpdate::Failed { version: v(), error: String::new(), at: 0 }.running());
    }

    #[test]
    fn a_request_needs_a_board_that_takes_updates() {
        let req = FirmwareRequest {
            device_key: "AA".into(),
            image: "/nonexistent".into(),
            env: "waveshare_amoled_216".into(),
            version: "v3.10.0".into(),
            sha256: String::new(),
            id: 1,
        };
        let err = start_update(None, &req).err().unwrap();
        assert_eq!(err, "The board isn't connected over Bluetooth.");
        let future = FirmwareRequest { version: "v4.0.0".into(), ..req };
        assert!(start_update(None, &future).err().unwrap().contains("Update Clawdmeter first"));
    }

    // Without its info a board can't be sent the Voxel World setting. It gets
    // that with the next write once the info has come.
    #[test]
    fn a_board_that_says_late_what_it_is_gets_its_settings() {
        use clawdmeter_core::usage::{SessionLimit, Window};
        let root = std::env::temp_dir().join(format!("cm-daemon-late-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&root);
        let paths = Paths::under(&root);
        std::fs::create_dir_all(&paths.state_dir).unwrap();
        let a = root.join("a");
        std::fs::write(
            &paths.config_file,
            format!("config_dirs = {}\ncodex_dirs =\nvoxel_world = true\n", a.display()),
        )
        .unwrap();
        let now = unix_now();
        let mut engine = Engine::new(Settings::load(&paths).unwrap());
        let reading = clawdmeter_core::UsageReading {
            session: Some(Window { pct: 10, resets_at: None }),
            session_limit: SessionLimit::Applies,
            clock_right: true,
            ..Default::default()
        };
        engine.on_poll_results(now, vec![(a, Ok(reading))]);
        let write = |e: &mut Engine, now| {
            let w = e.next_write(now, HostClock::default())?;
            e.mark_written(now, &w);
            Some(w.payload)
        };
        let mut kept = KeptTown::default();
        take_board(&paths, &mut engine, &mut kept, None, None);
        assert_eq!(write(&mut engine, now).unwrap().vw, None);
        assert!(write(&mut engine, now + 1).is_none());
        assert!(crate::ipc::load_firmware_record(&paths).is_none());

        let board = DeviceInfo { voxel: 1, ..info("v3.1.0") };
        assert!(engine.town().is_none() && !paths.town_file().exists(), "nobody could see it");
        take_board(&paths, &mut engine, &mut kept, Some(&board), None);
        let p = write(&mut engine, now + 2).expect("at once");
        assert_eq!((p.vw, p.tn, p.wn), (Some(1), Some(0), Some(0)));
        assert!(paths.town_file().exists());
        let rec = crate::ipc::load_firmware_record(&paths).unwrap();
        assert_eq!((rec.ver.as_str(), rec.voxel), ("v3.1.0", true));
        let _ = std::fs::remove_dir_all(&root);
    }

    // The town begins with what Claude Code's history knows, once Claude has
    // shown that the clock is right. It goes on after a restart, takes in the
    // history of an account that was added, once, and is written only when it
    // has changed.
    #[test]
    fn the_town_is_kept() {
        use clawdmeter_core::usage::Window;
        let root = std::env::temp_dir().join(format!("cm-daemon-town-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&root);
        let paths = Paths::under(&root);
        let (a, b) = (root.join("a"), root.join("b"));
        std::fs::create_dir_all(&paths.state_dir).unwrap();
        let config = |dirs: &str| {
            std::fs::write(&paths.config_file, format!("config_dirs = {dirs}\ncodex_dirs =\nvoxel_world = true\n"))
        };
        config(&a.display().to_string()).unwrap();
        // Full days: today and the two before it, and with the other account
        // the ten before those.
        let now = unix_now();
        let secret = "nobody's business";
        let history = |dir: &PathBuf, days: std::ops::Range<i64>| {
            let line = |day| serde_json::json!({"display": secret, "timestamp": (now - day * 86_400) * 1000});
            let prompts: Vec<String> = days.flat_map(|d| vec![format!("{}\n", line(d)); 25]).collect();
            std::fs::create_dir_all(dir).unwrap();
            std::fs::write(dir.join("history.jsonl"), prompts.concat()).unwrap();
        };
        history(&a, 0..3);
        history(&b, 3..13);
        let open = || {
            let mut engine = Engine::new(Settings::load(&paths).unwrap());
            let mut kept = KeptTown { board: true, ..Default::default() };
            kept.follow(&paths, &mut engine);
            (engine, kept)
        };
        // An answer that shows the clock right, or doesn't.
        let answer = |(engine, kept): &mut (Engine, KeptTown), clock_right| {
            let week = Some(Window { pct: 10, resets_at: None });
            let r = clawdmeter_core::UsageReading { week, clock_right, ..Default::default() };
            engine.on_poll_results(now, vec![(a.clone(), Ok(r))]);
            kept.count_histories(engine);
            kept.save(&paths, engine);
            engine.town().map(Town::shown)
        };
        let shown = |e: &Engine| e.town().map(Town::shown);
        let file = || std::fs::read_to_string(paths.town_file()).unwrap();
        let mut now_on = open();
        assert_eq!(shown(&now_on.0), None);
        assert_eq!(answer(&mut now_on, false), None, "it can't be told how long ago the prompts were");
        assert!(!paths.town_file().exists());
        assert_eq!(answer(&mut now_on, true), Some((1000, 0)));
        let first = file();
        assert!(!first.contains(secret));

        // The history is only asked the first time: this one would be nothing.
        std::fs::remove_file(a.join("history.jsonl")).unwrap();
        let mut now_on = open();
        assert_eq!(shown(&now_on.0), Some((1000, 0)));
        assert_eq!(file(), first);
        std::fs::remove_file(paths.town_file()).unwrap();
        now_on.1.save(&paths, &now_on.0);
        assert!(!paths.town_file().exists(), "nothing has changed");

        // Another account is added while the app runs, and its history once.
        history(&a, 0..3);
        config(&format!("{}, {}", a.display(), b.display())).unwrap();
        now_on.0.update_settings(Settings::load(&paths).unwrap());
        let both = Some((1000 + 1000 + 3 * 1000 / 14, 0));
        for _ in 0..3 {
            assert_eq!(answer(&mut now_on, true), both);
        }
        assert!(!file().contains(secret));
        let mut now_on = open();
        assert_eq!(answer(&mut now_on, true), both, "nor after a restart");

        // Damaged: it begins anew, and what was there isn't thrown away.
        std::fs::write(paths.town_file(), &first[..first.len() / 2]).unwrap();
        let mut now_on = open();
        assert_eq!(shown(&now_on.0), None);
        assert_eq!(answer(&mut now_on, true), both);
        let aside = paths.town_file().with_extension("json.damaged");
        assert_eq!(std::fs::read_to_string(aside).unwrap(), first[..first.len() / 2]);

        // A later version's is left alone, and nothing is told of it.
        let later = r#"{"v":2,"streets":[]}"#;
        std::fs::write(paths.town_file(), later).unwrap();
        let mut now_on = open();
        assert_eq!(answer(&mut now_on, true), None);
        assert_eq!(file(), later);
        let _ = std::fs::remove_dir_all(&root);
    }

    /// The default settings, for one Claude account.
    fn one_account(paths: &Paths, dir: &std::path::Path) -> Settings {
        let settings = Settings::from_config(&Default::default(), paths, None);
        Settings { config_dirs: vec![dir.to_owned()], codex_dirs: Vec::new(), ..settings }
    }

    // Off, as it is at first, nothing is read, counted or written, whatever the
    // board can draw; and nothing any more once it is off again.
    #[test]
    fn the_town_waits_for_voxel_world() {
        use clawdmeter_core::usage::Window;
        let root = std::env::temp_dir().join(format!("cm-daemon-off-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&root);
        let paths = Paths::under(&root);
        let a = root.join("a");
        std::fs::create_dir_all(&paths.state_dir).unwrap();
        std::fs::create_dir_all(&a).unwrap();
        let now = unix_now();
        let history = |days: i64| {
            let line = |day| format!("{{\"timestamp\":{}}}\n", (now - day * 86_400) * 1000);
            std::fs::write(a.join("history.jsonl"), (0..days).map(|d| line(d).repeat(25)).collect::<String>()).unwrap();
        };
        let switch = |engine: &mut Engine, kept: &mut KeptTown, on: bool| {
            let config = format!("config_dirs = {}\ncodex_dirs =\nvoxel_world = {on}\n", a.display());
            std::fs::write(&paths.config_file, config).unwrap();
            engine.update_settings(Settings::load(&paths).unwrap());
            kept.follow(&paths, engine);
        };
        // What the loop does with an answer, and the town the board gets.
        let answer = |engine: &mut Engine, kept: &mut KeptTown| {
            let week = Some(Window { pct: 10, resets_at: None });
            let r = clawdmeter_core::UsageReading { week, clock_right: true, ..Default::default() };
            engine.on_poll_results(now, vec![(a.clone(), Ok(r))]);
            kept.count_histories(engine);
            kept.save(&paths, engine);
            engine.next_write(now, HostClock::default()).unwrap().payload.tn
        };
        history(3);
        let mut engine = Engine::new(one_account(&paths, &a));
        let mut kept = KeptTown::default();
        switch(&mut engine, &mut kept, false);
        let board = DeviceInfo { voxel: 1, ..info("v3.1.0") };
        take_board(&paths, &mut engine, &mut kept, Some(&board), None);
        assert_eq!(answer(&mut engine, &mut kept), None);
        assert!(engine.town().is_none() && !paths.town_file().exists());

        switch(&mut engine, &mut kept, true);
        assert!(paths.town_file().exists(), "at once, with what the history shows");
        assert_eq!(answer(&mut engine, &mut kept), Some(1000));
        let was = std::fs::read_to_string(paths.town_file()).unwrap();

        switch(&mut engine, &mut kept, false);
        assert_eq!(answer(&mut engine, &mut kept), None);
        assert!(engine.town().is_none());
        assert_eq!(std::fs::read_to_string(paths.town_file()).unwrap(), was);

        // Thrown away meanwhile: it begins anew and is written again.
        std::fs::remove_file(paths.town_file()).unwrap();
        switch(&mut engine, &mut kept, true);
        assert!(paths.town_file().exists());
        assert_eq!(answer(&mut engine, &mut kept), Some(1000));
        let _ = std::fs::remove_dir_all(&root);
    }

    #[test]
    fn that_no_answer_shows_the_date_is_said_once() {
        let a = PathBuf::from("/h/.claude");
        let paths = Paths::under(std::path::Path::new("/nowhere"));
        let mut engine = Engine::new(one_account(&paths, &a));
        let mut kept = KeptTown { wanted: true, ..Default::default() };
        assert!(!kept.no_date(&engine), "nobody was asked yet");
        // As `/usage` answers.
        engine.on_poll_results(unix_now(), vec![(a, Ok(clawdmeter_core::UsageReading::default()))]);
        assert!(!KeptTown::default().no_date(&engine), "it isn't wanted");
        assert!(kept.no_date(&engine));
        assert!(!kept.no_date(&engine));
    }

    // It asks for everything as soon as it is listened to, before the first
    // write: an alert that waited for the link goes out in that one alone.
    #[test]
    fn a_restarted_board_gets_an_alert_once() {
        use clawdmeter_core::attention::{Alert, AlertKind};
        use clawdmeter_core::usage::{SessionLimit, Window};
        let paths = Paths::under(std::path::Path::new("/nowhere"));
        let a = PathBuf::from("/h/.claude");
        let mut engine = Engine::new(one_account(&paths, &a));
        let now = unix_now();
        let reading = clawdmeter_core::UsageReading {
            session: Some(Window { pct: 10, resets_at: None }),
            session_limit: SessionLimit::Applies,
            ..Default::default()
        };
        engine.on_poll_results(now, vec![(a, Ok(reading))]);
        let at = SystemTime::now();
        let alert = Alert { message: String::new(), session: "s".into(), kind: AlertKind::Permission, at };
        engine.on_attention(Some(alert), &Default::default());

        let (tx, mut events) = mpsc::unbounded_channel();
        tx.send(DeviceEvent::Refresh).unwrap();
        take_board(&paths, &mut engine, &mut KeptTown::default(), None, None);
        hear_device(&mut events, &paths, &mut engine, &mut None, now);
        let w = engine.next_write(now, HostClock::default()).unwrap();
        assert!(w.payload.m.is_some());
        engine.mark_written(now, &w);
        hear_device(&mut events, &paths, &mut engine, &mut None, now + 1);
        assert!(engine.next_write(now + 1, HostClock::default()).is_none());
    }

    // The board's "Next account" button: each press saves the next choice,
    // the most recent account included, and the engine takes it at once;
    // with one account it does nothing.
    #[test]
    fn next_account_button_cycles_and_applies() {
        use clawdmeter_core::usage::{SessionLimit, Window};
        let root = std::env::temp_dir().join(format!("cm-daemon-next-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&root);
        let paths = Paths::under(&root);
        std::fs::create_dir_all(&paths.state_dir).unwrap();
        let (a, b) = (root.join("a"), root.join("b"));
        std::fs::write(&paths.config_file, format!("config_dirs = {}, {}\ncodex_dirs =\n", a.display(), b.display()))
            .unwrap();
        let now = unix_now();
        let reading = |pct| clawdmeter_core::UsageReading {
            session: Some(Window { pct, resets_at: None }),
            session_limit: SessionLimit::Applies,
            ..Default::default()
        };
        let mut engine = Engine::new(Settings::load(&paths).unwrap());
        engine.on_poll_results(now, vec![(a.clone(), Ok(reading(10))), (b.clone(), Ok(reading(5)))]);
        assert_eq!(engine.status(now).active_account, Some(a.clone()), "the highest, before any rise");
        let mut claude = None;
        let chosen = |e: &Engine| e.settings().device_account.clone();
        next_device_account(&paths, &mut engine, &mut claude, now);
        assert_eq!(chosen(&engine), Some(a.clone()), "a, chosen: the same numbers, shown without \"Auto:\"");
        assert_eq!(Settings::load(&paths).unwrap().device_account, Some(a.clone()), "saved");
        next_device_account(&paths, &mut engine, &mut claude, now);
        assert_eq!(chosen(&engine), Some(b.clone()));
        assert_eq!(engine.status(now).active_account, Some(b.clone()), "taken at once");
        next_device_account(&paths, &mut engine, &mut claude, now);
        assert_eq!(chosen(&engine), None, "round to the most recent account (a)");
        assert!(!std::fs::read_to_string(&paths.config_file).unwrap().contains("device_account"));
        assert_eq!(engine.status(now).active_account, Some(a.clone()));

        std::fs::write(&paths.config_file, format!("config_dirs = {}\ncodex_dirs =\n", a.display())).unwrap();
        let mut engine = Engine::new(Settings::load(&paths).unwrap());
        engine.on_poll_results(now, vec![(a, Ok(reading(10)))]);
        next_device_account(&paths, &mut engine, &mut claude, now);
        assert!(!std::fs::read_to_string(&paths.config_file).unwrap().contains("device_account"), "one account");
        let _ = std::fs::remove_dir_all(&root);
    }
}
