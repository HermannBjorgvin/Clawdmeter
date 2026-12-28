//! The flasher: plug in, confirm the board, flash. It is the
//! Flash page, and the setup wizard's board and flash steps.
//!
//! Steps: Connect → Identify → Firmware → Flash → Set up. Detection is the
//! three probes from the spec, cheapest first: the firmware's `info` command,
//! then chip and flash size from the ROM, then the user picks among what's
//! left, shown at true aspect ratio. Images come from the latest GitHub
//! Release (or a local release folder with a manifest-v3.json) and are checked
//! against the manifest's sha256 before anything is written.
//!
//! A board connected over Bluetooth whose firmware takes updates (its INFO
//! characteristic, in the tray's status) can skip the cable: the Connect step
//! offers "Update over Bluetooth", which goes straight to Firmware with the
//! board's own env. Install then hands the application image to the tray
//! (`ipc::save_firmware_request`, `AppCommand::FirmwareUpdate`), whose daemon
//! sends it over its link, and the Flash step follows the status file.

mod wiring;

use std::path::PathBuf;
use std::sync::Arc;
use std::time::{Duration, Instant};

use clawdmeter_core::{Paths, Settings};
pub use clawdmeter_flash::delivery::Via;
use clawdmeter_flash::delivery::{self, Firmware};
use clawdmeter_flash::device::{self, ChipInfo, DeviceError, FirmwareInfo, FlashProgress, Identification};
use clawdmeter_flash::diy::{self, Profile};
use clawdmeter_flash::release::{self, Release};
use clawdmeter_flash::{BoardImage, Manifest};
use futures::StreamExt as _;
use gpui::{div, img, prelude::*, px, Context, EventEmitter, PathPromptOptions, SharedString, Window};

use super::theme::{Theme, FONT_DISPLAY, FONT_MONO, R_M, R_PILL, R_S};
use super::widgets::{bar, button, caption, card, clawd, icon, kv, notice, para, pill, ButtonKind, Tone};
use super::{command, live_status, run_blocking, Navigate, REFRESH};
use crate::boards::{self, BoardInfo};
use crate::daemon::FirmwareRequest;
use crate::ipc::{self, AppCommand, FirmwareRecord, StatusSnapshot};
use crate::Page;

/// How long the tray gets to pick up a Bluetooth update before the page
/// says it didn't.
const BT_PICKUP: Duration = Duration::from_secs(15);
/// How long the update may vanish from the tray's status once it showed
/// (the tray quit or restarted) before the page gives up on it.
const BT_LOST: Duration = Duration::from_secs(45);

const STEPS: [&str; 5] = ["Connect", "Identify", "Firmware", "Flash", "Done"];

/// Where images come from.
#[derive(Clone)]
enum Source {
    Remote(Release),
    Local { dir: PathBuf, manifest: Manifest },
}

impl Source {
    fn manifest(&self) -> &Manifest {
        match self {
            Source::Remote(r) => &r.manifest,
            Source::Local { manifest, .. } => manifest,
        }
    }
    fn label(&self, home: &std::path::Path) -> String {
        match self {
            Source::Remote(_) => "GitHub".into(),
            Source::Local { dir, .. } => crate::tilde(&dir.display().to_string(), home),
        }
    }
    fn version(&self) -> String {
        let v = &self.manifest().version;
        if v.starts_with('v') {
            v.clone()
        } else {
            format!("v{v}")
        }
    }
}

/// Read a local release folder's manifest-v3.json.
fn load_local(path: &std::path::Path, app_version: &str) -> Result<Source, (String, bool)> {
    std::fs::read_to_string(path)
        .map_err(|e| format!("Couldn't open {}. {}", path.display(), crate::errors::io_message(&e)))
        .and_then(|s| {
            Manifest::parse(&s).map_err(|e| {
                log::warn!("{}: {e}", path.display());
                "This file isn't a valid Clawdmeter release manifest.".to_string()
            })
        })
        .and_then(|manifest| {
            release::check_firmware(app_version, &manifest.version).map_err(|e| e.to_string())?;
            delivery::for_installer(manifest).map_err(|e| e.to_string())
        })
        .map(|manifest| Source::Local { dir: path.parent().map(PathBuf::from).unwrap_or_default(), manifest })
        .map_err(|m| (m, false))
}

/// Where the flow currently is.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Step {
    /// Waiting for a board on USB.
    Connect,
    /// Asking the board who it is / picking among candidates.
    Identify,
    /// Downloading and checking the image.
    Firmware,
    /// Writing it.
    Flash,
    /// Written and restarted.
    Done,
}

/// Where the flasher is shown.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum FlashMode {
    /// The Flash page.
    Page,
    /// Inside the setup wizard: no step header, no done screen, and a board
    /// that already runs the latest firmware can skip flashing.
    Setup,
}

/// What the setup wizard listens for.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum FlashEvent {
    /// The board was flashed and restarted.
    Flashed,
    /// The board already runs the latest firmware; nothing was written.
    UpToDate,
}

impl Step {
    fn index(self) -> usize {
        self as usize
    }
}

enum FlashMsg {
    Log(String),
    Progress(f32),
    Finished(Result<(), String>),
}

/// What the flasher needs from USB. [`Usb`] is the real thing; tests drive
/// the window with a fake.
pub trait FlashHardware: Send + Sync + 'static {
    /// Attached Espressif ports.
    fn ports(&self) -> Vec<String>;
    /// List native ports and serial bridges. Only probe a bridge after explicit selection.
    fn custom_ports(&self) -> Vec<String> {
        Vec::new()
    }
    /// Probe 1: ask running firmware who it is.
    fn probe_info(&self, port: &str) -> Option<FirmwareInfo>;
    /// Probe 2: chip and flash size from the ROM bootloader.
    fn probe_chip(&self, port: &str) -> Result<ChipInfo, DeviceError>;
    /// Write the shared app, boot layout and preset and reset into it.
    fn flash(
        &self,
        port: &str,
        image: &Firmware,
        board: &BoardImage,
        profile: Option<Profile>,
        expected_mac: Option<&str>,
        progress: &mut dyn FnMut(FlashProgress),
    ) -> Result<(), DeviceError>;
}

/// The board on USB, through `clawdmeter_flash::device`.
pub struct Usb;

impl FlashHardware for Usb {
    fn ports(&self) -> Vec<String> {
        device::list_ports().into_iter().map(|p| p.path).collect()
    }
    fn custom_ports(&self) -> Vec<String> {
        device::diy_ports().into_iter().map(|p| p.path).collect()
    }
    fn probe_info(&self, port: &str) -> Option<FirmwareInfo> {
        device::probe_info(port, Duration::from_millis(1500)).ok().flatten()
    }
    fn probe_chip(&self, port: &str) -> Result<ChipInfo, DeviceError> {
        device::probe_chip(port)
    }
    fn flash(
        &self,
        port: &str,
        image: &Firmware,
        board: &BoardImage,
        profile: Option<Profile>,
        expected_mac: Option<&str>,
        progress: &mut dyn FnMut(FlashProgress),
    ) -> Result<(), DeviceError> {
        match expected_mac {
            Some(mac) => device::flash_selected(port, image, board, mac, profile, progress).map(|_| ()),
            None => device::flash_and_confirm(port, image, board, progress).map(|_| ()),
        }
    }
}

/// The flasher.
pub struct FlasherView {
    paths: Paths,
    hw: Arc<dyn FlashHardware>,
    step: Step,
    mode: FlashMode,
    /// On screen: only then does it listen on USB.
    active: bool,
    /// The release check has been started (it runs on first show).
    requested: bool,
    /// "Don't have one?": the supported boards with where to buy them.
    shop: bool,
    /// The firmware step's file, source and port details are open.
    details: bool,
    /// `None` while checking; `Err((message, no_release_yet))`.
    source: Option<Result<Source, (String, bool)>>,
    /// Some from explicitly entering the USB adapter chooser until restart.
    custom_ports: Option<Vec<String>>,
    choosing_controller: bool,
    /// The port list was opened from the first page, not the controller page.
    direct_ports: bool,
    /// The running firmware names a board this release doesn't list.
    unlisted: Option<String>,
    profile_help: wiring::Help,
    selected_controller: Option<diy::Controller>,
    another_port: bool,
    /// A draft never replaces the detected board or its saved wiring.
    wiring: Option<wiring::Editor>,
    port: Option<String>,
    probing: bool,
    info: Option<FirmwareInfo>,
    chip: Option<ChipInfo>,
    candidates: Vec<String>,
    pick: Option<String>,
    image: Option<Result<Firmware, String>>,
    download: f32,
    progress: f32,
    log: Vec<String>,
    flashing: bool,
    error: Option<String>,
    connected: bool,
    ticks: u32,
    /// USB, or the Bluetooth path.
    via: Via,
    /// The tray's status, re-read each tick while on screen or updating.
    live: Option<StatusSnapshot>,
    /// The Bluetooth request in flight: its id and when it went out.
    bt_request: Option<(u64, Instant)>,
    /// The selected peripheral, even if another board of this model connects.
    bt_key: Option<String>,
    /// The last update state the status showed for it.
    bt_state: Option<String>,
    /// When the status last showed it.
    bt_seen_at: Option<Instant>,
    /// It ended on the version the board already ran (`UpdateSnapshot::reinstall`).
    bt_reinstall: bool,
    /// How many of `candidates` show before "Show more": the identified board
    /// and its siblings, or every chip match when nothing named itself.
    shown: usize,
    /// The rest of `candidates` is unfolded.
    show_all: bool,
}

impl EventEmitter<Navigate> for FlasherView {}
impl EventEmitter<FlashEvent> for FlasherView {}

/// A board's illustration in a `w`×`h` box.
pub fn board_art(b: &BoardInfo, w: f32, h: f32) -> impl IntoElement {
    div()
        .flex()
        .flex_shrink_0()
        .items_center()
        .justify_center()
        .w(px(w))
        .h(px(h))
        .child(img(b.illustration()).w(px(w)).h(px(h)))
}

/// Every supported board with a link to buy it.
pub fn shop(t: &Theme) -> impl IntoElement {
    let mut grid = div().flex().flex_wrap().gap(px(10.));
    for (i, b) in boards::BOARDS.iter().enumerate() {
        let url = b.buy_url;
        grid = grid.child(
            div()
                .id(SharedString::from(format!("buy-{i}")))
                .debug_selector(move || format!("buy-{i}"))
                .flex()
                .flex_col()
                .items_center()
                .gap(px(2.))
                .w(px(146.))
                .pt(px(8.))
                .pb(px(12.))
                .rounded(px(R_M))
                .bg(t.panel)
                .cursor_pointer()
                .hover(|s| s.bg(t.track))
                .on_click(move |_, _, cx| cx.open_url(url))
                .child(board_art(b, 120., 110.))
                .child(div().text_size(px(13.5)).child(b.name))
                .child(div().text_size(px(11.5)).text_color(t.mute).child(b.summary))
                .child(div().pt(px(4.)).text_size(px(12.5)).text_color(t.accent).child("Buy ↗")),
        );
    }
    grid
}

impl FlasherView {
    /// Build. The release manifest is fetched and USB watched once the
    /// flasher is on screen ([`FlasherView::set_active`]). `manifest`: a local
    /// release `manifest-v3.json` to use instead of GitHub.
    pub fn new(paths: Paths, manifest: Option<PathBuf>, cx: &mut Context<Self>) -> Self {
        Self::with_hardware(paths, manifest, Arc::new(Usb), cx)
    }

    /// [`FlasherView::new`] with the USB side swapped out.
    pub fn with_hardware(
        paths: Paths,
        manifest: Option<PathBuf>,
        hw: Arc<dyn FlashHardware>,
        cx: &mut Context<Self>,
    ) -> Self {
        cx.spawn(async move |this, cx| loop {
            cx.background_executor().timer(REFRESH).await;
            if this.update(cx, |v, cx| v.tick(cx)).is_err() {
                break;
            }
        })
        .detach();
        let mut v = FlasherView {
            paths,
            hw,
            step: Step::Connect,
            mode: FlashMode::Page,
            active: false,
            requested: false,
            shop: false,
            details: false,
            source: None,
            custom_ports: None,
            choosing_controller: false,
            direct_ports: false,
            unlisted: None,
            profile_help: wiring::Help::Closed,
            selected_controller: None,
            another_port: false,
            wiring: None,
            port: None,
            probing: false,
            info: None,
            chip: None,
            candidates: Vec::new(),
            pick: None,
            image: None,
            download: 0.,
            progress: 0.,
            log: Vec::new(),
            flashing: false,
            error: None,
            connected: false,
            ticks: 0,
            via: Via::Usb,
            live: None,
            bt_request: None,
            bt_key: None,
            bt_state: None,
            bt_seen_at: None,
            bt_reinstall: false,
            shown: 0,
            show_all: false,
        };
        if let Some(m) = manifest {
            v.source = Some(load_local(&m, release::installer_version()));
            v.requested = true;
        }
        v
    }

    /// Show or hide the flasher. Shown, it checks for the release (once)
    /// and listens for a board on USB.
    pub fn set_active(&mut self, active: bool, cx: &mut Context<Self>) {
        self.active = active;
        if active && !self.requested {
            self.requested = true;
            self.fetch_release(cx);
        }
        cx.notify();
    }

    /// Page or setup-wizard presentation.
    pub fn set_mode(&mut self, mode: FlashMode, cx: &mut Context<Self>) {
        self.mode = mode;
        cx.notify();
    }

    /// Where the flow is.
    pub fn step(&self) -> Step {
        self.step
    }

    /// Pick a board among the candidates and fetch its image (what the
    /// picker and Continue do).
    pub fn choose(&mut self, env: &str, cx: &mut Context<Self>) {
        self.pick = Some(env.to_owned());
        self.start_download(cx);
    }

    /// Write the fetched image (what the Flash button does).
    pub fn flash(&mut self, cx: &mut Context<Self>) {
        self.install(cx);
    }

    /// Install the fetched image the way this run reaches the board.
    fn install(&mut self, cx: &mut Context<Self>) {
        match self.via {
            Via::Usb => self.start_flash(cx),
            Via::Bluetooth => self.start_bluetooth(cx),
        }
    }

    /// Open or close the "Don't have one?" board list.
    pub fn show_shop(&mut self, open: bool, cx: &mut Context<Self>) {
        self.shop = open;
        cx.notify();
    }

    /// The board picked (or identified) in this run.
    pub fn picked(&self) -> Option<&str> {
        if let Some(wiring) = &self.wiring {
            Some(wiring.profile.controller.env())
        } else {
            self.pick.as_deref()
        }
    }

    /// Boards the identified chip could be.
    pub fn candidates(&self) -> &[String] {
        &self.candidates
    }

    /// How many candidates the Identify page shows, whether the fold is open,
    /// and whether it has to be because the pick is past it.
    fn fold(&self) -> (usize, bool, bool) {
        let past_fold = self
            .pick
            .as_ref()
            .and_then(|p| self.candidates.iter().position(|c| c == p))
            .is_some_and(|i| i >= self.shown);
        let unfolded = self.show_all || past_fold;
        let visible = if unfolded { self.candidates.len() } else { self.shown.min(self.candidates.len()) };
        (visible, unfolded, past_fold)
    }

    /// Writing to the board right now (don't walk away).
    pub fn flashing(&self) -> bool {
        self.flashing
    }

    /// The fetched image is ready to write.
    pub fn image_ready(&self) -> bool {
        matches!(self.image, Some(Ok(_)))
    }

    /// The board on USB already runs this release (or newer).
    pub fn up_to_date(&self) -> bool {
        let (Some(info), Some(Ok(source))) = (&self.info, &self.source) else { return false };
        // Picking another board than the one the firmware named is a change,
        // whatever version it runs.
        if diy::is_custom(&info.env) && self.saved_profile().is_none() {
            return false;
        }
        if self.wiring.is_some() || self.pick.as_deref().is_some_and(|p| p != info.env) {
            return false;
        }
        info.ver.trim_start_matches(['v', 'V']).starts_with(|c: char| c.is_ascii_digit())
            && !clawdmeter_flash::manifest::is_newer(&source.manifest().version, &info.ver)
    }

    fn fetch_release(&mut self, cx: &mut Context<Self>) {
        self.source = None;
        let repo = Settings::load(&self.paths)
            .map(|s| s.release_repo)
            .unwrap_or_else(|_| clawdmeter_flash::DEFAULT_RELEASE_REPO.into());
        run_blocking(
            cx,
            move || {
                release::release_for_app(&repo, release::installer_version()).map_err(|e| {
                    log::warn!("release check for {repo}: {e} ({})", e.detail().unwrap_or_default());
                    let custom = repo != clawdmeter_flash::DEFAULT_RELEASE_REPO;
                    let none_yet = matches!(e, release::ReleaseError::NoRelease);
                    let msg = match (none_yet, custom) {
                        (true, true) => format!("No firmware release was found in {repo}."),
                        _ => e.to_string(),
                    };
                    (msg, none_yet)
                })
            },
            |v, r, cx| {
                if let Ok(rel) = &r {
                    let _ = std::fs::create_dir_all(&v.paths.cache_dir);
                    let _ = std::fs::write(ipc::latest_release_file(&v.paths), &rel.manifest.version);
                }
                v.source = Some(r.map(Source::Remote));
                if v.step == Step::Identify && v.candidates.is_empty() && !v.probing {
                    v.identify(cx);
                }
            },
        );
    }

    fn open_local(&mut self, cx: &mut Context<Self>) {
        let rx = cx.prompt_for_paths(PathPromptOptions {
            files: true,
            directories: false,
            multiple: false,
            prompt: Some("Choose a Clawdmeter manifest-v3.json".into()),
        });
        cx.spawn(async move |this, cx| {
            if let Ok(Ok(Some(mut paths))) = rx.await {
                let Some(path) = paths.pop() else { return };
                let _ = this.update(cx, |v, cx| {
                    v.source = Some(load_local(&path, release::installer_version()));
                    v.error = None;
                    if v.port.is_some() && !v.probing {
                        v.step = Step::Identify;
                        v.identify(cx);
                    }
                    cx.notify();
                });
            }
        })
        .detach();
    }

    /// How the image goes to the board.
    pub fn via(&self) -> Via {
        self.via
    }

    /// The connected board, when it takes updates over Bluetooth and this
    /// release has an image for it: its env and the version it runs.
    fn bluetooth_board(&self) -> Option<(String, String, Offer)> {
        let live = self.live.as_ref().filter(|s| s.link == "connected" && s.device_ota == Some(true))?;
        live.device_key.as_deref().filter(|key| !key.is_empty())?;
        let env = live.device_env.clone()?;
        if diy::is_custom(&env) {
            return None;
        }
        let source = self.source.as_ref()?.as_ref().ok()?;
        let board = source.manifest().board(&env)?;
        let installed = live.device_ver.as_ref()?;
        let offer = release_offer(&source.manifest().version, installed);
        if matches!(offer, Offer::Older | Offer::Local) {
            return Some((env, installed.clone(), offer));
        }
        delivery::can_update(
            &env,
            installed,
            &source.manifest().version,
            live.device_ota_slot?,
            board.app.size? as usize,
        )
        .then(|| (env, installed.clone(), offer))
    }

    fn bluetooth_target(&self) -> Option<String> {
        let (env, _, offer) = self.bluetooth_board()?;
        matches!(offer, Offer::Update | Offer::Reinstall).then_some(env)
    }

    /// Take the Bluetooth path for the connected board: fetch its image.
    pub fn update_over_bluetooth(&mut self, cx: &mut Context<Self>) {
        let Some(env) = self.bluetooth_target() else { return };
        self.bt_key = self.live.as_ref().and_then(|s| s.device_key.clone());
        self.via = Via::Bluetooth;
        self.pick = Some(env);
        self.error = None;
        self.start_download(cx);
    }

    fn tick(&mut self, cx: &mut Context<Self>) {
        self.ticks += 1;
        let bt_running = self.via == Via::Bluetooth && self.step == Step::Flash;
        if self.active || bt_running {
            self.live = live_status(&self.paths);
        }
        if !bt_running && self.active && self.mode == FlashMode::Page && self.step == Step::Connect {
            self.adopt_running_update();
        }
        if self.via == Via::Bluetooth && self.step == Step::Flash {
            self.follow_bluetooth(cx);
        }
        if self.active
            && self.step == Step::Connect
            && !self.choosing_controller
            && !self.probing
            && self.ticks.is_multiple_of(2)
        {
            if self.custom_ports.is_some() {
                self.custom_ports = Some(self.hw.custom_ports());
            } else if let Some(p) = self.hw.ports().into_iter().next() {
                self.port = Some(p);
                self.step = Step::Identify;
                self.identify(cx);
            }
        }
        // Port enumeration is passive. Never probe another adapter without a click.
        if self.active
            && self.step == Step::Identify
            && self.custom_ports.is_none()
            && self.wiring.is_none()
            && self.ticks.is_multiple_of(2)
            && self.has_custom_image()
        {
            self.another_port = self.hw.custom_ports().iter().any(|p| Some(p) != self.port.as_ref());
        }
        if self.step == Step::Done {
            self.connected = live_status(&self.paths).is_some_and(|s| s.link == "connected");
        }
        if self.active {
            cx.notify();
        }
    }

    /// Start a new build. A controller choice never overrides the ROM probe.
    pub fn choose_controller(&mut self, selected: diy::Controller, cx: &mut Context<Self>) {
        if !self.choosing_controller
            || !matches!(&self.source, Some(Ok(s)) if s.manifest().board(selected.env()).is_some())
        {
            return;
        }
        if self.controller() == Some(selected) {
            self.choosing_controller = false;
            // Only edit_wiring needs it: Back must not bring the choice along.
            self.selected_controller = Some(selected);
            self.edit_wiring(cx);
            self.selected_controller = None;
        } else {
            self.open_custom_ports(Some(selected), cx);
        }
    }

    /// Look at a USB serial adapter: a configured board names itself, and a
    /// blank one gets the list of boards with its chip.
    pub fn choose_existing(&mut self, cx: &mut Context<Self>) {
        let direct = !self.choosing_controller;
        if direct
            && (self.custom_ports.is_some() || self.probing || !matches!(self.step, Step::Connect | Step::Identify))
        {
            return;
        }
        self.open_custom_ports(None, cx);
        self.direct_ports = direct;
    }

    fn open_custom_ports(&mut self, selected: Option<diy::Controller>, cx: &mut Context<Self>) {
        self.restart();
        self.selected_controller = selected;
        self.custom_ports = Some(self.hw.custom_ports());
        cx.notify();
    }

    fn identify(&mut self, cx: &mut Context<Self>) {
        // What answered, its chip, the match, and a name this release doesn't list.
        type Found = (Option<FirmwareInfo>, Option<ChipInfo>, Identification, Option<String>);
        let Some(port) = self.port.clone() else { return };
        let Some(Ok(source)) = self.source.clone() else { return };
        self.probing = true;
        self.wiring = None;
        let selected_port = port.clone();
        let manual = self.custom_ports.is_some();
        self.error = None;
        self.candidates.clear();
        self.shown = 0;
        self.show_all = false;
        self.pick = None;
        self.info = None;
        self.chip = None;
        self.unlisted = None;
        let hw = self.hw.clone();
        run_blocking(
            cx,
            move || -> Result<Found, String> {
                let manifest = source.manifest();
                let mut unlisted = None;
                // Probe 1: running firmware names its env.
                if let Some(info) = hw.probe_info(&port) {
                    if manifest.board(&info.env).is_some() {
                        // A USB-UART path can be reused while the wiring editor is open.
                        // Remember the chip itself before offering a write or retry.
                        let chip = if manual || diy::is_custom(&info.env) {
                            Some(hw.probe_chip(&port).map_err(|e| e.to_string())?)
                        } else {
                            None
                        };
                        return Ok((Some(info.clone()), chip, Identification::Firmware(info), None));
                    }
                    if diy::is_custom(&info.env) {
                        return Err("This release has no firmware for custom boards.".into());
                    }
                    // A home-made build, or a board newer than this release:
                    // offer the boards that fit its chip, and say so.
                    unlisted = Some(info.env);
                }
                // Probe 2: chip and flash size from the ROM.
                let chip = hw.probe_chip(&port).map_err(|e| e.to_string())?;
                let id = device::identify_from_chip(manifest, &chip);
                Ok((None, Some(chip), id, unlisted))
            },
            move |v, r, cx| {
                v.probing = false;
                if v.step != Step::Identify || v.port.as_ref() != Some(&selected_port) {
                    return;
                }
                match r {
                    Err(e) => v.error = Some(e),
                    Ok((info, chip, id, unlisted)) => {
                        v.unlisted = unlisted;
                        if (manual || info.as_ref().is_some_and(|i| diy::is_custom(&i.env)))
                            && chip.as_ref().and_then(|c| c.mac.as_deref()).is_none_or(str::is_empty)
                        {
                            v.error = Some("Couldn’t verify the board’s identity. Select its USB port again.".into());
                            return;
                        }
                        if info
                            .as_ref()
                            .and_then(|i| diy::Controller::from_env(&i.env))
                            .is_some_and(|c| chip.as_ref().is_none_or(|rom| rom.chip != c.chip()))
                        {
                            v.error = Some(
                                "The saved controller doesn’t match the USB device. Reconnect and try again.".into(),
                            );
                            return;
                        }
                        if let (Some(expected), Some(actual)) = (v.selected_controller, &chip) {
                            if expected.chip() != actual.chip {
                                v.error = Some(format!(
                                    "This port has an {}, not an {}. Choose another port or controller.",
                                    device::pretty_chip(&actual.chip),
                                    expected.name()
                                ));
                                return;
                            }
                        }
                        v.chip = chip;
                        if let Some(i) = &info {
                            let _ = ipc::save_firmware_record(
                                &v.paths,
                                &FirmwareRecord { env: i.env.clone(), ver: i.ver.clone() },
                            );
                        }
                        v.info = info;
                        // Without a chosen controller this may be a stock board
                        // behind a USB serial adapter: list those first.
                        let wiring = v.selected_controller.is_some() || matches!(id, Identification::Unsupported(_));
                        if v.custom_ports.is_some() && v.info.is_none() && wiring {
                            if v.can_wire() {
                                v.edit_wiring(cx);
                            } else {
                                v.error = Some("No custom firmware fits this board. It takes an ESP32, ESP32-S3 or ESP32-C6 with at least 4 MB of flash.".into());
                            }
                            return;
                        }
                        match id {
                            Identification::Firmware(i) => {
                                let (candidates, shown) = match &v.source {
                                    Some(Ok(source)) if diy::is_custom(&i.env) => {
                                        // Offer recovery to stock images for the physical flash size.
                                        // Never offer the other controllers' custom images.
                                        let mut out = vec![i.env.clone()];
                                        if let Some(chip) = &v.chip {
                                            out.extend(
                                                source
                                                    .manifest()
                                                    .candidates(&chip.chip, chip.flash_mb)
                                                    .into_iter()
                                                    .map(|b| b.env.clone()),
                                            );
                                        }
                                        (out, 1)
                                    }
                                    Some(Ok(source)) => firmware_candidates(source.manifest(), &i.env),
                                    _ => (vec![i.env.clone()], 1),
                                };
                                v.candidates = candidates;
                                v.shown = shown;
                                v.pick = Some(i.env);
                            }
                            Identification::Unique(env) => {
                                v.candidates = vec![env.clone()];
                                v.shown = 1;
                                v.pick = Some(env);
                            }
                            Identification::Choose(envs) => {
                                v.shown = envs.len();
                                v.candidates = envs;
                            }
                            Identification::Unsupported(_) if v.can_wire() => {}
                            Identification::Unsupported(c) => {
                                v.error = Some(format!(
                                    "This board has an {}{}. None of the boards in this release match it.",
                                    device::pretty_chip(&c.chip),
                                    c.flash_mb.map(|m| format!(" with {m} MB of flash")).unwrap_or_default()
                                ))
                            }
                        }
                    }
                }
            },
        );
    }

    fn board_image(&self) -> Option<BoardImage> {
        let source = self.source.as_ref()?.as_ref().ok()?;
        source.manifest().board(self.picked()?).cloned()
    }

    fn start_download(&mut self, cx: &mut Context<Self>) {
        let (Some(Ok(source)), Some(board)) = (self.source.clone(), self.board_image()) else { return };
        if diy::is_custom(&board.env) && self.profile().is_none() {
            return;
        }
        let env = board.env.clone();
        self.step = Step::Firmware;
        self.image = None;
        self.download = 0.;
        let cache = self.paths.cache_dir.clone();
        let via = self.via;
        let (tx, mut rx) = futures::channel::mpsc::unbounded::<Result<f32, Result<Firmware, String>>>();
        cx.background_executor()
            .spawn(async move {
                let r = match &source {
                    Source::Remote(rel) => Firmware::download(rel, &board, &cache, via, |done, total| {
                        if total > 0 {
                            let _ = tx.unbounded_send(Ok(done as f32 / total as f32));
                        }
                    })
                    .map_err(|e| e.to_string()),
                    Source::Local { dir, manifest } => {
                        Firmware::local(manifest, &board, dir, via).map_err(|e| match e {
                            release::ReleaseError::MissingAsset(file) => {
                                format!("Place {file} in the same folder as manifest-v3.json.")
                            }
                            e => e.to_string(),
                        })
                    }
                };
                let _ = tx.unbounded_send(Err(r));
            })
            .detach();
        cx.spawn(async move |this, cx| {
            while let Some(m) = rx.next().await {
                let stop = m.is_err();
                let _ = this.update(cx, |v, cx| {
                    if v.step != Step::Firmware || v.via != via || v.picked() != Some(env.as_str()) {
                        return;
                    }
                    match m {
                        Ok(f) => v.download = f,
                        Err(r) => {
                            v.download = 1.;
                            v.image = Some(r);
                        }
                    }
                    cx.notify();
                });
                if stop {
                    break;
                }
            }
        })
        .detach();
    }

    fn start_flash(&mut self, cx: &mut Context<Self>) {
        let profile = self.profile();
        let expected_mac = if self.custom_ports.is_some()
            || profile.is_some()
            || self.info.as_ref().is_some_and(|i| diy::is_custom(&i.env))
        {
            self.chip.as_ref().and_then(|chip| chip.mac.clone())
        } else {
            None
        };
        if self.picked().is_some_and(diy::is_custom) && profile.is_none() {
            return;
        }
        let (Some(Ok(data)), Some(board), Some(port)) = (self.image.clone(), self.board_image(), self.port.clone())
        else {
            return;
        };
        let version = self.source.as_ref().and_then(|s| s.as_ref().ok()).map(Source::version).unwrap_or_default();
        self.step = Step::Flash;
        self.flashing = true;
        self.progress = 0.;
        self.error = None;
        self.log = vec![
            format!("USB port: {port}"),
            format!("{} ({:.1} MB), checksum verified", board.app.file, data.app().len() as f32 / 1_048_576.),
        ];
        let (tx, mut rx) = futures::channel::mpsc::unbounded::<FlashMsg>();
        let hw = self.hw.clone();
        cx.background_executor()
            .spawn(async move {
                let _ = tx.unbounded_send(FlashMsg::Log("Restarting the board into its bootloader…".into()));
                let mut total = data.app().len().max(1);
                let r = hw.flash(&port, &data, &board, profile, expected_mac.as_deref(), &mut |p| {
                    let m = match p {
                        FlashProgress::Start { total: t } => {
                            total = t.max(1);
                            FlashMsg::Log(format!("Writing {:.1} MB…", t as f32 / 1_048_576.))
                        }
                        FlashProgress::Write { done } => FlashMsg::Progress(done as f32 / total as f32),
                        FlashProgress::Verify => FlashMsg::Log("Verifying firmware…".into()),
                        FlashProgress::Done if profile.is_some() => {
                            FlashMsg::Log("Restarting to save and verify the display profile…".into())
                        }
                        FlashProgress::Done => FlashMsg::Log("Restarting the board…".into()),
                    };
                    let _ = tx.unbounded_send(m);
                });
                let _ = tx.unbounded_send(FlashMsg::Finished(r.map_err(|e| e.to_string())));
            })
            .detach();
        let env = self.picked().unwrap_or_default().to_owned();
        cx.spawn(async move |this, cx| {
            while let Some(m) = rx.next().await {
                let fin = matches!(m, FlashMsg::Finished(_));
                let env = env.clone();
                let version = version.clone();
                let _ = this.update(cx, |v, cx| {
                    match m {
                        FlashMsg::Log(l) => v.log.push(l),
                        FlashMsg::Progress(p) => v.progress = p,
                        FlashMsg::Finished(Ok(())) => {
                            v.flashing = false;
                            v.progress = 1.;
                            v.log.push("Firmware installed".into());
                            let ver = version.trim_start_matches('v').to_owned();
                            let _ = ipc::save_firmware_record(&v.paths, &FirmwareRecord { env, ver });
                            command(&v.paths, AppCommand::Reconnect);
                            v.step = Step::Done;
                            cx.emit(FlashEvent::Flashed);
                        }
                        FlashMsg::Finished(Err(e)) => {
                            v.flashing = false;
                            v.log.push("Installation stopped.".into());
                            v.error = Some(e);
                        }
                    }
                    cx.notify();
                });
                if fin {
                    break;
                }
            }
        })
        .detach();
    }

    /// Hand the application image to the tray to send over Bluetooth.
    fn start_bluetooth(&mut self, cx: &mut Context<Self>) {
        let (Some(Ok(data)), Some(board)) = (self.image.clone(), self.board_image()) else { return };
        let version = self.source.as_ref().and_then(|s| s.as_ref().ok()).map(Source::version).unwrap_or_default();
        self.step = Step::Flash;
        self.progress = 0.;
        self.error = None;
        self.bt_state = None;
        self.bt_reinstall = false;
        if self.bluetooth_target().is_none_or(|env| env != board.env)
            || self.live.as_ref().and_then(|s| s.device_key.as_ref()) != self.bt_key.as_ref()
        {
            self.error = Some("The connected board changed. Reconnect and try again.".into());
            return;
        }
        let app = data.app();
        let dir = self.paths.cache_dir.join("firmware-update");
        let image = dir.join(format!("{}-{version}.bin", board.env));
        // One image at a time: the daemon reads the whole file when it starts
        // sending, so earlier ones are done with.
        let _ = std::fs::remove_dir_all(&dir);
        let id = std::time::SystemTime::now()
            .duration_since(std::time::UNIX_EPOCH)
            .map(|d| d.as_millis() as u64)
            .unwrap_or_default();
        let req = FirmwareRequest {
            device_key: self.bt_key.clone().expect("selected peripheral"),
            image: image.clone(),
            env: board.env.clone(),
            version: version.clone(),
            sha256: board.app.sha256.clone(),
            id,
        };
        let sent = std::fs::create_dir_all(&dir)
            .and_then(|()| std::fs::write(&image, app))
            .and_then(|()| ipc::save_firmware_request(&self.paths, &req))
            .and_then(|()| ipc::send_command(&self.paths, &AppCommand::FirmwareUpdate));
        if let Err(e) = sent {
            self.error = Some(format!("Couldn't hand the firmware to Clawdmeter. {}", crate::errors::io_message(&e)));
            return;
        }
        self.flashing = true;
        self.bt_request = Some((id, Instant::now()));
        self.bt_seen_at = None;
        let name = self.live.as_ref().and_then(|s| s.device_name.clone()).unwrap_or_else(|| "Clawdmeter".into());
        self.log = vec![
            format!("Bluetooth: {name}"),
            format!("{} ({:.1} MB of firmware), checksum verified", board.app.file, app.len() as f32 / 1_048_576.),
            "Asking the board to start…".into(),
        ];
        cx.notify();
    }

    /// A window opened while the tray is still on a Bluetooth update (the
    /// last window was closed mid-way) follows that update instead of
    /// offering another.
    fn adopt_running_update(&mut self) {
        let Some(u) = self.live.as_ref().and_then(|s| s.firmware_update.clone()).filter(|u| u.running()) else {
            return;
        };
        self.via = Via::Bluetooth;
        self.step = Step::Flash;
        self.flashing = true;
        self.error = None;
        self.bt_request = Some((u.id, Instant::now()));
        self.bt_state = None;
        self.bt_reinstall = false;
        self.bt_seen_at = Some(Instant::now());
        self.progress = u.fraction();
        self.log = vec![format!("Installing {} over Bluetooth…", u.version)];
    }

    /// Follow the tray's progress on the Bluetooth update.
    fn follow_bluetooth(&mut self, cx: &mut Context<Self>) {
        let Some((id, sent)) = self.bt_request else { return };
        if !self.flashing {
            return;
        }
        let update = self.live.as_ref().and_then(|s| s.firmware_update.clone()).filter(|u| u.id == id);
        let Some(u) = update else {
            let error = match self.bt_seen_at {
                None if sent.elapsed() > BT_PICKUP => {
                    "The update didn't start. Check that Clawdmeter is running and the board connected."
                }
                Some(t) if t.elapsed() > BT_LOST => {
                    "Lost track of the update. Check that Clawdmeter is running. An unfinished update leaves the old \
                     firmware in place."
                }
                _ => return,
            };
            self.flashing = false;
            self.error = Some(error.into());
            self.log.push("Installation stopped.".into());
            return;
        };
        self.bt_seen_at = Some(Instant::now());
        self.progress = u.fraction();
        if self.bt_state.as_deref() != Some(u.state.as_str()) {
            match u.state.as_str() {
                "confirming" => self.log.push("Waiting for the update to be allowed on the board…".into()),
                "sending" => self.log.push("Sending firmware over Bluetooth…".into()),
                "verifying" => self.log.push("Checking the firmware on the board…".into()),
                "restarting" => self.log.push("Waiting for the board to restart…".into()),
                _ => {}
            }
            self.bt_state = Some(u.state.clone());
        }
        match u.state.as_str() {
            "done" => {
                self.flashing = false;
                self.progress = 1.;
                self.bt_reinstall = u.reinstall;
                self.log.push(if u.reinstall {
                    format!("The board confirmed reinstalling {}.", u.version)
                } else {
                    format!("Firmware installed: the board runs {}", u.version)
                });
                self.step = Step::Done;
                cx.emit(FlashEvent::Flashed);
            }
            "failed" => {
                self.flashing = false;
                self.log.push("Installation stopped.".into());
                self.error = Some(u.error.unwrap_or_else(|| "The update stopped.".into()));
            }
            _ => {}
        }
    }

    /// One step back (the wizard's Back). False at the first step.
    pub fn back(&mut self) -> bool {
        self.profile_help = wiring::Help::Closed;
        match self.step {
            // With nothing to pick from, Back returns directly to the port list.
            Step::Connect | Step::Identify
                if self.choosing_controller
                    && (self.custom_ports.is_none() || self.info.is_some() || !self.candidates.is_empty()) =>
            {
                self.choosing_controller = false;
            }
            Step::Connect if self.custom_ports.is_some() => {
                let direct = self.direct_ports;
                self.restart();
                self.choosing_controller = !direct;
            }
            Step::Connect => return false,
            Step::Identify
                if self.wiring.is_some()
                    && (self.info.is_some() || self.custom_ports.is_none() || !self.candidates.is_empty()) =>
            {
                self.wiring = None;
                self.choosing_controller = self.custom_ports.is_none() && self.saved_profile().is_none();
                if self.choosing_controller || self.info.is_none() {
                    self.selected_controller = None;
                }
            }
            Step::Identify if self.custom_ports.is_some() => {
                let ports = self.custom_ports.take();
                let (controller, direct) = (self.selected_controller, self.direct_ports);
                self.restart();
                self.selected_controller = controller;
                self.direct_ports = direct;
                self.custom_ports = ports;
            }
            Step::Identify | Step::Done => self.restart(),
            Step::Firmware if self.via == Via::Bluetooth => self.restart(),
            Step::Firmware => self.step = Step::Identify,
            Step::Flash if !self.flashing => self.step = Step::Firmware,
            Step::Flash => {}
        }
        true
    }

    /// Back to "plug it in".
    pub fn restart(&mut self) {
        self.step = Step::Connect;
        self.custom_ports = None;
        self.profile_help = wiring::Help::Closed;
        self.choosing_controller = false;
        self.direct_ports = false;
        self.unlisted = None;
        self.selected_controller = None;
        self.another_port = false;
        self.wiring = None;
        self.port = None;
        self.info = None;
        self.chip = None;
        self.candidates.clear();
        self.shown = 0;
        self.show_all = false;
        self.pick = None;
        self.image = None;
        self.error = None;
        self.log.clear();
        self.progress = 0.;
        self.ticks = 0;
        self.via = Via::Usb;
        self.bt_request = None;
        self.bt_key = None;
        self.bt_state = None;
        self.bt_reinstall = false;
        self.bt_seen_at = None;
    }

    // --------------------------------------------------------------- views

    fn steps(&self, t: &Theme) -> impl IntoElement {
        let mut row = div().flex().items_center().gap(px(6.)).flex_wrap();
        let custom = self.choosing_controller
            || (self.step == Step::Connect && self.selected_controller.is_some())
            || self.wiring.is_some();
        let steps = if custom { &["Controller", "Screen", "Review", "Flash", "Done"] } else { &STEPS };
        let current = if self.choosing_controller { 0 } else { self.step.index() };
        for (i, s) in steps.iter().enumerate() {
            let (done, on) = (i < current, i == current);
            let c = if on {
                t.accent
            } else if done {
                t.ok
            } else {
                t.track
            };
            row = row.child(
                div()
                    .flex()
                    .items_center()
                    .gap(px(6.))
                    .px(px(10.))
                    .py(px(4.))
                    .rounded(px(R_PILL))
                    .when(on, |d| d.bg(t.panel))
                    .text_size(px(12.5))
                    .text_color(if on || done { t.text } else { t.mute })
                    .child(div().size(px(8.)).rounded(px(R_PILL)).bg(c))
                    .child(*s),
            );
        }
        row
    }

    fn source_problem(&self, t: &Theme, cx: &mut Context<Self>) -> Option<gpui::Div> {
        let (msg, none_yet) = match &self.source {
            None => return Some(div().flex().justify_center().child(caption(t, "Checking for firmware…"))),
            Some(Ok(_)) => return None,
            Some(Err(e)) => e.clone(),
        };
        let (me1, me2) = (cx.entity().downgrade(), cx.entity().downgrade());
        Some(
            notice(t, if none_yet { Tone::Plain } else { Tone::Warn }, msg).child(
                div()
                    .flex()
                    .gap(px(8.))
                    .pl(px(18.))
                    .child(button(t, "local", "Open manifest-v3.json…", ButtonKind::Small, true, move |_, _, cx| {
                        let _ = me2.update(cx, |v, cx| v.open_local(cx));
                    }))
                    .child(button(t, "retry-release", "Check again", ButtonKind::Small, true, move |_, _, cx| {
                        let _ = me1.update(cx, |v, cx| v.fetch_release(cx));
                    })),
            ),
        )
    }

    fn connect_view(&mut self, t: &Theme, cx: &mut Context<Self>) -> gpui::Div {
        let shop_open = self.shop;
        // A board on Bluetooth that takes updates needs no cable: the
        // Bluetooth card leads, and USB is the other way. Plugging one in
        // still takes over, as always.
        let bluetooth = self.mode == FlashMode::Page && self.bluetooth_board().is_some();
        let (title, usb) = if bluetooth {
            ("Update your board", self.bluetooth_target().map(|_| "Or connect it over USB."))
        } else {
            ("Connect your board", None)
        };
        let mut d = div()
            .flex()
            .flex_col()
            .items_center()
            .gap(px(12.))
            .pt(px(18.))
            .child(clawd(4.))
            .child(div().font_family(FONT_DISPLAY).text_size(px(22.)).child(title));
        // Without Bluetooth, the line about it (older firmware, a one-slot
        // board) goes under the USB prompt instead.
        let card = if self.mode == FlashMode::Page { self.bluetooth_card(t, cx) } else { None };
        let (card_first, card_last) = if bluetooth { (card, None) } else { (None, card) };
        if let Some(c) = card_first {
            d = d.child(div().w_full().pb(px(4.)).child(c));
        }
        d = d
            .children(usb.map(|s| div().max_w(px(420.)).text_center().child(para(t, s))))
            .child(pill(t, "Waiting for USB", if bluetooth { Tone::Plain } else { Tone::Accent }))
            .child(
                div()
                    .id("shop-toggle")
                    .debug_selector(|| "shop-toggle".into())
                    .pt(px(8.))
                    .text_size(px(13.))
                    .text_color(t.accent)
                    .cursor_pointer()
                    .hover(|s| s.text_color(t.focus))
                    .on_click(cx.listener(|v, _, _, cx| {
                        v.shop = !v.shop;
                        cx.notify();
                    }))
                    .child(if shop_open { "Hide supported boards" } else { "View supported boards" }),
            );
        d = d.child(self.port_link(t, cx)).child(self.custom_link(t, cx, false));
        if shop_open {
            d = d.child(div().pt(px(4.)).child(shop(t)));
        }
        if let Some(p) = self.source_problem(t, cx) {
            d = d.child(div().w_full().pt(px(8.)).child(p));
        }
        if let Some(c) = card_last {
            d = d.child(div().w_full().pt(px(8.)).child(c));
        }
        d
    }

    /// "Update over Bluetooth" for a connected board that takes updates;
    /// a line saying why not for one that doesn't.
    fn bluetooth_card(&self, t: &Theme, cx: &mut Context<Self>) -> Option<gpui::AnyElement> {
        let live = self.live.as_ref().filter(|s| s.link == "connected")?;
        let Some((env, have, offer)) = self.bluetooth_board() else {
            let why = match live.device_ota {
                Some(false) if live.device_ota_slot.unwrap_or(0) > 0 => {
                    "To update this board over Bluetooth, update Clawdmeter first."
                }
                Some(false) => "The connected board updates over USB only.",
                // Firmware from before Bluetooth updates: no INFO.
                None => "After this install over USB, supported boards update over Bluetooth.",
                Some(true) if matches!(self.source, Some(Ok(_))) => {
                    "Use USB to install this release on the connected board."
                }
                Some(true) => return None,
            };
            return Some(div().flex().justify_center().child(caption(t, why)).into_any_element());
        };
        let latest = self.source.as_ref().and_then(|s| s.as_ref().ok()).map(Source::version).unwrap_or_default();
        let info = boards::board(&env);
        let name = info.map(|b| b.name.to_owned()).unwrap_or_else(|| env.clone());
        // No Bluetooth install that may go backwards (an older release, or
        // any over a local build): it may predate Bluetooth updates, and the
        // board would come back without INFO (USB only, and a restart check
        // that can't tell it went fine).
        let (text, action) = match offer {
            Offer::Update => (
                format!("{name} is connected and runs {have}."),
                Some((format!("Update to {latest}"), ButtonKind::Primary)),
            ),
            Offer::Reinstall => {
                (format!("{name} already runs {have}."), Some((format!("Reinstall {latest}"), ButtonKind::Small)))
            }
            Offer::Older => (format!("{name} runs {have}. To go back to {latest}, use USB."), None),
            Offer::Local => (format!("{name} runs a local build ({have}). To install {latest}, use USB."), None),
        };
        let me = cx.entity().downgrade();
        Some(
            card(t)
                .flex_row()
                .items_center()
                .gap(px(16.))
                .child(match info {
                    Some(b) => board_art(b, 96., 84.).into_any_element(),
                    None => clawd(3.).into_any_element(),
                })
                .child(
                    div()
                        .flex()
                        .flex_col()
                        .flex_1()
                        // Let the column shrink below its text's one-line
                        // width, so the sentence wraps inside the card.
                        .min_w_0()
                        .gap(px(8.))
                        .child(div().font_family(FONT_DISPLAY).text_size(px(17.)).child("Update over Bluetooth"))
                        .child(para(t, text))
                        .when_some(action, |d, (label, kind)| {
                            d.child(div().flex().child(button(
                                t,
                                "bluetooth-update",
                                label,
                                kind,
                                true,
                                move |_, _, cx| {
                                    let _ = me.update(cx, |v, cx| v.update_over_bluetooth(cx));
                                },
                            )))
                        }),
                )
                .into_any_element(),
        )
    }

    fn identify_view(&mut self, t: &Theme, cx: &mut Context<Self>) -> gpui::Div {
        let chip_text = match (&self.info, &self.chip) {
            (Some(i), _) => format!("Running Clawdmeter {}", i.ver),
            (None, Some(c)) => format!(
                "{} · {}{}",
                device::pretty_chip(&c.chip),
                c.flash_mb.map(|m| format!("{m} MB")).unwrap_or_else(|| "? MB".into()),
                if c.features.iter().any(|f| f.to_ascii_lowercase().contains("psram")) { " · PSRAM" } else { "" }
            ),
            (None, None) => String::new(),
        };
        // Firmware that names its board needs a confirmation, not a choice.
        let heading = if self.info.is_some() && !self.probing {
            "Your board"
        } else if self.custom_ports.is_some() && !self.probing && self.candidates.is_empty() {
            "Custom board"
        } else {
            "Choose your board"
        };
        let mut d = div().flex().flex_col().gap(px(12.)).child(
            div()
                .flex()
                .items_center()
                .justify_between()
                .child(div().font_family(FONT_DISPLAY).text_size(px(20.)).child(heading))
                .when(self.probing || !chip_text.is_empty(), |d| {
                    let (text, tone) = if self.probing {
                        ("Identifying board…".to_string(), Tone::Accent)
                    } else {
                        (chip_text, Tone::Ok)
                    };
                    d.child(pill(t, text, tone))
                }),
        );
        if let Some(p) = self.source_problem(t, cx) {
            return d.child(p);
        }
        if self.probing {
            return d.child(para(t, "The board may restart while it's checked."));
        }
        let latest = self.source.as_ref().and_then(|s| s.as_ref().ok()).map(Source::version).unwrap_or_default();
        if self.error.is_some() && self.candidates.is_empty() {
            if self.custom_ports.is_none() && self.another_port {
                d = d.child(self.port_link(t, cx)).child(self.custom_link(t, cx, false));
            }
            return d.child(self.missing_profile(t, wiring::Missing::Connection(self.selected_controller), cx));
        }
        let up_to_date = self.up_to_date();
        let hint = match (&self.info, self.candidates.len()) {
            (Some(i), _) if diy::is_custom(&i.env) && self.pick.as_deref().is_some_and(diy::is_custom) => {
                if self.saved_profile().is_none() {
                    String::new()
                } else if up_to_date {
                    "Firmware is up to date. Reinstalling keeps the saved wiring.".into()
                } else {
                    "The update keeps the saved display and wiring.".into()
                }
            }
            (Some(_), _) if up_to_date => {
                format!("Firmware is up to date ({latest}).")
            }
            (Some(i), _) if self.pick.as_deref() == Some(i.env.as_str()) => String::new(),
            (Some(_), _) => "It gets the firmware you picked, not the one it runs now.".to_string(),
            (None, 1) => "One board matches this chip.".to_string(),
            (None, n) if n > 1 => format!("{n} boards match this chip."),
            _ => String::new(),
        };
        if let Some(name) = self.unlisted.as_ref().filter(|_| !self.candidates.is_empty()) {
            let text = format!("This release has no firmware for {name}. Update Clawdmeter if the board is new.");
            d = d.child(notice(t, Tone::Warn, text));
        }
        if !hint.is_empty() {
            d = d.child(para(t, hint));
        }
        let manifest = self.source.as_ref().and_then(|s| s.as_ref().ok()).map(|s| s.manifest().clone());
        // Four even columns fit both the page and the wizard; more wrap.
        let mut grid = div().grid().grid_cols(4).gap(px(10.));
        let (visible, unfolded, past_fold) = self.fold();
        for (i, env) in self.candidates.clone().into_iter().take(visible).enumerate() {
            let info = boards::board(&env);
            // Our short names read better side by side than the manifest's
            // full ones; unknown envs fall back to the manifest.
            let name: SharedString = info
                .map(|b| b.name.to_owned())
                .or_else(|| manifest.as_ref().and_then(|m| m.board(&env)).map(|b| b.display_name.clone()))
                .filter(|n| !n.is_empty())
                .unwrap_or_else(|| env.clone())
                .into();
            let summary = if diy::is_custom(&env) {
                self.saved_profile().map(wiring::panel_label).unwrap_or_else(|| "Needs setup".into())
            } else {
                info.map(|b| b.summary).unwrap_or("").to_owned()
            };
            let on = self.pick.as_deref() == Some(env.as_str());
            let me = cx.entity().downgrade();
            let e2 = env.clone();
            grid = grid.child(
                div()
                    .id(SharedString::from(format!("board-{i}")))
                    .debug_selector(|| format!("board-{i}"))
                    .flex()
                    .flex_col()
                    .items_center()
                    .gap(px(4.))
                    .min_w_0()
                    .pt(px(8.))
                    .px(px(10.))
                    .pb(px(12.))
                    .rounded(px(R_M))
                    .border_1()
                    .border_color(if on { t.accent } else { t.line })
                    .when(on, |d| d.bg(t.panel))
                    .cursor_pointer()
                    .hover(|s| s.bg(t.panel))
                    .on_click(move |_, _, cx| {
                        let env = e2.clone();
                        let _ = me.update(cx, |v, cx| {
                            v.pick = Some(env);
                            cx.notify();
                        });
                    })
                    .child(match info {
                        Some(b) => board_art(b, 120., 110.).into_any_element(),
                        None => div().h(px(110.)).flex().items_center().child(clawd(2.)).into_any_element(),
                    })
                    .child(div().text_size(px(13.5)).text_center().child(name))
                    .child(div().text_size(px(11.5)).text_color(t.mute).text_center().child(summary)),
            );
        }
        d = d.child(grid);
        // The rest of the boards with this chip, folded: a board that reports
        // the wrong env can still get the right firmware.
        let more = self.candidates.len().saturating_sub(self.shown);
        if more > 0 && !(unfolded && past_fold) {
            let label = if unfolded {
                "Show fewer boards".to_string()
            } else if more == 1 {
                "Not this board? Show 1 more for this chip".to_string()
            } else {
                format!("Not this board? Show {more} more for this chip")
            };
            d = d.child(
                div()
                    .id("show-all")
                    .debug_selector(|| "show-all".into())
                    .text_size(px(13.))
                    .text_color(t.accent)
                    .cursor_pointer()
                    .hover(|s| s.text_color(t.focus))
                    .on_click(cx.listener(|v, _, _, cx| {
                        v.show_all = !v.show_all;
                        cx.notify();
                    }))
                    .child(label),
            );
        }
        let (me1, me2) = (cx.entity().downgrade(), cx.entity().downgrade());
        let requires_wiring = self.pick.as_deref().is_some_and(diy::is_custom) && self.saved_profile().is_none();
        if self.can_wire() {
            if requires_wiring {
                d = d.child(notice(t, Tone::Warn, "Couldn't read this board's wiring. Check the display and pins."));
            } else {
                d = d.child(self.custom_link(t, cx, true));
            }
        }
        // When another device keeps auto-connecting, the list of boards must
        // still offer a route to the adapter chooser.
        if self.custom_ports.is_none() && self.another_port {
            d = d.child(self.port_link(t, cx));
            if self.can_wire() || unfolded || more == 0 {
                d = d.child(self.custom_link(t, cx, false));
            }
        }
        // In setup, an up-to-date board moves straight on; flashing it again
        // stays possible.
        let skip = up_to_date && self.mode == FlashMode::Setup;
        let mut actions = div().flex().items_center().gap(px(8.));
        if requires_wiring {
            actions = actions.child(button(
                t,
                "configure",
                "Set up display",
                ButtonKind::Primary,
                self.can_wire(),
                cx.listener(|v, _, _, cx| {
                    v.edit_wiring(cx);
                }),
            ));
        } else if skip {
            actions = actions
                .child(button(t, "flash-anyway", "Reinstall firmware", ButtonKind::Small, true, move |_, _, cx| {
                    let _ = me2.update(cx, |v, cx| v.start_download(cx));
                }))
                .child(button(
                    t,
                    "continue",
                    "Continue",
                    ButtonKind::Primary,
                    true,
                    cx.listener(|_, _, _, cx| cx.emit(FlashEvent::UpToDate)),
                ));
        } else {
            let label = if up_to_date { "Reinstall firmware" } else { "Continue" };
            actions = actions.child(button(
                t,
                "continue",
                label,
                ButtonKind::Primary,
                self.pick.is_some(),
                move |_, _, cx| {
                    let _ = me2.update(cx, |v, cx| v.start_download(cx));
                },
            ));
        }
        // In setup the wizard's footer has Back.
        let setup = self.mode == FlashMode::Setup;
        d.child(
            div()
                .flex()
                .items_center()
                .justify_between()
                .pt(px(4.))
                .child(div().when(!setup, |d| {
                    d.child(button(t, "back0", "Back", ButtonKind::Small, true, move |_, _, cx| {
                        let _ = me1.update(cx, |v, cx| {
                            v.back();
                            cx.notify();
                        });
                    }))
                }))
                .child(actions),
        )
    }

    fn firmware_view(&mut self, t: &Theme, cx: &mut Context<Self>) -> gpui::Div {
        let board = self.board_image();
        let env = self.picked().unwrap_or_default().to_owned();
        let info = boards::board(&env);
        let source = self.source.as_ref().and_then(|s| s.as_ref().ok()).cloned();
        let ver = source.as_ref().map(Source::version).unwrap_or_default();
        let home = self.paths.home.clone();
        // Where it comes from and how that's going sit on separate rows: a
        // local folder path is long, and the state must never be the part
        // that gets cut off.
        let from: SharedString = source.as_ref().map_or_else(|| "–".to_owned(), |s| s.label(&home)).into();
        let state: SharedString = match (&self.image, &source) {
            (None, Some(_)) => format!("Downloading… {:.0}%", self.download * 100.).into(),
            (Some(Ok(_)), Some(_)) => "Checksum verified".into(),
            (Some(Err(_)), Some(_)) => "Failed".into(),
            _ => "–".into(),
        };
        let title = match &self.image {
            None => "Downloading firmware",
            Some(Ok(_)) => "Ready to install",
            Some(Err(_)) => "Couldn't download firmware",
        };
        let mut d = div()
            .flex()
            .flex_col()
            .gap(px(14.))
            .child(div().font_family(FONT_DISPLAY).text_size(px(20.)).child(title))
            .child(
                card(t)
                    .flex_row()
                    .items_center()
                    .gap(px(18.))
                    .child(match info {
                        Some(b) if diy::is_custom(b.env) => {
                            img("boards/wroom.svg").w(px(132.)).h(px(110.)).flex_shrink_0().into_any_element()
                        }
                        Some(b) => board_art(b, 132., 110.).into_any_element(),
                        None => clawd(4.).into_any_element(),
                    })
                    .child(kv(
                        t,
                        vec![
                            ("Board", info.map(|b| b.name.to_owned()).unwrap_or(env.clone()).into()),
                            ("Firmware", ver.clone().into()),
                            ("Verification", state),
                        ],
                    )),
            );
        if let Some(profile) = self.profile() {
            d = d.child(wiring::summary(t, profile));
        }
        // Where the image comes from and goes to: for diagnosis, not the
        // decision.
        let open = self.details;
        let text = t.text;
        d = d.child(
            div()
                .id("details")
                .group("details")
                .debug_selector(|| "details".into())
                .flex()
                .items_center()
                .gap(px(6.))
                .text_size(px(13.))
                .text_color(t.dim)
                .cursor_pointer()
                .hover(|s| s.text_color(t.text))
                .on_click(cx.listener(|v, _, _, cx| {
                    v.details = !v.details;
                    cx.notify();
                }))
                .child(
                    icon(if open { "chevron-down" } else { "chevron-right" }, 16., t.dim)
                        .group_hover("details", move |s| s.text_color(text)),
                )
                .child("Details"),
        );
        if open {
            d = d.child(div().pl(px(22.)).child(kv(
                t,
                vec![
                    ("File", board.as_ref().map(|b| b.app.file.clone()).unwrap_or_default().into()),
                    ("Source", from),
                    match self.via {
                        Via::Usb => ("USB", self.port.clone().unwrap_or_default().into()),
                        Via::Bluetooth => ("Connection", "Bluetooth".into()),
                    },
                ],
            )));
        }
        if let Some(Err(e)) = &self.image {
            d = d.child(notice(t, Tone::Bad, e.clone()));
        }
        let ready = matches!(self.image, Some(Ok(_)));
        let (me1, me2) = (cx.entity().downgrade(), cx.entity().downgrade());
        let setup = self.mode == FlashMode::Setup;
        d.child(
            div()
                .flex()
                .items_center()
                .justify_between()
                .child(div().when(!setup, |d| {
                    d.child(button(t, "back1", "Back", ButtonKind::Small, true, move |_, _, cx| {
                        let _ = me1.update(cx, |v, cx| {
                            v.back();
                            cx.notify();
                        });
                    }))
                }))
                .child(button(t, "flash", format!("Install {ver}"), ButtonKind::Primary, ready, move |_, _, cx| {
                    let _ = me2.update(cx, |v, cx| v.install(cx));
                })),
        )
    }

    fn flash_view(&mut self, t: &Theme, cx: &mut Context<Self>) -> gpui::Div {
        let confirming = self.via == Via::Bluetooth && self.bt_state.as_deref() == Some("confirming");
        let title = if self.error.is_some() {
            "Firmware installation failed"
        } else if confirming {
            "Allow the update on the board"
        } else if self.flashing {
            "Writing firmware"
        } else {
            "Firmware installed"
        };
        let mut log = div()
            .id("log")
            .flex()
            .flex_col()
            .h(px(150.))
            .overflow_y_scroll()
            .p(px(12.))
            .rounded(px(R_S))
            .bg(t.bg)
            .border_1()
            .border_color(t.line)
            .font_family(FONT_MONO)
            .text_size(px(12.))
            .text_color(t.dim);
        for l in &self.log {
            log = log.child(l.clone());
        }
        let mut d = div()
            .flex()
            .flex_col()
            .gap(px(12.))
            .child(
                div()
                    .flex()
                    .justify_between()
                    .child(div().font_family(FONT_DISPLAY).text_size(px(20.)).child(title))
                    .child(div().font_family(FONT_MONO).child(format!("{:.0}%", self.progress * 100.))),
            )
            .child(bar(t, self.progress, if self.step == Step::Done { t.ok } else { t.accent }))
            .child(log)
            .child(caption(
                t,
                match self.via {
                    Via::Usb => "Keep the USB cable connected until installation finishes.",
                    // As short as the USB line: a caption that wraps here
                    // leaves the progress bar above it unpainted (GPUI 0.2
                    // resolves the bar's relative width against the column's
                    // text-measuring pass).
                    Via::Bluetooth => "Keep the board on and nearby until installation finishes.",
                },
            ));
        if confirming && self.flashing {
            d = d.child(notice(t, Tone::Accent, "Tap the board's screen, or press one of its buttons twice."));
        }
        // Cancel stops the transfer; once the board has the whole image and
        // checks it, there's nothing left to stop.
        let checking = matches!(self.bt_state.as_deref(), Some("verifying" | "restarting"));
        if self.via == Via::Bluetooth && self.flashing && !checking {
            let paths = self.paths.clone();
            d = d.child(div().flex().child(button(t, "cancel", "Cancel", ButtonKind::Small, true, move |_, _, _| {
                if let Err(e) = ipc::send_command(&paths, &AppCommand::CancelFirmwareUpdate) {
                    log::warn!("cancel-firmware-update: {e}");
                }
            })));
        }
        // Why it stopped (the page's own notice skips this step).
        if let (Some(e), false) = (&self.error, self.flashing) {
            d = d.child(notice(t, Tone::Bad, e.clone()));
        }
        if self.error.is_some() && !self.flashing {
            // A run picked up from the tray has no image here to send again.
            let can_retry = self.via == Via::Usb || self.image_ready();
            let (me1, me2) = (cx.entity().downgrade(), cx.entity().downgrade());
            d = d.child(
                div()
                    .flex()
                    .items_center()
                    .justify_between()
                    .child(button(t, "start-over", "Start over", ButtonKind::Small, true, move |_, _, cx| {
                        let _ = me1.update(cx, |v, cx| {
                            v.restart();
                            cx.notify();
                        });
                    }))
                    .when(can_retry, |d| {
                        d.child(button(t, "retry", "Retry", ButtonKind::Primary, true, move |_, _, cx| {
                            let _ = me2.update(cx, |v, cx| v.install(cx));
                        }))
                    }),
            );
        }
        d
    }

    fn done_view(&mut self, t: &Theme, cx: &mut Context<Self>) -> gpui::Div {
        let me = cx.entity().downgrade();
        div()
            .flex()
            .flex_col()
            .items_center()
            .gap(px(12.))
            .pt(px(12.))
            .child(clawd(4.))
            .child(div().font_family(FONT_DISPLAY).text_size(px(22.)).child(if self.bt_reinstall {
                "Firmware reinstalled"
            } else {
                "Firmware installed"
            }))
            .when(self.picked().is_some_and(diy::is_custom), |d| {
                d.child(
                    div()
                        .max_w(px(440.))
                        .text_center()
                        .child(para(t, "Screen blank? Reconnect USB and check the wiring in Flash.")),
                )
            })
            .child(div().max_w(px(440.)).text_center().child(para(
                t,
                if self.connected {
                    "Bluetooth connected."
                } else {
                    "Not paired yet? Choose Clawdmeter in your Bluetooth settings."
                },
            )))
            .when(!self.connected, |d| d.child(pill(t, "Waiting for Bluetooth connection", Tone::Accent)))
            .child(
                div()
                    .flex()
                    .gap(px(8.))
                    .child(button(t, "again", "Flash another board", ButtonKind::Small, true, move |_, _, cx| {
                        let _ = me.update(cx, |v, cx| {
                            v.restart();
                            cx.notify();
                        });
                    }))
                    .child(button(
                        t,
                        "settings",
                        "Device settings",
                        ButtonKind::Small,
                        true,
                        cx.listener(|_, _, _, cx| cx.emit(Navigate(Page::Device))),
                    )),
            )
    }
}

impl Render for FlasherView {
    fn render(&mut self, window: &mut Window, cx: &mut Context<Self>) -> impl IntoElement {
        let t = Theme::for_appearance(window.appearance());
        let setup = self.mode == FlashMode::Setup;
        let view = match self.step {
            Step::Connect | Step::Identify if self.choosing_controller => self.controller_view(&t, cx),
            Step::Connect if self.custom_ports.is_some() => self.ports_view(&t, cx),
            Step::Connect => self.connect_view(&t, cx),
            Step::Identify if self.wiring.is_some() => self.wiring_view(&t, window, cx),
            Step::Identify => self.identify_view(&t, cx),
            Step::Firmware => self.firmware_view(&t, cx),
            Step::Flash => self.flash_view(&t, cx),
            // The wizard moves on to pairing by itself.
            Step::Done if setup => self.flash_view(&t, cx),
            Step::Done => self.done_view(&t, cx),
        };
        let mut body = div()
            .flex()
            .flex_col()
            .gap(px(18.))
            .when(!setup, |d| d.child(super::widgets::heading(&t, "Flash")).child(self.steps(&t)))
            .child(view);
        if let (Some(e), false) = (&self.error, self.step == Step::Flash) {
            let me = cx.entity().downgrade();
            body = body.child(notice(&t, Tone::Bad, e.clone()).child(div().flex().pl(px(18.)).child(button(
                &t,
                "err-retry",
                if self.custom_ports.is_some() { "Choose USB port" } else { "Start over" },
                ButtonKind::Small,
                true,
                move |_, _, cx| {
                    let _ = me.update(cx, |v, cx| {
                        v.back();
                        cx.notify();
                    });
                },
            ))));
        }
        body
    }
}

/// What the Bluetooth card offers for the latest release against the version
/// the board runs.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum Offer {
    /// The release is newer.
    Update,
    /// The board runs the release already (or the two can't be ordered).
    Reinstall,
    /// The board runs something newer than the release (an rc, a newer
    /// build): no Bluetooth install offered.
    Older,
    /// The board's version isn't a release (`dev`, a local build): nothing
    /// to compare with, as for the update nudge, so no Bluetooth install.
    Local,
}

fn release_offer(latest: &str, have: &str) -> Offer {
    use clawdmeter_flash::manifest::is_newer;
    if !have.trim_start_matches(['v', 'V']).starts_with(|c: char| c.is_ascii_digit()) {
        Offer::Local
    } else if is_newer(latest, have) {
        Offer::Update
    } else if is_newer(have, latest) {
        Offer::Older
    } else {
        Offer::Reinstall
    }
}

/// What to offer when the firmware named `env`: that board, then the boards
/// built from the same firmware folder (`boards::firmware_folder`: the
/// portrait/landscape and LCD-2.1/2.8C mix-ups), then every other image for
/// the same chip and flash size. Returns the list and how many come before the
/// "Show more" fold (the board and its siblings).
fn firmware_candidates(manifest: &Manifest, env: &str) -> (Vec<String>, usize) {
    let family = boards::firmware_folder(env);
    let mut out = vec![env.to_owned()];
    out.extend(
        manifest
            .boards
            .iter()
            .filter(|b| b.env != env && boards::firmware_folder(&b.env) == family)
            .map(|b| b.env.clone()),
    );
    let shown = out.len();
    if let Some(me) = manifest.board(env) {
        for b in manifest.candidates(&me.chip, me.flash_mb()) {
            if !out.contains(&b.env) {
                out.push(b.env.clone());
            }
        }
    }
    (out, shown)
}

#[cfg(test)]
pub(crate) mod tests {
    use std::sync::atomic::{AtomicBool, Ordering};
    use std::sync::Mutex;

    use gpui::{Modifiers, TestAppContext, VisualTestContext};

    use super::*;

    /// A board on a fake port: an ESP32-S3 with 16 MB that doesn't run
    /// Clawdmeter yet. Records what gets flashed.
    #[derive(Default)]
    pub(crate) struct FakeBoard {
        flashed: Mutex<Option<(String, usize, String)>>,
        /// What `info` answers; `None` is a board without Clawdmeter.
        reports: Mutex<Option<FirmwareInfo>>,
        bridge: bool,
        controller: Option<diy::Controller>,
        flash_mb: Option<u32>,
        probes: Mutex<usize>,
        profile: Mutex<Option<Profile>>,
        unplugged: AtomicBool,
    }

    impl FlashHardware for FakeBoard {
        fn ports(&self) -> Vec<String> {
            if self.bridge || self.unplugged.load(Ordering::Relaxed) {
                Vec::new()
            } else {
                vec!["/dev/fake0".into()]
            }
        }
        fn custom_ports(&self) -> Vec<String> {
            vec!["/dev/ttyUSB0".into()]
        }
        fn probe_info(&self, _port: &str) -> Option<FirmwareInfo> {
            *self.probes.lock().unwrap() += 1;
            self.reports.lock().unwrap().clone()
        }
        fn probe_chip(&self, _port: &str) -> Result<ChipInfo, DeviceError> {
            if self.controller.is_some()
                || self.bridge
                || self.reports.lock().unwrap().as_ref().is_some_and(|info| diy::is_custom(&info.env))
            {
                return Ok(ChipInfo {
                    chip: self.controller.unwrap_or(diy::Controller::Esp32).chip().into(),
                    flash_mb: self.flash_mb.or(Some(4)),
                    mac: Some("aa".into()),
                    features: vec![],
                });
            }
            Ok(ChipInfo { chip: "esp32s3".into(), flash_mb: Some(16), mac: None, features: vec![] })
        }
        fn flash(
            &self,
            port: &str,
            image: &Firmware,
            board: &BoardImage,
            profile: Option<Profile>,
            expected_mac: Option<&str>,
            progress: &mut dyn FnMut(FlashProgress),
        ) -> Result<(), DeviceError> {
            progress(FlashProgress::Start { total: image.app().len() });
            progress(FlashProgress::Write { done: image.app().len() / 2 });
            progress(FlashProgress::Write { done: image.app().len() });
            progress(FlashProgress::Verify);
            progress(FlashProgress::Done);
            assert_eq!(diy::is_custom(&board.env), profile.is_some());
            if profile.is_some() {
                assert_eq!(expected_mac, Some("aa"));
            }
            *self.profile.lock().unwrap() = profile;
            *self.flashed.lock().unwrap() = Some((port.into(), image.app().len(), board.env.clone()));
            Ok(())
        }
    }

    mod support {
        include!(concat!(env!("CARGO_MANIFEST_DIR"), "/examples/support/mod.rs"));
    }

    fn release_dir(tag: &str) -> (std::path::PathBuf, Paths) {
        release_with(tag, &[])
    }

    fn release_with(tag: &str, extra: &[&'static str]) -> (std::path::PathBuf, Paths) {
        let root = std::env::temp_dir().join(format!("cm-flasher-{tag}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&root);
        let path = support::catalog(
            &root.join("release"),
            &[
                &[
                    "waveshare_amoled_216",
                    "waveshare_amoled_18",
                    "diy_esp32s3",
                    "diy_esp32c6",
                    "diy_esp32",
                    "waveshare_amoled_216_c6",
                ],
                extra,
            ]
            .concat(),
        );
        (path, Paths::under(&root))
    }

    fn click(cx: &mut VisualTestContext, selector: &'static str) {
        cx.run_until_parked();
        let b = cx.debug_bounds(selector).unwrap_or_else(|| panic!("{selector} isn't on screen"));
        cx.simulate_click(b.center(), Modifiers::none());
        cx.run_until_parked();
    }

    #[test]
    fn local_release_cannot_bypass_the_version_check() {
        let (path, _) = release_dir("incompatible");
        std::fs::write(&path, r#"{"version":"v3.0.0","boards":[]}"#).unwrap();
        assert!(matches!(load_local(&path, "2.9.0"), Err((msg, false)) if msg.contains("Update Clawdmeter first")));
        std::fs::write(&path, r#"{"version":"2.bad.0","boards":[]}"#).unwrap();
        assert!(load_local(&path, "2.9.0").is_err());
    }

    #[test]
    fn local_catalog_checks_each_asset_and_rejects_a_rehashed_wrong_preset() {
        let (path, paths) = release_dir("integrity");
        let mut catalog = load_local(&path, "3.0.0").unwrap().manifest().clone();
        let dir = path.parent().unwrap();
        let load = |m: &Manifest| Firmware::local(m, m.board("waveshare_amoled_18").unwrap(), dir, Via::Usb);
        let b = catalog.board("waveshare_amoled_18").unwrap();
        let [boot, profile] = b.usb.as_ref().unwrap();
        for asset in [&b.app, boot, profile] {
            let path = dir.join(&asset.file);
            let bytes = std::fs::read(&path).unwrap();
            let mut bad = bytes.clone();
            bad[0] ^= 1;
            std::fs::write(&path, bad).unwrap();
            assert!(matches!(load(&catalog), Err(release::ReleaseError::HashMismatch { .. })));
            std::fs::write(&path, bytes).unwrap();
        }
        let mut wrong_size = catalog.clone();
        let mut boot_bytes = std::fs::read(dir.join(&boot.file)).unwrap();
        let original = boot_bytes.clone();
        boot_bytes[3] = 0x30;
        let target = wrong_size.boards.iter_mut().find(|b| b.env == "waveshare_amoled_18").unwrap();
        target.usb.as_mut().unwrap()[0].sha256 = release::sha256_hex(&boot_bytes);
        std::fs::write(dir.join(&boot.file), boot_bytes).unwrap();
        assert!(matches!(load(&wrong_size), Err(release::ReleaseError::Manifest(_))));
        std::fs::write(dir.join(&boot.file), original).unwrap();
        let other = std::fs::read(dir.join("preset_waveshare_amoled_216-v3.0.0.bin")).unwrap();
        std::fs::write(dir.join(&profile.file), &other).unwrap();
        let b = catalog.boards.iter_mut().find(|b| b.env == "waveshare_amoled_18").unwrap();
        b.usb.as_mut().unwrap()[1].sha256 = release::sha256_hex(&other);
        assert!(matches!(load(&catalog), Err(release::ReleaseError::Manifest(_))));
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    #[gpui::test]
    fn walks_from_plug_in_to_done(cx: &mut TestAppContext) {
        let (manifest, paths) = release_dir("flow");
        let hw = Arc::new(FakeBoard::default());
        let hw2: Arc<dyn FlashHardware> = hw.clone();
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |_, cx| {
            let mut v = FlasherView::with_hardware(p, Some(manifest.clone()), hw2, cx);
            v.set_active(true, cx);
            v
        });

        // Connect → Identify: the tick notices the port and probes the chip.
        cx.executor().advance_clock(REFRESH * 3);
        cx.run_until_parked();
        view.read_with(cx, |v, _| {
            assert!(v.step == Step::Identify);
            assert_eq!(v.port.as_deref(), Some("/dev/fake0"));
            // 16 MB S3: the exact match first, the 8 MB 2.16 image still offered.
            assert_eq!(v.candidates, ["waveshare_amoled_18", "waveshare_amoled_216"]);
            assert!(v.pick.is_none());
        });

        // Continue stays disabled until a board is picked.
        click(cx, "continue");
        view.read_with(cx, |v, _| assert!(v.step == Step::Identify));
        click(cx, "board-0");
        click(cx, "continue");
        view.read_with(cx, |v, _| {
            assert!(v.step == Step::Firmware);
            assert!(
                matches!(v.image, Some(Ok(ref d)) if d.app().len() == 4096),
                "local image read and checksum-verified"
            );
        });

        click(cx, "flash");
        cx.run_until_parked();
        view.read_with(cx, |v, _| {
            assert!(v.step == Step::Done, "log: {:?}, error: {:?}", v.log, v.error);
            assert_eq!(v.progress, 1.);
        });
        assert_eq!(
            hw.flashed.lock().unwrap().clone(),
            Some(("/dev/fake0".to_string(), 4096, "waveshare_amoled_18".to_string()))
        );
        let rec = ipc::load_firmware_record(&paths).unwrap();
        assert_eq!((rec.env.as_str(), rec.ver.as_str()), ("waveshare_amoled_18", "3.0.0"));
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    #[gpui::test]
    fn bridges_wait_for_selection_and_only_flash_reviewed_wiring(cx: &mut TestAppContext) {
        let (manifest, paths) = release_dir("bridge");
        let hw = Arc::new(FakeBoard { bridge: true, ..Default::default() });
        let fake = hw.clone();
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |_, cx| {
            let mut v = FlasherView::with_hardware(p, Some(manifest), fake, cx);
            v.set_active(true, cx);
            v
        });
        cx.executor().advance_clock(REFRESH * 4);
        click(cx, "custom-setup");
        click(cx, "controller-esp32");
        cx.executor().advance_clock(REFRESH * 4);
        cx.run_until_parked();
        view.read_with(cx, |v, _| {
            assert_eq!(v.step(), Step::Connect);
            assert!(v.port.is_none());
        });
        assert_eq!(*hw.probes.lock().unwrap(), 0);

        click(cx, "port-0");
        assert_eq!(*hw.probes.lock().unwrap(), 1);
        view.read_with(cx, |v, _| {
            assert_eq!(v.step(), Step::Identify);
            assert_eq!(v.profile(), Some(Profile::default()));
            assert!(!v.candidates().iter().any(|env| diy::is_custom(env)));
        });
        click(cx, "screen");
        click(cx, "panel-3");
        click(cx, "mount-1");
        click(cx, "pin-0");
        click(cx, "gpio-23"); // occupied by MOSI
        view.read_with(cx, |v, _| assert_eq!(v.profile().unwrap().pins[0], 18));
        click(cx, "gpio-19");
        click(cx, "pin-5");
        click(cx, "unwired");
        let expected = Profile {
            panel: diy::Panel::Ili9341_240x320,
            controller: diy::Controller::Esp32,
            pins: [19, 23, 27, 26, 4, 255, 255],
            rotation: 1,
            inverted: false,
        };
        click(cx, "review");
        view.read_with(cx, |v, _| {
            assert_eq!(v.step(), Step::Firmware);
            assert!(v.image_ready());
            assert_eq!(v.profile(), Some(expected));
        });
        click(cx, "back1");
        view.read_with(cx, |v, _| assert_eq!(v.profile(), Some(expected)));
        click(cx, "review");
        assert!(hw.flashed.lock().unwrap().is_none());
        click(cx, "flash");
        view.read_with(cx, |v, _| assert_eq!(v.step(), Step::Done));
        assert_eq!(*hw.profile.lock().unwrap(), Some(expected));
        assert_eq!(*hw.flashed.lock().unwrap(), Some(("/dev/ttyUSB0".into(), 4096, diy::ENV.into())));
        click(cx, "again");
        view.read_with(cx, |v, _| assert!(v.wiring.is_none() && v.custom_ports.is_none()));
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    #[gpui::test]
    fn another_connected_board_does_not_block_the_custom_port_chooser(cx: &mut TestAppContext) {
        let (manifest, paths) = release_dir("other-port");
        let hw = Arc::new(FakeBoard::default());
        *hw.reports.lock().unwrap() = Some(FirmwareInfo {
            env: "waveshare_amoled_18".into(),
            ver: "1.8.0".into(),
            rev: String::new(),
            link: "ble".into(),
        });
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |_, cx| {
            let mut v = FlasherView::with_hardware(p, Some(manifest), hw, cx);
            v.set_active(true, cx);
            v
        });
        cx.executor().advance_clock(REFRESH * 3);
        cx.run_until_parked();
        view.read_with(cx, |v, _| {
            assert_eq!(v.step(), Step::Identify);
            assert_eq!(v.candidates(), ["waveshare_amoled_18", "waveshare_amoled_216"]);
            assert_eq!(v.fold(), (1, false, false));
        });
        assert!(cx.debug_bounds("other-custom-port").is_none());
        click(cx, "show-all");
        click(cx, "other-custom-port");
        click(cx, "controller-esp32");
        cx.executor().advance_clock(REFRESH * 4);
        view.read_with(cx, |v, _| {
            assert_eq!(v.step(), Step::Connect);
            assert!(v.custom_ports.is_some() && v.port.is_none());
        });
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    #[gpui::test]
    fn unsupported_hardware_prompts_are_opt_in_and_match_the_step(cx: &mut TestAppContext) {
        let (manifest, paths) = release_dir("profile-prompts");
        let hw = Arc::new(FakeBoard { bridge: true, ..Default::default() });
        let fake = hw.clone();
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |_, cx| {
            let mut v = FlasherView::with_hardware(p, Some(manifest), fake, cx);
            v.set_active(true, cx);
            v
        });
        cx.simulate_resize(gpui::size(px(440.), px(640.)));
        click(cx, "custom-setup");
        assert!(cx.debug_bounds("copy-profile-prompt").is_none());
        click(cx, "profile-help");
        assert!(cx.debug_bounds("copy-profile-prompt").unwrap().right() <= px(440.));
        click(cx, "copy-profile-prompt");
        let text = cx.read_from_clipboard().unwrap().text().unwrap();
        assert!(text.contains("controller profile") && text.contains("catalog.def"));
        click(cx, "controller-esp32");
        click(cx, "profile-help");
        click(cx, "copy-profile-prompt");
        assert!(cx.read_from_clipboard().unwrap().text().unwrap().contains("USB detection"));
        assert_eq!(*hw.probes.lock().unwrap(), 0);
        click(cx, "port-0");
        view.read_with(cx, |v, _| assert!(v.profile_help == wiring::Help::Closed));
        click(cx, "profile-help");
        assert!(cx.debug_bounds("copy-profile-prompt").unwrap().right() <= px(440.));
        click(cx, "copy-profile-prompt");
        let text = cx.read_from_clipboard().unwrap().text().unwrap();
        assert!(text.contains("screen profile for my ESP32") && !text.contains("ttyUSB"));
        assert!(hw.flashed.lock().unwrap().is_none());
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    #[gpui::test]
    fn an_unconfigured_board_in_update_can_go_back_to_port_selection(cx: &mut TestAppContext) {
        let (manifest, paths) = release_dir("update-blank");
        let hw = Arc::new(FakeBoard { bridge: true, ..Default::default() });
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |_, cx| {
            let mut v = FlasherView::with_hardware(p, Some(manifest), hw, cx);
            v.set_active(true, cx);
            v
        });
        click(cx, "custom-setup");
        click(cx, "existing-board");
        click(cx, "port-0");
        view.read_with(cx, |v, _| assert!(v.choosing_controller));
        click(cx, "custom-back");
        view.read_with(cx, |v, _| {
            assert!(v.step == Step::Connect && !v.choosing_controller && v.custom_ports.is_some())
        });
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    #[gpui::test]
    fn a_blank_stock_board_behind_a_bridge_is_offered_by_model(cx: &mut TestAppContext) {
        let (manifest, paths) = release_with("blank-stock", &["esp32_2432s028r", "esp32_2432s024c"]);
        let hw = Arc::new(FakeBoard { bridge: true, ..Default::default() });
        let fake = hw.clone();
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |_, cx| {
            let mut v = FlasherView::with_hardware(p, Some(manifest), fake, cx);
            v.set_active(true, cx);
            v
        });
        click(cx, "choose-port");
        click(cx, "custom-back");
        view.read_with(cx, |v, _| assert!(v.custom_ports.is_none() && !v.choosing_controller));
        click(cx, "choose-port");
        click(cx, "port-0");
        // Looking at the wiring editor and coming back keeps the list.
        click(cx, "custom-setup");
        click(cx, "controller-esp32");
        view.read_with(cx, |v, _| assert!(v.wiring.is_some() && v.selected_controller.is_none()));
        click(cx, "custom-back");
        view.read_with(cx, |v, _| {
            assert!(v.wiring.is_none() && !v.choosing_controller && v.picked().is_none());
            assert!(v.selected_controller.is_none());
            assert_eq!(v.candidates.len(), 2);
            assert!(v.candidates.iter().all(|env| !diy::is_custom(env)));
        });
        click(cx, "board-1");
        let picked = view.read_with(cx, |v, _| v.picked().unwrap().to_owned());
        click(cx, "continue");
        click(cx, "flash");
        view.read_with(cx, |v, _| assert_eq!(v.step(), Step::Done));
        let flashed = hw.flashed.lock().unwrap().clone().unwrap();
        assert_eq!((flashed.0.as_str(), flashed.2.as_str()), ("/dev/ttyUSB0", picked.as_str()));
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    #[gpui::test]
    fn a_build_with_its_own_board_name_gets_the_boards_for_its_chip(cx: &mut TestAppContext) {
        let (manifest, paths) = release_dir("own-name");
        let hw = Arc::new(FakeBoard::default());
        *hw.reports.lock().unwrap() =
            Some(FirmwareInfo { env: "my_board".into(), ver: "2.9.1".into(), rev: "".into(), link: "usb".into() });
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |_, cx| {
            let mut v = FlasherView::with_hardware(p, Some(manifest), hw, cx);
            v.set_active(true, cx);
            v
        });
        cx.executor().advance_clock(REFRESH * 3);
        cx.run_until_parked();
        view.read_with(cx, |v, _| {
            assert!(v.error.is_none() && v.info.is_none() && v.picked().is_none());
            assert_eq!(v.unlisted.as_deref(), Some("my_board"));
            assert_eq!(v.candidates, ["waveshare_amoled_18", "waveshare_amoled_216"]);
        });
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    #[gpui::test]
    fn controller_choice_cannot_override_a_different_chip(cx: &mut TestAppContext) {
        let (manifest, paths) = release_dir("wrong-base");
        let hw = Arc::new(FakeBoard { bridge: true, ..Default::default() });
        let fake = hw.clone();
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |_, cx| {
            let mut v = FlasherView::with_hardware(p, Some(manifest), fake, cx);
            v.set_active(true, cx);
            v
        });
        click(cx, "custom-setup");
        click(cx, "controller-esp32c6");
        assert_eq!(*hw.probes.lock().unwrap(), 0);
        click(cx, "port-0");
        view.read_with(cx, |v, _| {
            assert!(v.error.as_deref().unwrap().contains("ESP32-C6"));
            assert!(v.wiring.is_none() && v.picked().is_none());
        });
        click(cx, "err-retry");
        click(cx, "custom-back");
        click(cx, "controller-esp32");
        click(cx, "port-0");
        view.read_with(cx, |v, _| assert_eq!(v.controller(), Some(diy::Controller::Esp32)));
        assert!(hw.flashed.lock().unwrap().is_none());
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    #[gpui::test]
    fn cancelling_edits_keeps_the_controller_for_port_retry(cx: &mut TestAppContext) {
        let (manifest, paths) = release_dir("controller-retry");
        let hw = Arc::new(FakeBoard { bridge: true, ..Default::default() });
        *hw.reports.lock().unwrap() = Some(FirmwareInfo {
            env: diy::ENV.into(),
            ver: "dev".into(),
            rev: Profile::default().encode(),
            link: "ble".into(),
        });
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |_, cx| {
            let mut v = FlasherView::with_hardware(p, Some(manifest), hw, cx);
            v.set_active(true, cx);
            v
        });
        click(cx, "custom-setup");
        click(cx, "controller-esp32");
        click(cx, "port-0");
        click(cx, "custom-setup");
        click(cx, "custom-back");
        view.update(cx, |v, _| {
            assert!(v.wiring.is_none() && v.back());
            assert!(v.step == Step::Connect && v.custom_ports.is_some());
            assert_eq!(v.selected_controller, Some(diy::Controller::Esp32));
        });
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    #[gpui::test]
    fn a_failed_automatic_probe_still_offers_other_adapters(cx: &mut TestAppContext) {
        let (manifest, paths) = release_dir("failed-auto");
        let hw = Arc::new(FakeBoard { controller: Some(diy::Controller::S3), ..Default::default() });
        *hw.reports.lock().unwrap() =
            Some(FirmwareInfo { env: diy::ENV.into(), ver: "dev".into(), rev: String::new(), link: "setup".into() });
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |_, cx| {
            let mut v = FlasherView::with_hardware(p, Some(manifest), hw, cx);
            v.set_active(true, cx);
            v
        });
        cx.executor().advance_clock(REFRESH * 4);
        cx.run_until_parked();
        view.read_with(cx, |v, _| assert!(v.error.is_some()));
        click(cx, "other-custom-port");
        click(cx, "controller-esp32");
        view.read_with(cx, |v, _| assert!(v.step == Step::Connect && v.custom_ports.is_some()));
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    #[gpui::test]
    fn native_usb_selects_the_controller_and_writes_only_the_chosen_screen(cx: &mut TestAppContext) {
        let (manifest, paths) = release_dir("native-setup");
        let hw = Arc::new(FakeBoard { controller: Some(diy::Controller::S3), ..Default::default() });
        let fake = hw.clone();
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |_, cx| {
            let mut v = FlasherView::with_hardware(p, Some(manifest), fake, cx);
            v.set_active(true, cx);
            v
        });
        cx.executor().advance_clock(REFRESH * 3);
        cx.run_until_parked();
        view.read_with(cx, |v, _| {
            assert!(v.picked().is_none() && v.wiring.is_none());
            assert!(!v.candidates().iter().any(|env| diy::is_custom(env)));
        });
        assert!(cx.debug_bounds("other-custom-port").is_some());
        click(cx, "custom-setup");
        click(cx, "controller-esp32s3");
        click(cx, "screen");
        cx.simulate_keystrokes("end enter");
        cx.run_until_parked();
        view.read_with(cx, |v, _| assert_eq!(v.profile().unwrap().panel, diy::Panel::Sh8601_466x466));
        click(cx, "screen");
        click(cx, "panel-9");
        view.read_with(cx, |v, _| assert!(v.profile().unwrap().panel.qspi()));
        assert!(cx.debug_bounds("pin-6").is_some());
        click(cx, "review");
        click(cx, "flash");
        view.read_with(cx, |v, _| assert_eq!(v.step(), Step::Done));
        assert_eq!(
            *hw.profile.lock().unwrap(),
            Some(Profile::new(diy::Controller::S3).with_panel(diy::Panel::Co5300_466x466))
        );
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    #[gpui::test]
    fn native_usb_update_restores_the_board_profile_without_sibling_images(cx: &mut TestAppContext) {
        let (manifest, paths) = release_dir("native-update");
        let hw = Arc::new(FakeBoard { controller: Some(diy::Controller::C6), ..Default::default() });
        let saved = Profile::new(diy::Controller::C6).with_panel(diy::Panel::Co5300_466x466);
        *hw.reports.lock().unwrap() = Some(FirmwareInfo {
            env: saved.controller.env().into(),
            ver: "1.8.0".into(),
            rev: saved.encode(),
            link: "ble".into(),
        });
        let fake = hw.clone();
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |_, cx| {
            let mut v = FlasherView::with_hardware(p, Some(manifest), fake, cx);
            v.set_active(true, cx);
            v
        });
        cx.executor().advance_clock(REFRESH * 3);
        cx.run_until_parked();
        view.read_with(cx, |v, _| {
            assert_eq!(v.candidates(), ["diy_esp32c6"]);
            assert_eq!(v.profile(), Some(saved));
            assert!(v.wiring.is_none());
        });
        click(cx, "continue");
        click(cx, "flash");
        assert_eq!(*hw.profile.lock().unwrap(), Some(saved));
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    #[gpui::test]
    fn custom_firmware_can_return_to_stock_or_select_another_port(cx: &mut TestAppContext) {
        let (manifest, paths) = release_dir("native-recovery");
        let hw =
            Arc::new(FakeBoard { controller: Some(diy::Controller::S3), flash_mb: Some(16), ..Default::default() });
        *hw.reports.lock().unwrap() = Some(FirmwareInfo {
            env: "diy_esp32s3".into(),
            ver: "1.8.0".into(),
            rev: String::new(),
            link: "setup".into(),
        });
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |_, cx| {
            let mut v = FlasherView::with_hardware(p, Some(manifest), hw, cx);
            v.set_active(true, cx);
            v
        });
        cx.executor().advance_clock(REFRESH * 3);
        cx.run_until_parked();
        view.read_with(cx, |v, _| {
            assert_eq!(v.candidates(), ["diy_esp32s3", "waveshare_amoled_18", "waveshare_amoled_216"]);
            assert_eq!(v.shown, 1);
        });
        click(cx, "other-custom-port");
        click(cx, "controller-esp32");
        view.read_with(cx, |v, _| assert!(v.custom_ports.is_some() && v.port.is_none()));
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    #[gpui::test]
    fn updating_over_a_usb_bridge_reads_the_wiring_without_opening_the_editor(cx: &mut TestAppContext) {
        let (manifest, paths) = release_dir("wired-update");
        let hw = Arc::new(FakeBoard { bridge: true, ..Default::default() });
        // A different PC can update the board with only its USB info reply.
        let revision = "spi1-000612170f020420ab";
        *hw.reports.lock().unwrap() =
            Some(FirmwareInfo { env: diy::ENV.into(), ver: "1.8.0".into(), rev: revision.into(), link: "ble".into() });
        let fake = hw.clone();
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |_, cx| {
            let mut v = FlasherView::with_hardware(p, Some(manifest), fake, cx);
            v.set_active(true, cx);
            v
        });
        click(cx, "custom-setup");
        click(cx, "existing-board");
        click(cx, "port-0");
        view.read_with(cx, |v, _| {
            assert_eq!(v.picked(), Some(diy::ENV));
            assert!(!v.up_to_date() && v.wiring.is_none());
            assert_eq!(v.profile().unwrap().encode(), revision);
        });
        click(cx, "continue");
        click(cx, "flash");
        view.read_with(cx, |v, _| assert_eq!(v.step(), Step::Done));
        assert_eq!(hw.profile.lock().unwrap().unwrap().encode(), revision);
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    #[gpui::test]
    fn reinstall_uses_the_profile_on_the_device_even_after_cancelled_edits(cx: &mut TestAppContext) {
        let (manifest, paths) = release_dir("preserve");
        let hw = Arc::new(FakeBoard::default());
        let saved = Profile { pins: [19, 21, 27, 26, 255, 255, 255], rotation: 3, ..Profile::default() };
        *hw.reports.lock().unwrap() =
            Some(FirmwareInfo { env: diy::ENV.into(), ver: "3.0.0".into(), rev: saved.encode(), link: "ble".into() });
        let fake = hw.clone();
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |_, cx| {
            let mut v = FlasherView::with_hardware(p, Some(manifest), fake, cx);
            v.set_active(true, cx);
            v
        });
        cx.executor().advance_clock(REFRESH * 3);
        cx.run_until_parked();
        view.read_with(cx, |v, _| {
            assert_eq!(v.picked(), Some(diy::ENV));
            assert_eq!(v.profile(), Some(saved));
            assert!(v.up_to_date() && v.wiring.is_none());
        });
        click(cx, "custom-setup");
        view.read_with(cx, |v, _| assert_eq!(v.profile(), Some(saved)));
        click(cx, "pin-0");
        click(cx, "gpio-18");
        view.read_with(cx, |v, _| assert_eq!(v.profile().unwrap().pins[0], 18));
        click(cx, "custom-back");
        click(cx, "continue");
        click(cx, "flash");
        assert_eq!(*hw.profile.lock().unwrap(), Some(saved));
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    #[gpui::test]
    fn setup_requires_review_if_the_board_has_no_valid_profile(cx: &mut TestAppContext) {
        let (manifest, paths) = release_dir("recover");
        let hw = Arc::new(FakeBoard::default());
        *hw.reports.lock().unwrap() =
            Some(FirmwareInfo { env: diy::ENV.into(), ver: "3.0.0".into(), rev: "missing".into(), link: "ble".into() });
        let fake = hw.clone();
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |_, cx| {
            let mut v = FlasherView::with_hardware(p, Some(manifest), fake, cx);
            v.set_mode(FlashMode::Setup, cx);
            v.set_active(true, cx);
            v
        });
        cx.executor().advance_clock(REFRESH * 3);
        cx.run_until_parked();
        view.update(cx, |v, cx| {
            v.start_download(cx);
            assert_eq!(v.step(), Step::Identify);
            assert!(v.profile().is_none());
        });
        click(cx, "configure");
        click(cx, "controller-esp32");
        click(cx, "pin-2");
        click(cx, "gpio-15");
        click(cx, "pin-3");
        click(cx, "gpio-2");
        click(cx, "mount-2");
        click(cx, "review");
        click(cx, "flash");
        assert_eq!(hw.profile.lock().unwrap().unwrap().encode(), "spi1-000612170f020420ab");
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    fn write_live(paths: &Paths, update: Option<ipc::UpdateSnapshot>) {
        let snap = StatusSnapshot {
            updated_at: clawdmeter_core::unix_now(),
            link: "connected".into(),
            device_name: Some("Clawdmeter".into()),
            device_key: Some("AA".into()),
            device_env: Some("waveshare_amoled_18".into()),
            device_ver: Some("v2.9.0".into()),
            device_ota: Some(true),
            device_ota_slot: Some(0x640000),
            firmware_update: update,
            ..Default::default()
        };
        ipc::write_status(paths, &snap).unwrap();
    }

    // A board that is on Bluetooth and then plugged in: Bluetooth is offered
    // only until USB takes over, and the install goes over USB.
    #[gpui::test]
    fn a_board_connected_both_ways_updates_over_usb(cx: &mut TestAppContext) {
        let (manifest, paths) = release_dir("both-ways");
        write_live(&paths, None);
        let hw = Arc::new(FakeBoard { unplugged: AtomicBool::new(true), ..Default::default() });
        *hw.reports.lock().unwrap() = Some(FirmwareInfo {
            env: "waveshare_amoled_18".into(),
            ver: "2.9.0".into(),
            rev: String::new(),
            link: String::new(),
        });
        let (p, fake) = (paths.clone(), hw.clone());
        let (view, cx) = cx.add_window_view(move |_, cx| {
            let mut v = FlasherView::with_hardware(p, Some(manifest), fake, cx);
            v.set_active(true, cx);
            v
        });
        cx.executor().advance_clock(REFRESH * 4);
        cx.run_until_parked();
        view.read_with(cx, |v, _| assert!(v.step == Step::Connect && v.bluetooth_board().is_some()));

        hw.unplugged.store(false, Ordering::Relaxed);
        cx.executor().advance_clock(REFRESH * 4);
        cx.run_until_parked();
        view.read_with(cx, |v, _| {
            assert!(v.bluetooth_board().is_some(), "still on Bluetooth too");
            assert!(v.step == Step::Identify, "the page with the Bluetooth offer is gone");
            assert_eq!(v.pick.as_deref(), Some("waveshare_amoled_18"));
        });
        click(cx, "continue");
        click(cx, "flash");
        cx.run_until_parked();
        view.read_with(cx, |v, _| assert!(v.step == Step::Done && v.via() == Via::Usb, "log: {:?}", v.log));
        assert_eq!(hw.flashed.lock().unwrap().as_ref().map(|f| f.0.as_str()), Some("/dev/fake0"));
        assert!(ipc::load_firmware_request(&paths).is_none(), "nothing sent over Bluetooth");
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    #[gpui::test]
    fn v3_desktop_updates_a_v2_9_board_over_bluetooth(cx: &mut TestAppContext) {
        let (manifest, paths) = release_dir("bluetooth");
        let rel = manifest.parent().unwrap();
        let app = std::fs::read(rel.join("shared_esp32s3-v3.0.0.bin")).unwrap();
        // Bluetooth must never need the USB-only files.
        for file in ["boot_esp32s3_16MB-v3.0.0.bin", "preset_waveshare_amoled_18-v3.0.0.bin"] {
            std::fs::remove_file(rel.join(file)).unwrap();
        }
        write_live(&paths, None);

        // No USB board on this fake: only the Bluetooth path can move on.
        struct NoUsb;
        impl FlashHardware for NoUsb {
            fn ports(&self) -> Vec<String> {
                Vec::new()
            }
            fn probe_info(&self, _: &str) -> Option<FirmwareInfo> {
                None
            }
            fn probe_chip(&self, _: &str) -> Result<ChipInfo, DeviceError> {
                Err(DeviceError::Disconnected)
            }
            fn flash(
                &self,
                _: &str,
                _: &Firmware,
                _: &BoardImage,
                _: Option<Profile>,
                _: Option<&str>,
                _: &mut dyn FnMut(FlashProgress),
            ) -> Result<(), DeviceError> {
                panic!("nothing goes over USB here")
            }
        }
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |_, cx| {
            let mut v = FlasherView::with_hardware(p, None, Arc::new(NoUsb), cx);
            v.source = Some(load_local(&manifest, "3.0.0"));
            v.requested = true;
            v.set_active(true, cx);
            v
        });
        cx.executor().advance_clock(REFRESH * 2);
        view.read_with(cx, |v, _| {
            let (_, installed, offer) = v.bluetooth_board().unwrap();
            assert_eq!(installed, "v2.9.0");
            assert_eq!(offer, Offer::Update);
        });
        click(cx, "bluetooth-update");
        view.read_with(cx, |v, _| {
            assert!(v.step == Step::Firmware);
            assert_eq!(v.via(), Via::Bluetooth);
            assert_eq!(v.pick.as_deref(), Some("waveshare_amoled_18"));
            assert!(
                v.image_ready(),
                "image read and checksum-verified: {:?}",
                v.image.as_ref().map(|r| r.as_ref().err())
            );
        });

        click(cx, "flash");
        let req = ipc::load_firmware_request(&paths).expect("request left for the tray");
        assert_eq!(std::fs::read(&req.image).unwrap(), app, "the app image, not the merged one");
        assert_eq!(req.sha256, release::sha256_hex(&app));
        assert_eq!(req.device_key, "AA");
        assert_eq!((req.env.as_str(), req.version.as_str()), ("waveshare_amoled_18", "v3.0.0"));
        assert_eq!(ipc::take_commands(&paths), vec![AppCommand::FirmwareUpdate]);
        view.read_with(cx, |v, _| assert!(v.step == Step::Flash && v.flashing()));

        // Another request's result doesn't count; this one's progress does.
        let snap = |id: u64, state: &str, done: u32| ipc::UpdateSnapshot {
            id,
            state: state.into(),
            version: "v3.0.0".into(),
            done,
            total: 100,
            error: None,
            reinstall: false,
        };
        write_live(&paths, Some(snap(req.id + 1, "done", 100)));
        cx.executor().advance_clock(REFRESH * 2);
        cx.run_until_parked();
        view.read_with(cx, |v, _| assert!(v.step == Step::Flash, "a stale result is ignored"));
        write_live(&paths, Some(snap(req.id, "confirming", 0)));
        cx.executor().advance_clock(REFRESH * 2);
        cx.run_until_parked();
        view.read_with(cx, |v, _| {
            assert_eq!(v.bt_state.as_deref(), Some("confirming"));
            assert!(v.log.iter().any(|l| l.contains("allowed on the board")), "log: {:?}", v.log);
        });
        write_live(&paths, Some(snap(req.id, "sending", 40)));
        cx.executor().advance_clock(REFRESH * 2);
        cx.run_until_parked();
        view.read_with(cx, |v, _| assert!((v.progress - 0.4).abs() < 1e-6, "progress {}", v.progress));
        write_live(&paths, Some(snap(req.id, "done", 100)));
        cx.executor().advance_clock(REFRESH * 2);
        cx.run_until_parked();
        view.read_with(cx, |v, _| {
            assert!(v.step == Step::Done, "log: {:?}, error: {:?}", v.log, v.error);
            assert!(!v.flashing());
        });
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    #[gpui::test]
    fn a_reopened_window_follows_the_running_update(cx: &mut TestAppContext) {
        let (manifest, paths) = release_dir("bluetooth-adopt");
        let running = |state: &str, done: u32| ipc::UpdateSnapshot {
            id: 77,
            state: state.into(),
            version: "v3.0.0".into(),
            done,
            total: 100,
            error: None,
            reinstall: false,
        };
        write_live(&paths, Some(running("sending", 30)));
        let p = paths.clone();
        let hw: Arc<dyn FlashHardware> = Arc::new(FakeBoard::default());
        let (view, cx) = cx.add_window_view(move |_, cx| {
            let mut v = FlasherView::with_hardware(p, Some(manifest.clone()), hw, cx);
            v.set_active(true, cx);
            v
        });
        cx.executor().advance_clock(REFRESH);
        cx.run_until_parked();
        view.read_with(cx, |v, _| {
            assert!(v.step == Step::Flash && v.flashing(), "follows it, doesn't offer another");
            assert_eq!(v.via(), Via::Bluetooth);
            assert!((v.progress - 0.3).abs() < 1e-6);
        });
        write_live(&paths, Some(running("done", 100)));
        cx.executor().advance_clock(REFRESH * 2);
        cx.run_until_parked();
        view.read_with(cx, |v, _| assert!(v.step == Step::Done));
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    #[gpui::test]
    fn a_failed_bluetooth_update_says_why(cx: &mut TestAppContext) {
        let (manifest, paths) = release_dir("bluetooth-fail");
        write_live(&paths, None);
        let p = paths.clone();
        let hw: Arc<dyn FlashHardware> = Arc::new(FakeBoard::default());
        let (view, cx) = cx.add_window_view(move |_, cx| {
            let mut v = FlasherView::with_hardware(p, Some(manifest.clone()), hw, cx);
            v.set_active(true, cx);
            v
        });
        // Tick once so the status is read, before the fake USB port shows up.
        cx.executor().advance_clock(REFRESH);
        click(cx, "bluetooth-update");
        click(cx, "flash");
        let req = ipc::load_firmware_request(&paths).unwrap();
        write_live(
            &paths,
            Some(ipc::UpdateSnapshot {
                id: req.id,
                state: "failed".into(),
                version: "v3.0.0".into(),
                error: Some("The firmware arrived damaged (checksum mismatch).".into()),
                ..Default::default()
            }),
        );
        cx.executor().advance_clock(REFRESH * 2);
        cx.run_until_parked();
        view.read_with(cx, |v, _| {
            assert!(v.step == Step::Flash && !v.flashing());
            assert_eq!(v.error.as_deref(), Some("The firmware arrived damaged (checksum mismatch)."));
        });
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    #[gpui::test]
    fn missing_image_is_reported_and_blocks_flashing(cx: &mut TestAppContext) {
        let (manifest, paths) = release_dir("missing");
        std::fs::remove_file(manifest.with_file_name("preset_waveshare_amoled_216-v3.0.0.bin")).unwrap();
        let hw: Arc<dyn FlashHardware> = Arc::new(FakeBoard::default());
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |_, cx| {
            let mut v = FlasherView::with_hardware(p, Some(manifest.clone()), hw, cx);
            v.set_active(true, cx);
            v
        });
        cx.executor().advance_clock(REFRESH * 3);
        click(cx, "board-1");
        click(cx, "continue");
        view.read_with(cx, |v, _| match &v.image {
            Some(Err(e)) => {
                assert_eq!(e, "Place preset_waveshare_amoled_216-v3.0.0.bin in the same folder as manifest-v3.json.")
            }
            other => {
                panic!(
                    "expected a missing-file error, got {:?}",
                    other.as_ref().map(|r| r.as_ref().map(|fw| fw.app().len()))
                )
            }
        });
        click(cx, "flash");
        view.read_with(cx, |v, _| assert!(v.step == Step::Firmware, "disabled Flash does nothing"));
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    fn family_manifest() -> Manifest {
        Manifest::parse(
            r#"{"version":"2.7.0","boards":[
              {"env":"waveshare_lcd_4","chip":"esp32s3","flash_size":"16MB","display_name":"LCD 4","file":"a.bin","sha256":"00"},
              {"env":"waveshare_lcd_21","chip":"esp32s3","flash_size":"16MB","display_name":"LCD 2.1","file":"b.bin","sha256":"00"},
              {"env":"waveshare_amoled_132","chip":"esp32s3","flash_size":"8MB","display_name":"1.32","file":"c.bin","sha256":"00"},
              {"env":"waveshare_lcd_28c","chip":"esp32s3","flash_size":"16MB","display_name":"LCD 2.8C","file":"d.bin","sha256":"00"},
              {"env":"waveshare_amoled_206","chip":"esp32s3","flash_size":"32MB","display_name":"2.06","file":"e.bin","sha256":"00"},
              {"env":"esp32_2432s024c","chip":"esp32","flash_size":"4MB","display_name":"CYD 2.4","file":"f.bin","sha256":"00"},
              {"env":"esp32_2432s024c_landscape","chip":"esp32","flash_size":"4MB","display_name":"CYD 2.4 L","file":"g.bin","sha256":"00"},
              {"env":"esp32_2432s028r","chip":"esp32","flash_size":"4MB","display_name":"CYD 2.8","file":"h.bin","sha256":"00"}]}"#,
        )
        .unwrap()
    }

    /// The identified board, then its siblings (same firmware folder), then
    /// the rest for that chip and flash size, smaller images included.
    #[test]
    fn the_bluetooth_card_never_calls_an_older_release_a_reinstall() {
        assert_eq!(release_offer("v1.10.0", "v1.9.0"), Offer::Update);
        assert_eq!(release_offer("v1.10.0", "dev"), Offer::Local);
        assert_eq!(release_offer("v1.10.0", "1.10.0"), Offer::Reinstall);
        assert_eq!(release_offer("v1.10.0", "v1.11.0-rc.1"), Offer::Older);
        assert_eq!(release_offer("v1.10.0", "v1.10.1"), Offer::Older);
    }

    #[test]
    fn firmware_candidates_put_siblings_before_the_fold() {
        let m = family_manifest();
        assert_eq!(
            firmware_candidates(&m, "waveshare_lcd_21"),
            (
                vec![
                    "waveshare_lcd_21".into(),
                    "waveshare_lcd_28c".into(),
                    "waveshare_lcd_4".into(),
                    "waveshare_amoled_132".into()
                ],
                2
            )
        );
        assert_eq!(
            firmware_candidates(&m, "waveshare_lcd_28c"),
            (
                vec![
                    "waveshare_lcd_28c".into(),
                    "waveshare_lcd_21".into(),
                    "waveshare_lcd_4".into(),
                    "waveshare_amoled_132".into()
                ],
                2
            )
        );
        assert_eq!(
            firmware_candidates(&m, "esp32_2432s024c"),
            (vec!["esp32_2432s024c".into(), "esp32_2432s024c_landscape".into(), "esp32_2432s028r".into()], 2)
        );
        // No sibling: the board alone above the fold.
        assert_eq!(
            firmware_candidates(&m, "waveshare_lcd_4"),
            (
                vec![
                    "waveshare_lcd_4".into(),
                    "waveshare_lcd_21".into(),
                    "waveshare_lcd_28c".into(),
                    "waveshare_amoled_132".into()
                ],
                1
            )
        );
        // An env this release doesn't list keeps just itself.
        assert_eq!(firmware_candidates(&m, "unknown_board"), (vec!["unknown_board".into()], 1));
    }

    /// A board whose firmware names the LCD-2.1 is offered the 2.8C beside it,
    /// and the rest of its chip behind "Show more"; picking another board is
    /// never "up to date".
    #[gpui::test]
    fn identified_board_can_be_overridden(cx: &mut TestAppContext) {
        let root = std::env::temp_dir().join(format!("cm-flasher-override-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&root);
        let manifest =
            support::catalog(&root.join("release"), &["waveshare_lcd_4", "waveshare_lcd_21", "waveshare_lcd_28c"]);
        let paths = Paths::under(&root);

        let hw = Arc::new(FakeBoard::default());
        *hw.reports.lock().unwrap() = Some(FirmwareInfo {
            env: "waveshare_lcd_21".into(),
            ver: "3.0.0".into(),
            rev: String::new(),
            link: "ble".into(),
        });
        let hw2: Arc<dyn FlashHardware> = hw.clone();
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |_, cx| {
            let mut v = FlasherView::with_hardware(p, Some(manifest.clone()), hw2, cx);
            v.set_active(true, cx);
            v
        });
        cx.executor().advance_clock(REFRESH * 3);
        cx.run_until_parked();
        view.read_with(cx, |v, _| {
            assert!(v.step == Step::Identify);
            assert_eq!(v.candidates, ["waveshare_lcd_21", "waveshare_lcd_28c", "waveshare_lcd_4"]);
            assert_eq!(v.pick.as_deref(), Some("waveshare_lcd_21"));
            assert!(v.up_to_date(), "same version, same board");
        });
        // The 2.1 and the 2.8C show; the LCD-4 waits behind "Show more".
        assert!(cx.debug_bounds("board-0").is_some() && cx.debug_bounds("board-1").is_some());
        assert!(cx.debug_bounds("board-2").is_none());
        view.read_with(cx, |v, _| assert_eq!(v.fold().0, 2));
        click(cx, "show-all");
        assert!(cx.debug_bounds("board-2").is_some());
        view.read_with(cx, |v, _| assert_eq!(v.fold().0, 3));
        click(cx, "show-all");
        view.read_with(cx, |v, _| assert_eq!(v.fold().0, 2, "Show fewer folds it again"));
        // A pick past the fold keeps it open.
        view.update(cx, |v, _| v.pick = Some("waveshare_lcd_4".into()));
        view.read_with(cx, |v, _| assert_eq!(v.fold(), (3, true, true)));
        view.update(cx, |v, _| v.pick = Some("waveshare_lcd_21".into()));

        // Picking the 2.8C: not "up to date" any more, and Continue fetches its image.
        click(cx, "board-1");
        view.read_with(cx, |v, _| {
            assert_eq!(v.pick.as_deref(), Some("waveshare_lcd_28c"));
            assert!(!v.up_to_date(), "another board's firmware is a change");
        });
        click(cx, "continue");
        view.read_with(cx, |v, _| {
            assert!(v.step == Step::Firmware);
            assert_eq!(v.board_image().map(|b| b.env), Some("waveshare_lcd_28c".into()));
        });
        let _ = std::fs::remove_dir_all(&root);
    }
}
