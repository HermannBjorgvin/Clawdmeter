//! The app window with fake data and a fake board, for screenshots and UI
//! work without hardware or a running daemon. Point HOME (and
//! XDG_CACHE_HOME) at a scratch dir: it writes a status file, a config and
//! a release folder there.
//!
//! ```text
//! HOME=/tmp/cm XDG_CACHE_HOME=/tmp/cm/.cache \
//!   cargo run -p clawdmeter-app --example demo -- [--page PAGE] [--status connected|searching|off]
//!   [--board none|fresh|current|old|custom] [--env ENV] [--setup welcome|board|flash|pair|hooks|done] [--hooks-preview]
//!   [--flash-to identify|controller|ports|wiring|firmware|flash|done] [--shop] [--accounts retrying] [--refresh wait|checking]
//!   [--app-update download|downloading|ready|failed|none|linux|linux-menu]
//!   [--advanced] [--session idle|week] [--buttons custom] [--edit primary|secondary|pwr] [--record]
//!   [--firmware-skipped] [--codex week|5h|listed] [--resets N] [--fable PCT] [--week PCT]
//!   [--account-menu] [--bluetooth on|same|newer|usb-only|old] [--width PX] [--height PX]
//! ```
//!
//! `--board custom` attaches a fresh USB serial adapter. Add `--flash-to
//! ports` for the chooser or `--flash-to wiring` to open the editor.
//! Add --env diy_esp32s3 or diy_esp32c6 and --panel 0..18 to choose a custom pairing.
//! `--board old --env diy_esp32` reports a configured custom board.
//!
//! `--bluetooth` gives the connected board an INFO characteristic: `on`, a
//! board that takes firmware updates over Bluetooth (with `--board none` the
//! Flash page offers it; Install plays out a made-up update in the status,
//! about half a minute end to end: 1.5 s starting, then the board asking to
//! be allowed until 6 s, then sending; `--flash-to` walks it); `same`, the
//! same with the board already on the release (a reinstall, which ends
//! `reinstall`); `newer`, a board on a prerelease newer than the release
//! (no Bluetooth button: it says to go back over USB); `usb-only`, a
//! 4 MB board with one app slot; `old`, firmware from before Bluetooth
//! updates.
//!
//! `--codex` adds a Codex account (`~/.codex` with an `auth.json`, found as
//! the app finds it): `week` shows it on the device, weekly-only with reset
//! credits like the $100 Pro plan; `5h` shows one with a 5-hour window;
//! `listed` keeps Claude on the device. `--resets N` sets how many reset
//! credits the `week` account holds (default 3); past ten, the rest have no
//! date, as `rx` carries at most ten.
//!
//! `--fable PCT` gives the account a Fable weekly window at PCT % of its own
//! limit, drawn inside the Overview's weekly meter (half the bar at 100).
//!
//! `--week PCT` sets the weekly meter (62 % by default).
//!
//! `--buttons custom` gives the secondary button a held shortcut and PWR a
//! media key; `--edit` opens a button's editor on the Device page, and
//! `--record` has it listening for a shortcut.
//!
//! `--firmware-skipped` skips the fake firmware release, as the Overview's
//! "Skip this update" does: no nudge on the Overview and no Flash badge,
//! while the Device page still offers it.
//!
//! `--account-menu` opens the Overview's drop-down that picks the account
//! the device shows (it needs two or more accounts, e.g. `--codex week`).
//!
//! `--accounts retrying` adds a second account that is being rate-limited;
//! `--refresh` shows the Overview's refresh button waiting out the
//! per-account gap, or mid-check.

use std::sync::Arc;
use std::time::Duration;

use clawdmeter_app::ipc::{self, FirmwareRecord, StatusSnapshot};
use clawdmeter_app::ui::app::AppView;
use clawdmeter_app::ui::flasher::{FlashHardware, FlasherView, Step as FlashStep};
use clawdmeter_app::ui::overview::OverviewView;
use clawdmeter_app::ui::settings::SettingsView;
use clawdmeter_app::ui::setup::Step as SetupStep;
use clawdmeter_app::Page;
use clawdmeter_core::{unix_now, Paths};
use clawdmeter_flash::device::{ChipInfo, DeviceError, FirmwareInfo, FlashProgress};
use clawdmeter_flash::diy::{self, Profile};
use clawdmeter_flash::release::sha256_hex;
use clawdmeter_flash::BoardImage;
use gpui::AppContext as _;

const VERSION: &str = "2.6.0";
/// The firmware the fake board runs, one release behind.
const OLD_VERSION: &str = "2.5.0";
/// A prerelease past the release, for `--bluetooth newer`.
const NEWER_VERSION: &str = "2.7.0-rc.1";
const ENV: &str = "waveshare_amoled_216";

/// A board on a fake port that takes its time.
struct FakeBoard {
    kind: String,
    /// The env a `current`/`old` board's firmware reports (`--env`).
    env: String,
}

impl FlashHardware for FakeBoard {
    fn ports(&self) -> Vec<String> {
        if matches!(self.kind.as_str(), "none" | "custom") {
            vec![]
        } else {
            vec!["/dev/ttyACM0".into()]
        }
    }
    fn custom_ports(&self) -> Vec<String> {
        if self.kind == "custom" {
            vec!["/dev/ttyUSB0".into()]
        } else {
            self.ports()
        }
    }
    fn probe_info(&self, _port: &str) -> Option<FirmwareInfo> {
        std::thread::sleep(Duration::from_millis(600));
        let ver = match self.kind.as_str() {
            "current" => VERSION,
            "old" => OLD_VERSION,
            _ => return None,
        };
        Some(FirmwareInfo {
            env: self.env.clone(),
            ver: ver.into(),
            rev: if let Some(c) = diy::Controller::from_env(&self.env) {
                Profile { rotation: 2, ..Profile::new(c) }.encode()
            } else {
                String::new()
            },
            link: String::new(),
        })
    }
    fn probe_chip(&self, _port: &str) -> Result<ChipInfo, DeviceError> {
        std::thread::sleep(Duration::from_millis(600));
        if let Some(c) = diy::Controller::from_env(&self.env) {
            return Ok(ChipInfo { chip: c.chip().into(), flash_mb: Some(4), mac: Some("aa".into()), features: vec![] });
        }
        Ok(ChipInfo { chip: "esp32s3".into(), flash_mb: Some(16), mac: None, features: vec!["PSRAM".into()] })
    }
    fn flash(
        &self,
        _port: &str,
        image: &[u8],
        _board: &BoardImage,
        _profile: Option<Profile>,
        _expected_mac: Option<&str>,
        progress: &mut dyn FnMut(FlashProgress),
    ) -> Result<(), DeviceError> {
        progress(FlashProgress::Start { total: image.len() });
        for i in 1..=200 {
            std::thread::sleep(Duration::from_millis(100));
            progress(FlashProgress::Write { done: image.len() * i / 200 });
        }
        progress(FlashProgress::Verify);
        progress(FlashProgress::Done);
        Ok(())
    }
}

fn arg(args: &[String], name: &str) -> Option<String> {
    args.iter().position(|a| a == name).and_then(|i| args.get(i + 1)).cloned()
}

/// A local release with every board, so the picker and flasher have
/// something to show. The 2.16 and custom board have images.
fn release(paths: &Paths) -> std::path::PathBuf {
    let dir = paths.cache_dir.join("demo-release");
    std::fs::create_dir_all(&dir).unwrap();
    // Laid out like a merged image (partition table, app at 0x10000), so a
    // Bluetooth update can cut its app image out.
    let mut image = vec![0xA5u8; 3 * 1024 * 1024 + 300 * 1024];
    let mut app0 = vec![0xAA, 0x50, 0x00, 0x10];
    app0.extend(0x10000u32.to_le_bytes());
    app0.extend(0x330000u32.to_le_bytes());
    app0.resize(32, 0);
    image[0x8000..0x8020].copy_from_slice(&app0);
    image[0x8020..0x8040].fill(0xFF);
    image[0x10000] = 0xE9;
    let file = format!("{ENV}-v{VERSION}.bin");
    std::fs::write(dir.join(&file), &image).unwrap();
    let sha = sha256_hex(&image);
    let mut boards: Vec<String> = clawdmeter_app::boards::BOARDS
        .iter()
        .map(|b| {
            let chip = b.chip.replace('-', "").to_ascii_lowercase();
            let flash = if matches!(b.env, "waveshare_amoled_206" | "waveshare_amoled_175c") { "32MB" } else { "16MB" };
            let (f, s) = if b.env == ENV { (file.clone(), sha.clone()) } else { (format!("{}.bin", b.env), "00".into()) };
            format!(
                r#"{{"env":"{}","chip":"{chip}","flash_size":"{flash}","display_name":"{}","file":"{f}","sha256":"{s}"}}"#,
                b.env, b.product
            )
        })
        .collect();
    std::fs::write(dir.join("custom.bin"), &image).unwrap();
    for c in diy::Controller::ALL {
        boards.push(format!(r#"{{"env":"{}","chip":"{}","flash_size":"4MB","display_name":"Custom {}","file":"custom.bin","sha256":"{sha}"}}"#,c.env(),c.chip(),c.name()));
    }
    let manifest = format!(r#"{{"version":"{VERSION}","boards":[{}]}}"#, boards.join(","));
    std::fs::write(dir.join("manifest.json"), manifest).unwrap();
    dir.join("manifest.json")
}

/// The made-up usage the status shows (`--session`, `--codex`, `--resets`,
/// `--fable`, `--week`).
struct FakeUsage {
    session: Option<String>,
    codex: Option<String>,
    resets: u32,
    fable: Option<u32>,
    week_pct: Option<u32>,
    bluetooth: Option<String>,
}

/// `--bluetooth on`: a made-up update for the window's request, by the
/// seconds since it arrived. `reinstall`: the board already ran that version.
fn fake_update(req: &clawdmeter_app::daemon::FirmwareRequest, secs: f32, reinstall: bool) -> ipc::UpdateSnapshot {
    let total = std::fs::metadata(&req.image).map(|m| m.len() as u32).unwrap_or(1_900_000);
    // A few seconds for someone to allow it on the board, then about twenty
    // to send it.
    let (state, done) = match secs {
        s if s < 1.5 => ("starting", 0),
        s if s < 6.0 => ("confirming", 0),
        s if s < 26.0 => ("sending", (total as f32 * (s - 6.0) / 20.) as u32),
        s if s < 28.0 => ("verifying", total),
        s if s < 33.0 => ("restarting", total),
        _ => ("done", total),
    };
    ipc::UpdateSnapshot {
        id: req.id,
        state: state.into(),
        version: req.version.clone(),
        done,
        total,
        error: None,
        reinstall: reinstall && matches!(state, "restarting" | "done"),
    }
}

fn fake_status(paths: &Paths, searching: bool, retrying: bool, refresh: Option<String>, usage: FakeUsage) {
    let FakeUsage { session, codex, resets, fable, week_pct, bluetooth } = usage;
    // `idle`: session not started; `week`: no 5-hour limit (verified Ultra).
    let idle = session.as_deref() == Some("idle");
    let week = session.as_deref() == Some("week");
    let paths = paths.clone();
    let work = paths.home.join(".claude-work");
    if retrying {
        std::fs::create_dir_all(&work).unwrap();
        std::fs::write(&paths.config_file, "config_dirs = ~/.claude, ~/.claude-work\n").unwrap();
    }
    // A Codex account on the device: weekly-only with its reset credits, or
    // with a 5-hour window.
    let codex_shown = matches!(codex.as_deref(), Some("week" | "5h"));
    let codex_week = codex.as_deref() == Some("week");
    let started = unix_now();
    let mut update_seen: Option<(u64, std::time::Instant)> = None;
    std::thread::spawn(move || loop {
        let now = unix_now();
        let errors = if retrying {
            vec![ipc::AccountError {
                dir: work.display().to_string(),
                message: "Usage requests are temporarily limited. Trying again in about 10 minutes.".into(),
                retrying: true,
            }]
        } else {
            vec![]
        };
        let mut snap = StatusSnapshot {
            updated_at: now,
            link: "connected".into(),
            device_key: Some("AA:BB:CC:DD:EE:FF".into()),
            device_name: Some("Clawdmeter".into()),
            account: Some(paths.home.join(".claude").display().to_string()),
            claude: Some(paths.home.join(".local/bin/claude").display().to_string()),
            session_pct: (!week).then_some(if idle { 0 } else { 34 }),
            week_pct: Some(week_pct.unwrap_or(62)),
            window_started: !idle && !week,
            no_session_limit: week,
            session_resets_at: (!idle && !week).then_some(started + 177 * 60),
            week_resets_at: Some(started + (5 * 24 + 11) * 3600 + 30),
            fable_pct: fable,
            read_at: Some(now - 15),
            hooks: true,
            last_write_at: Some(now - 5),
            latest_firmware: Some(VERSION.into()),
            device_firmware: Some(OLD_VERSION.into()),
            tray: "Connected".into(),
            errors,
            refresh_at: (refresh.as_deref() == Some("wait")).then_some(started + 100),
            polling: refresh.as_deref() == Some("checking"),
            ..Default::default()
        };
        if codex_shown {
            snap = StatusSnapshot {
                account: Some(paths.home.join(".codex").display().to_string()),
                codex: true,
                session_pct: (!codex_week).then_some(21),
                week_pct: Some(34),
                window_started: !codex_week,
                no_session_limit: codex_week,
                session_resets_at: (!codex_week).then_some(started + 133 * 60),
                week_resets_at: Some(started + (4 * 24 + 21) * 3600 + 30),
                resets_held: codex_week.then_some(resets),
                resets_expiries: if codex_week {
                    // Spread over the next weeks, two on one day.
                    [3, 4, 4, 8, 11, 16, 17, 23, 28, 29]
                        .iter()
                        .take(resets as usize)
                        .map(|d| started + d * 86_400)
                        .collect()
                } else {
                    vec![]
                },
                ..snap
            };
        }
        match bluetooth.as_deref() {
            Some(mode @ ("on" | "same" | "newer")) => {
                snap.device_env = Some(ENV.into());
                snap.device_ver = Some(match mode {
                    "same" => format!("v{VERSION}"),
                    "newer" => format!("v{NEWER_VERSION}"),
                    _ => format!("v{OLD_VERSION}"),
                });
                snap.device_ota = Some(true);
                if let Some(req) = ipc::load_firmware_request(&paths) {
                    if update_seen.is_none_or(|(id, _)| id != req.id) {
                        update_seen = Some((req.id, std::time::Instant::now()));
                    }
                    let secs = update_seen.map_or(0., |(_, t)| t.elapsed().as_secs_f32());
                    let u = fake_update(&req, secs, mode == "same");
                    if u.state == "done" {
                        snap.device_ver = Some(req.version.clone());
                    }
                    snap.firmware_update = Some(u);
                }
            }
            Some("usb-only") => {
                snap.device_env = Some("esp32_2432s028r".into());
                snap.device_ver = Some(format!("v{OLD_VERSION}"));
                snap.device_ota = Some(false);
            }
            _ => {}
        }
        if searching {
            snap = StatusSnapshot {
                link: "searching".into(),
                device_key: None,
                device_name: None,
                last_write_at: None,
                tray: "Searching".into(),
                ..snap
            };
        }
        let _ = ipc::write_status(&paths, &snap);
        let every = if matches!(bluetooth.as_deref(), Some("on" | "same" | "newer")) { 500 } else { 2000 };
        std::thread::sleep(Duration::from_millis(every));
    });
}

fn demo_notes() -> Vec<clawdmeter_flash::release::ReleaseNotes> {
    let note = |tag: &str, published: &str, body: &str| clawdmeter_flash::release::ReleaseNotes {
        tag: tag.into(),
        published: published.into(),
        body: body.into(),
    };
    vec![
        note(
            "v2.6.0",
            "2026-11-10",
            "## New\n- App updates: release notes, download and skip, from the sidebar\n- Remap the board's buttons from the Device page\n## Fixed\n- The weekly meter no longer jumps after a reset",
        ),
        note("v2.5.1", "2026-10-28", "## Fixed\n- Pairing on macOS after a firmware update\n- Start at login under an AppImage"),
    ]
}

fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let paths = Paths::for_user();
    std::fs::create_dir_all(paths.home.join(".claude")).unwrap();
    std::fs::create_dir_all(&paths.state_dir).unwrap();
    if arg(&args, "--codex").is_some() {
        std::fs::create_dir_all(paths.home.join(".codex")).unwrap();
        std::fs::write(paths.home.join(".codex/auth.json"), "{}").unwrap();
    }
    if arg(&args, "--status").as_deref() != Some("off") {
        fake_status(
            &paths,
            arg(&args, "--status").as_deref() == Some("searching"),
            arg(&args, "--accounts").as_deref() == Some("retrying"),
            arg(&args, "--refresh"),
            FakeUsage {
                session: arg(&args, "--session"),
                codex: arg(&args, "--codex"),
                resets: arg(&args, "--resets").and_then(|n| n.parse().ok()).unwrap_or(3),
                fable: arg(&args, "--fable").and_then(|p| p.parse().ok()),
                week_pct: arg(&args, "--week").and_then(|p| p.parse().ok()),
                bluetooth: arg(&args, "--bluetooth"),
            },
        );
        let _ = ipc::save_firmware_record(&paths, &FirmwareRecord { env: ENV.into(), ver: OLD_VERSION.into() });
    } else {
        let _ = std::fs::remove_file(ipc::status_file(&paths));
    }
    let manifest = release(&paths);
    let page = arg(&args, "--page").and_then(|p| Page::parse(&p)).unwrap_or(Page::Overview);
    let setup_step = arg(&args, "--setup");
    let page = if setup_step.is_some() { Page::Setup } else { page };
    let board = arg(&args, "--board").unwrap_or_else(|| "fresh".into());
    let flash_to = arg(&args, "--flash-to");
    let hooks_preview = args.iter().any(|a| a == "--hooks-preview");
    let shop = args.iter().any(|a| a == "--shop");
    let advanced = args.iter().any(|a| a == "--advanced");
    let record = args.iter().any(|a| a == "--record");
    let edit = arg(&args, "--edit").map(|b| match b.as_str() {
        "secondary" => clawdmeter_core::config::Button::Secondary,
        "pwr" => clawdmeter_core::config::Button::Pwr,
        _ => clawdmeter_core::config::Button::Primary,
    });
    if arg(&args, "--buttons").as_deref() == Some("custom") {
        use std::io::Write as _;
        std::fs::create_dir_all(paths.config_file.parent().unwrap()).unwrap();
        let mut f = std::fs::OpenOptions::new().create(true).append(true).open(&paths.config_file).unwrap();
        writeln!(f, "button_secondary = ctrl+shift+m hold\nbutton_pwr = volume-up").unwrap();
    }
    if args.iter().any(|a| a == "--firmware-skipped") {
        use std::io::Write as _;
        std::fs::create_dir_all(paths.config_file.parent().unwrap()).unwrap();
        let mut f = std::fs::OpenOptions::new().create(true).append(true).open(&paths.config_file).unwrap();
        writeln!(f, "skipped_firmware = {VERSION}").unwrap();
    }
    // A taller window, so a long page fits one screenshot.
    let app_update = arg(&args, "--app-update");
    let height = arg(&args, "--height").and_then(|h| h.parse::<f32>().ok());
    let width = arg(&args, "--width").and_then(|w| w.parse::<f32>().ok());
    let account_menu = args.iter().any(|a| a == "--account-menu");
    // Not `newer`: its card offers no Bluetooth install to walk.
    let over_bluetooth = matches!(arg(&args, "--bluetooth").as_deref(), Some("on" | "same"));

    clawdmeter_app::ui::open_with_size(width, height, move |window, cx| {
        let p = paths.clone();
        let env = arg(&args, "--env").unwrap_or_else(|| if board == "custom" { diy::ENV.into() } else { ENV.into() });
        let panel = arg(&args, "--panel").map(|id| diy::Panel::ALL[id.parse::<usize>().expect("panel ID")]);
        let custom = board == "custom";
        let controller = diy::Controller::from_env(&env);
        let hw: Arc<dyn FlashHardware> = Arc::new(FakeBoard { kind: board, env });
        let overview = cx.new(|cx| OverviewView::new(p.clone(), cx));
        let settings = cx.new(|cx| SettingsView::with_usb(p.clone(), Page::Device, false, cx));
        let flasher = cx.new(|cx| FlasherView::with_hardware(p.clone(), Some(manifest), hw, cx));
        let app = AppView::build(p, page, overview.clone(), settings.clone(), flasher.clone(), window, cx);
        if account_menu {
            overview.update(cx, |o, _| o.set_account_menu_open(true));
        }
        // `--app-update` offers the fake release as an app update too, with
        // made-up notes and the download in the given state (`none`: an
        // install with no package to download).
        if let Some(state) = app_update {
            let tag = format!("v{VERSION}");
            app.update_view().update(cx, |u, _| {
                u.offer(true);
                u.show_notes(&tag, demo_notes());
                match state.as_str() {
                    "none" => u.set_package(None),
                    // Linux's package menu, closed or open, on a `.deb` install.
                    "linux" | "linux-menu" => {
                        use clawdmeter_flash::release::AppPackage;
                        u.set_choices(AppPackage::for_linux("x86_64"), Some(AppPackage::Deb), state == "linux-menu");
                    }
                    state => {
                        // Whatever this build would update from.
                        u.set_package(Some(clawdmeter_flash::release::AppPackage::Dmg));
                        u.show_download_state(&tag, state);
                    }
                }
            });
        }
        if shop {
            flasher.update(cx, |f, cx| f.show_shop(true, cx));
        }
        if advanced {
            settings.update(cx, |s, cx| s.show_advanced(true, cx));
        }
        if hooks_preview {
            settings.update(cx, |s, cx| s.review_hook_install(cx));
        }
        if let Some(b) = edit {
            settings.update(cx, |s, cx| s.edit_button(b, record, window, cx));
        }
        let wizard = app.wizard().clone();
        if let Some(step) = setup_step {
            let step = match step.as_str() {
                "board" | "flash" => SetupStep::Device,
                "pair" => SetupStep::Pair,
                "hooks" => SetupStep::Hooks,
                "done" => SetupStep::Done,
                _ => SetupStep::Welcome,
            };
            wizard.update(cx, |w, cx| w.goto(step, cx));
        }
        // Walk the flasher forward to the requested step.
        if let Some(target) = flash_to {
            cx.spawn(async move |_, cx| loop {
                cx.background_executor().timer(Duration::from_millis(300)).await;
                let done = flasher.update(cx, |f, cx| {
                    let at = f.step();
                    match (target.as_str(), at) {
                        (_, FlashStep::Connect) if over_bluetooth => {
                            f.update_over_bluetooth(cx);
                            false
                        }
                        (_, FlashStep::Connect) if custom => {
                            f.custom_setup(cx);
                            if target == "controller" {
                                return true;
                            }
                            f.choose_controller(controller.expect("custom controller"), cx);
                            if target == "ports" {
                                return true;
                            }
                            f.choose_port("/dev/ttyUSB0", cx);
                            false
                        }
                        ("identify", FlashStep::Identify) => true,
                        (_, FlashStep::Identify) if f.picked().is_some_and(diy::is_custom) => {
                            let env = f.picked().unwrap().to_owned();
                            if let Some(panel) = panel {
                                f.set_display(panel, cx);
                            }
                            if target == "wiring" {
                                f.edit_wiring(cx);
                                return true;
                            }
                            f.choose(&env, cx);
                            false
                        }
                        (_, FlashStep::Identify) if !f.candidates().is_empty() => {
                            f.choose(ENV, cx);
                            false
                        }
                        ("firmware", FlashStep::Firmware) => f.image_ready(),
                        (_, FlashStep::Firmware) if f.image_ready() => {
                            f.flash(cx);
                            false
                        }
                        ("flash", FlashStep::Flash) => true,
                        ("done", FlashStep::Done) => true,
                        _ => false,
                    }
                });
                if done.unwrap_or(true) {
                    break;
                }
            })
            .detach();
        }
        app
    });
}
