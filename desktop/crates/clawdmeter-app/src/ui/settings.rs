//! The settings pages: Device, Accounts, Hooks and Settings,
//! one view behind four sidebar entries. The setup wizard borrows the Hooks
//! page.
//!
//! It edits the same config file the daemon reads (through
//! `ConfigFile`/`Settings`, which keep comments, unknown keys and hand-written
//! values), so a hand-edited config and the GUI never disagree. The daemon
//! re-reads the file every few seconds.

use std::path::{Path, PathBuf};
use std::rc::Rc;
use std::sync::LazyLock;
use std::time::Duration;

use clawdmeter_core::autostart::{self, LaunchMode};
use clawdmeter_core::buttons::{KeyChord, LabelStyle, MediaKey, Unmappable, MOD_ALT, MOD_CTRL, MOD_GUI, MOD_SHIFT};
use clawdmeter_core::config::{
    parse_rgb, AlertOn, AttentionAnim, Button, ButtonAction, ClockMode, ColorToken, ConfigFile, DeviceTheme,
    DisplaySleep, Palette, QuietHours, ResetTime, Rotation, ScreensaverAfter, TimeOfDay, VoxelWeather, LIVELINESS_MAX,
};
use clawdmeter_core::platform::{Appearance, AppearanceWatch};
use clawdmeter_core::themes::{FollowTheme, FOLLOWING, PRESETS};
use clawdmeter_core::{Paths, Settings};
use clawdmeter_flash::device::{self, FirmwareInfo};
use clawdmeter_flash::diy;
use gpui::{
    canvas, div, img, point, prelude::*, px, relative, rgb, App, Bounds, Context, Entity, EventEmitter, FocusHandle,
    KeyDownEvent, Modifiers, ModifiersChangedEvent, PathBuilder, PathPromptOptions, Pixels, SharedString, Window,
};

use super::theme::{Theme, FONT_DISPLAY, FONT_MONO, R_ITEM, R_M, R_S};
use super::update::UpdateView;
use super::voxel_world::{Switched, VoxelWorld};
use super::widgets::{
    button, caption, card, checkbox, field, field_stacked, heading, icon, icon_button, notice, para, pill, segmented,
    stepped_slider, subheading, toggle, update_pill, ButtonKind, Dots, Tone,
};
use super::{command, live_status, not_running_text, run_blocking, Navigate, REFRESH};
use crate::boards::AutoSource;
use crate::boards::{self, BoardInfo};
use crate::diff::{line_diff, with_context, DiffLine};
use crate::errors;
use crate::hooks::install::{self as hooks, HookPlan, HookStatus, HOOKS};
use crate::ipc::{self, AppCommand, FirmwareRecord, StatusSnapshot};
use crate::tilde;
use crate::Page;

struct HookRow {
    dir: PathBuf,
    status: HookStatus,
}

#[derive(Clone, Copy, PartialEq, Eq)]
enum HookAction {
    Install,
    Remove,
}

struct HookPreview {
    action: HookAction,
    plans: Vec<HookPlan>,
}

/// How long "Sent" stays on the test alert button.
const TEST_ALERT_SENT: Duration = Duration::from_secs(3);
/// How long a test alert failure stays beside the button.
const TEST_ALERT_FAILED: Duration = Duration::from_secs(8);

#[derive(Default)]
struct DeviceState {
    probing: bool,
    port: Option<device::EspPort>,
    info: Option<FirmwareInfo>,
    busy: bool,
    /// Result of clearing the board's pairing over USB.
    unpair: Option<(Tone, String)>,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum PollChoice {
    Auto,
    Every(u64),
}

/// The settings pages.
pub struct SettingsView {
    paths: Paths,
    page: Page,
    /// Shown inside the setup wizard (no page heading).
    embedded: bool,
    /// One of this view's pages is on screen.
    visible: bool,
    snap: Option<StatusSnapshot>,
    settings: Settings,
    config_error: Option<String>,
    hooks: Vec<HookRow>,
    preview: Option<HookPreview>,
    hook_msg: Option<(Tone, String)>,
    /// The last test alert's outcome, shown on and beside its button for a
    /// few seconds. `Err` holds the reason it didn't reach the app.
    test_alert: Option<Result<(), String>>,
    /// Bumped per test alert so an older reset timer leaves a newer result.
    test_alert_seq: u32,
    /// The binary the login entry launches (`None`: couldn't be
    /// determined). See [`clawdmeter_core::launch`].
    launch_exe: Option<PathBuf>,
    /// The binary the hooks run: the same, except an AppImage's copy under
    /// the state dir.
    hook_exe: Option<PathBuf>,
    device: DeviceState,
    /// Probe USB for a board (off in tests).
    usb: bool,
    autostart_on: bool,
    /// The login entry launches something other than [`Self::launch_exe`]
    /// (gone, or another copy): what it launches, if readable.
    autostart_stale: Option<Option<PathBuf>>,
    /// The old daemon's login entry (systemd unit, LaunchAgent or Run value).
    legacy: Option<autostart::LegacyEntry>,
    notice: Option<(Tone, String)>,
    /// The Settings page's Advanced section is open.
    advanced: bool,
    /// The Device page's colour being picked (its swatch grid is open).
    color_pick: Option<ColorToken>,
    /// The picked colour's hex field: focus, what has been typed so far, and
    /// whether it had focus at the last render.
    hex_focus: FocusHandle,
    hex_draft: String,
    hex_focused: bool,
    /// The quiet hours' four number fields, by [`TimeField::index`].
    time_focus: [FocusHandle; 4],
    /// The digits typed into the focused one.
    time_draft: String,
    /// Which one is focused, as of the last render.
    time_focused: Option<TimeField>,
    /// The Device page's button whose editor is open under its keycap.
    button_open: Option<Button>,
    /// Its shortcut recorder: the button listening for a key, the focus it
    /// listens with (and whether it had it at the last render), the
    /// modifiers held meanwhile, and why the last key couldn't be used.
    recording: Option<Button>,
    record_focus: FocusHandle,
    record_focused: bool,
    record_mods: Modifiers,
    record_error: Option<(Button, String)>,
    /// The OS's light/dark mode, for the first Custom's preview and colours
    /// while System or Solarized is chosen. Watched only while the Device page shows, and
    /// never in tests (`follow_os`), where it stays Dark.
    appearance: Appearance,
    appearance_watch: Option<AppearanceWatch>,
    follow_os: bool,
    ticks: u32,
    /// The Update page's view: a newer app release shows as a pill beside
    /// the Settings heading.
    update: Option<Entity<UpdateView>>,
    /// The dots after the Device page's "Searching".
    dots: Entity<Dots>,
    /// The Device page's Voxel World switch.
    voxel: Entity<VoxelWorld>,
}

impl EventEmitter<Navigate> for SettingsView {}

impl SettingsView {
    /// Follow the Update page's view, for the pill beside the Settings
    /// heading.
    pub fn follow_update(&mut self, update: Entity<UpdateView>, cx: &mut Context<Self>) {
        cx.observe(&update, |_, _, cx| cx.notify()).detach();
        self.update = Some(update);
    }

    /// Build and load the config. USB is probed while the Device page is up.
    pub fn new(paths: Paths, page: Page, cx: &mut Context<Self>) -> Self {
        let mut v = Self::with_usb(paths, page, true, cx);
        v.follow_os = true;
        v.sync_appearance();
        v
    }

    /// [`SettingsView::new`]; `usb: false` never touches serial ports (tests).
    pub fn with_usb(paths: Paths, page: Page, usb: bool, cx: &mut Context<Self>) -> Self {
        cx.spawn(async move |this, cx| loop {
            cx.background_executor().timer(REFRESH).await;
            if this.update(cx, |v, cx| v.tick(cx)).is_err() {
                break;
            }
        })
        .detach();
        let hook_exe = hooks::hook_binary(&paths.state_dir).ok();
        let voxel = cx.new(|_| VoxelWorld::new(false));
        cx.subscribe(&voxel, |v, _, now: &Switched, cx| {
            v.save(|s, _| s.voxel_world = now.0);
            cx.notify();
        })
        .detach();
        let mut v = SettingsView {
            settings: Settings::from_config(&ConfigFile::default(), &paths, None),
            paths,
            page,
            embedded: false,
            visible: false,
            snap: None,
            config_error: None,
            hooks: Vec::new(),
            preview: None,
            hook_msg: None,
            test_alert: None,
            test_alert_seq: 0,
            launch_exe: clawdmeter_core::launch::stable_launch_path().ok(),
            hook_exe,
            device: DeviceState::default(),
            usb,
            autostart_on: false,
            autostart_stale: None,
            legacy: None,
            notice: None,
            advanced: false,
            color_pick: None,
            hex_focus: cx.focus_handle(),
            hex_draft: String::new(),
            hex_focused: false,
            time_focus: std::array::from_fn(|_| cx.focus_handle()),
            time_draft: String::new(),
            time_focused: None,
            button_open: None,
            recording: None,
            record_focus: cx.focus_handle(),
            record_focused: false,
            record_mods: Modifiers::default(),
            record_error: None,
            appearance: Appearance::default(),
            appearance_watch: None,
            follow_os: false,
            ticks: 0,
            update: None,
            dots: cx.new(Dots::new),
            voxel,
        };
        v.reload();
        v.show(page, false, cx);
        v
    }

    /// Put `page` on screen (`embedded`: inside the setup wizard). Other
    /// pages hide this view.
    pub fn show(&mut self, page: Page, embedded: bool, cx: &mut Context<Self>) {
        self.stop_recording();
        self.button_open = None;
        self.visible = matches!(page, Page::Device | Page::Accounts | Page::Hooks | Page::Settings);
        if !self.visible {
            self.sync_appearance();
            return;
        }
        self.page = page;
        self.sync_appearance();
        self.embedded = embedded;
        self.reload();
        if page == Page::Device && self.usb && !self.device.probing && !self.device.busy {
            // Flash may have changed the display profile on the same USB port.
            self.device = DeviceState::default();
            self.probe_device(cx);
        }
        cx.notify();
    }

    /// Accounts whose hooks need installing or updating.
    pub fn pending_hooks(&self) -> usize {
        self.hooks.iter().filter(|h| h.status.needs_install()).count()
    }

    /// Open the review of installing hooks in every account that needs them
    /// (what the page's install button does).
    pub fn review_hook_install(&mut self, cx: &mut Context<Self>) {
        let pending = self.hooks.iter().filter(|h| h.status.needs_install()).map(|h| h.dir.clone()).collect();
        self.plan_hooks(HookAction::Install, pending);
        cx.notify();
    }

    /// Open or close the Settings page's Advanced section.
    pub fn show_advanced(&mut self, open: bool, cx: &mut Context<Self>) {
        self.advanced = open;
        cx.notify();
    }

    /// Open a button's editor on the Device page (`record`: listening for a
    /// shortcut).
    pub fn edit_button(&mut self, b: Button, record: bool, window: &mut Window, cx: &mut Context<Self>) {
        self.button_open = Some(b);
        if record {
            self.start_recording(b, window);
        }
        cx.notify();
    }

    /// Accounts whose settings.json couldn't be read.
    pub fn unreadable_hooks(&self) -> usize {
        self.hooks.iter().filter(|h| matches!(h.status, HookStatus::Unreadable(_))).count()
    }

    /// Accounts the hooks page lists (every configured account).
    pub fn hook_accounts(&self) -> usize {
        self.hooks.len()
    }

    /// Accounts whose hooks are set up.
    pub fn installed_hooks(&self) -> usize {
        self.hooks.iter().filter(|h| h.status == HookStatus::Installed).count()
    }

    fn reload(&mut self) {
        match Settings::load(&self.paths) {
            Ok(s) => {
                self.settings = s;
                self.config_error = None;
            }
            Err(e) => {
                self.config_error = Some(format!(
                    "Couldn't read {}: {e}",
                    tilde(&self.paths.config_file.display().to_string(), &self.paths.home)
                ))
            }
        }
        self.hooks = self
            .settings
            .config_dirs
            .iter()
            .map(|d| HookRow {
                dir: d.clone(),
                status: match &self.hook_exe {
                    Some(exe) => hooks::dir_status(d, exe),
                    None => HookStatus::Unreadable("Couldn't locate the Clawdmeter executable.".into()),
                },
            })
            .collect();
        self.autostart_on = autostart::is_enabled(&self.paths.home, LaunchMode::Tray);
        self.autostart_stale = self
            .launch_exe
            .as_ref()
            .filter(|want| autostart::is_stale(&self.paths.home, LaunchMode::Tray, want))
            .map(|_| autostart::entry_exe(&self.paths.home, LaunchMode::Tray));
        self.legacy = autostart::legacy_entry(&self.paths.home);
        self.snap = live_status(&self.paths);
    }

    /// Watch the OS's appearance while the Device page (the theme picker)
    /// shows; stop when it doesn't.
    fn sync_appearance(&mut self) {
        if self.follow_os && self.visible && self.page == Page::Device {
            // A new watch has no answer yet: keep the last one until it does.
            if let Some(a) = self.appearance_watch.get_or_insert_with(AppearanceWatch::spawn).known() {
                self.appearance = a;
            }
        } else {
            self.appearance_watch = None;
        }
    }

    fn tick(&mut self, cx: &mut Context<Self>) {
        self.ticks += 1;
        self.snap = live_status(&self.paths);
        self.sync_appearance();
        // Pick up hand edits and other windows' changes every few seconds,
        // but never under an open diff preview.
        if self.ticks.is_multiple_of(6) && self.preview.is_none() {
            self.reload();
        }
        // A disconnected board must not override the current Bluetooth profile.
        // Only check on Device so this never competes with Flash for the port.
        let on_device = self.visible && self.page == Page::Device;
        if self.usb && on_device && self.ticks.is_multiple_of(4) && !self.device.probing && !self.device.busy {
            let ports = device::list_ports();
            if self.device.port.as_ref().is_some_and(|port| !ports.contains(port)) {
                self.device = DeviceState::default();
            }
            if self.device.port.is_none() && !ports.is_empty() {
                self.probe_device(cx);
            }
        }
        cx.notify();
    }

    /// Change settings: re-read the file, apply the change, write only the
    /// keys whose value differs.
    fn save(&mut self, change: impl FnOnce(&mut Settings, &mut ConfigFile)) {
        // Any other control changed: the shortcut recorder stops listening,
        // since clicking it doesn't take its focus.
        self.stop_recording();
        let path = self.paths.config_file.clone();
        match write_settings(&self.paths, change) {
            Ok(()) => self.notice = None,
            Err(e) => self.notice = Some((Tone::Bad, errors::save_failed("settings", &path, &self.paths.home, &e))),
        }
        self.reload();
    }

    fn probe_device(&mut self, cx: &mut Context<Self>) {
        self.device.probing = true;
        run_blocking(
            cx,
            || {
                let port = device::list_ports().into_iter().next();
                let Some(port) = port else { return (None, None) };
                let info = device::probe_info(&port.path, Duration::from_millis(1500)).ok().flatten();
                (Some(port), info)
            },
            |v, (port, info), _| {
                v.device.probing = false;
                v.device.port = port;
                if let Some(i) = &info {
                    let rec = FirmwareRecord::over_usb(&v.paths, i.env.clone(), i.ver.clone());
                    let _ = ipc::save_firmware_record(&v.paths, &rec);
                }
                v.device.info = info;
            },
        );
    }

    /// Clear every Bluetooth bond on the board (firmware `unpair`), so it
    /// can pair with this or another computer again.
    fn unpair(&mut self, cx: &mut Context<Self>) {
        let Some(port) = self.device.port.clone() else { return };
        self.device.busy = true;
        self.device.unpair = None;
        run_blocking(
            cx,
            move || device::query_json(&port.path, "unpair", "unpair", Duration::from_millis(1500)),
            |v, r, _| {
                v.device.busy = false;
                v.device.unpair = Some(match r {
                    Ok(Some(_)) => (
                        Tone::Ok,
                        "The board's pairing is cleared. Remove Clawdmeter from this computer's Bluetooth settings, \
                         then pair it again."
                            .into(),
                    ),
                    Ok(None) => (
                        Tone::Bad,
                        "No response from the device. Reconnect USB or update the firmware, then try again.".into(),
                    ),
                    Err(e) => (Tone::Bad, e.to_string()),
                });
            },
        );
    }

    fn add_account(&mut self, cx: &mut Context<Self>) {
        let rx = cx.prompt_for_paths(PathPromptOptions {
            files: false,
            directories: true,
            multiple: false,
            prompt: Some("Add Claude Code or Codex account folder".into()),
        });
        cx.spawn(async move |this, cx| {
            if let Ok(Ok(Some(paths))) = rx.await {
                let _ = this.update(cx, |v, cx| {
                    for p in paths {
                        if v.settings.config_dirs.contains(&p) || v.settings.codex_dirs.contains(&p) {
                            continue;
                        }
                        // A Codex home holds auth.json; anything else is a
                        // Claude config dir.
                        if clawdmeter_core::codex::is_codex_dir(&p) {
                            v.save(|s, _| s.codex_dirs.push(p));
                        } else {
                            v.save(|s, _| s.config_dirs.push(p));
                        }
                    }
                    cx.notify();
                });
            }
        })
        .detach();
    }

    /// The binary to set the hooks (`hooks`) or the login entry up with,
    /// or why not.
    fn launchable(&self, hooks: bool) -> Result<PathBuf, String> {
        let missing = || "Couldn't locate the Clawdmeter executable.".to_owned();
        let exe = self.launch_exe.clone().ok_or_else(missing)?;
        if let Some(u) = clawdmeter_core::launch::unstable(&exe) {
            return Err(format!("Clawdmeter is running from {}. {}", u.location_noun(), u.advice()));
        }
        if hooks {
            self.hook_exe.clone().ok_or_else(missing)
        } else {
            Ok(exe)
        }
    }

    fn plan_hooks(&mut self, action: HookAction, dirs: Vec<PathBuf>) {
        self.hook_msg = None;
        let exe = match (action, self.launchable(true)) {
            (_, Ok(exe)) => exe,
            (HookAction::Install, Err(why)) => {
                self.hook_msg = Some((Tone::Bad, why));
                return;
            }
            // Removing doesn't write a path.
            (HookAction::Remove, Err(_)) => match self.hook_exe.clone() {
                Some(exe) => exe,
                None => return,
            },
        };
        let mut plans = Vec::new();
        for d in dirs {
            let plan = match action {
                HookAction::Install => hooks::plan_install(&d, &exe),
                HookAction::Remove => hooks::plan_uninstall(&d),
            };
            match plan {
                Ok(p) if p.changes() => plans.push(p),
                Ok(_) => {}
                Err(e) => {
                    let f = tilde(&d.join("settings.json").display().to_string(), &self.paths.home);
                    self.hook_msg = Some((Tone::Bad, format!("{f}: {e}")));
                    return;
                }
            }
        }
        if plans.is_empty() {
            self.hook_msg = Some((Tone::Ok, "No changes needed.".into()));
        } else {
            self.preview = Some(HookPreview { action, plans });
        }
    }

    fn apply_hooks(&mut self) {
        let Some(p) = self.preview.take() else { return };
        let mut done = 0;
        for plan in &p.plans {
            if let Err(e) = plan.apply() {
                // Files are written one by one: say which ones made it.
                let what = tilde(&plan.path.display().to_string(), &self.paths.home);
                let saved = match done {
                    0 => String::new(),
                    1 => " 1 other file was already saved.".into(),
                    n => format!(" {n} other files were already saved."),
                };
                self.hook_msg = Some((Tone::Bad, format!("Couldn't write {what}. {e}{saved}")));
                self.reload();
                return;
            }
            done += 1;
        }
        let accounts = if done == 1 { "1 account".to_string() } else { format!("{done} accounts") };
        self.hook_msg = Some((
            Tone::Ok,
            match p.action {
                HookAction::Install => {
                    format!("Hooks installed in {accounts}. Your original settings are kept in settings.json.bak.")
                }
                HookAction::Remove => {
                    format!("Hooks removed from {accounts}. Your original settings are kept in settings.json.bak.")
                }
            },
        ));
        self.reload();
    }

    fn send_test_alert(&mut self, cx: &mut Context<Self>) {
        let path = self.paths.attention_file();
        let body = serde_json::json!({"m": "Clawdmeter test alert", "s": clawdmeter_core::attention::TEST_SESSION});
        let written =
            std::fs::create_dir_all(&self.paths.state_dir).and_then(|_| std::fs::write(&path, body.to_string()));
        self.test_alert = Some(match written {
            Ok(()) if self.snap.is_none() => Err("Clawdmeter isn't running.".into()),
            Ok(()) => Ok(()),
            Err(e) => Err(format!("Couldn't send it. {}", errors::io_message(&e))),
        });
        self.test_alert_seq += 1;
        let seq = self.test_alert_seq;
        let hold = if self.test_alert == Some(Ok(())) { TEST_ALERT_SENT } else { TEST_ALERT_FAILED };
        cx.spawn(async move |this, cx| {
            cx.background_executor().timer(hold).await;
            let _ = this.update(cx, |v, cx| {
                if v.test_alert_seq == seq {
                    v.test_alert = None;
                    cx.notify();
                }
            });
        })
        .detach();
    }

    // ---------------------------------------------------------------- panes

    /// Display orientation, on boards whose firmware turns the picture
    /// (`BoardInfo::orientation`): only what that board supports. Auto
    /// follows its motion sensor (or, on the AMOLED 1.32, its BOOT button,
    /// named as such); a fixed choice applies at once, portrait or landscape
    /// alike, with no restart. Nothing is sent until a choice is made, and
    /// until then nothing shows as chosen.
    fn rotation_field(&mut self, t: &Theme, b: &BoardInfo, cx: &mut Context<Self>) -> impl IntoElement {
        let o = b.orientation;
        let chosen = self.settings.rotation;
        let unsupported = chosen.is_some_and(|r| !o.supports(r));
        // Only a choice this board takes is current. With none (never set,
        // or one it can't show) the board keeps what it has, which the app
        // doesn't know: nothing is highlighted and every option is a click.
        let current = chosen.filter(|r| o.supports(*r));
        let auto_label = match o.auto {
            AutoSource::Button => "BOOT button",
            _ => "Auto",
        };
        let mut help = match current {
            Some(Rotation::Auto) => match o.auto {
                AutoSource::Button => "Each press of BOOT turns it a quarter turn.".to_owned(),
                _ => "Turns with the board, using its motion sensor.".to_owned(),
            },
            Some(Rotation::Fixed(q)) => format!("{}. Applies right away.", turn_name(b, q)),
            None => "Not set here: the board keeps its own. A choice applies right away.".to_owned(),
        };
        if unsupported {
            help = "The saved orientation isn't available on this board, so it keeps its own. \
                    A choice applies right away."
                .to_owned();
        }
        let fixed_turn = match current {
            Some(Rotation::Fixed(q)) => Some(q),
            _ => None,
        };
        let choices: Vec<u8> = o.turns_cw().collect();
        let me = cx.entity().downgrade();
        let save = move |r: Rotation, cx: &mut App| {
            let _ = me.update(cx, |v, cx| {
                v.save(|s, _| s.rotation = Some(r));
                cx.notify();
            });
        };
        let control = div().flex().items_center().gap(px(10.));
        // Boards without Auto need a first choice even before a turn is saved.
        if o.auto == AutoSource::None && choices.len() >= 2 {
            let names: Vec<(Option<Rotation>, String)> = choices
                .iter()
                .map(|&q| {
                    let label = if choices.len() == 2 && !diy::is_custom(b.env) {
                        turn_name(b, q)
                    } else {
                        format!("{}°", u32::from(q) * 90)
                    };
                    (Some(Rotation::Fixed(q)), label)
                })
                .collect();
            let opts: Vec<(Option<Rotation>, &str)> = names.iter().map(|(r, n)| (*r, n.as_str())).collect();
            let save = save.clone();
            let pick = segmented(t, "rotation-pick", &opts, &current, true, move |r, _, cx| {
                if let Some(r) = r {
                    save(r, cx);
                }
            });
            return field(t, "Display orientation", help, control.child(pick));
        }
        let save2 = save.clone();
        let next = fixed_turn.map(|q| o.next_turn(q));
        let turn = icon_button(
            t,
            "rotation-turn",
            "rotate-cw",
            "Turn a quarter turn",
            next.is_some(),
            false,
            move |_, _, cx| {
                if let Some(n) = next {
                    save2(Rotation::Fixed(n), cx);
                }
            },
        );
        let mut control =
            control.child(div().size(px(30.)).when(fixed_turn.is_some() && choices.len() > 1, |d| d.child(turn)));
        if o.auto != AutoSource::None {
            let mode_now = current.map(|r| matches!(r, Rotation::Fixed(_)));
            let first = choices.first().copied().unwrap_or(0);
            let mode = segmented(
                t,
                "rotation-mode",
                &[(Some(false), auto_label), (Some(true), "Fixed")],
                &mode_now,
                true,
                move |f, _, cx| {
                    if let Some(f) = f.filter(|f| Some(*f) != mode_now) {
                        save(if f { Rotation::Fixed(first) } else { Rotation::Auto }, cx);
                    }
                },
            );
            control = control.child(mode);
        }
        field(t, "Display orientation", help, control)
    }

    /// Whether to offer Voxel World: the connected board's INFO says it can
    /// draw it or, with none connected, the last board seen said so.
    fn can_voxel(&self, rec: Option<&FirmwareRecord>) -> bool {
        let live = self.snap.as_ref().filter(|s| s.link == "connected").and_then(|s| s.device_voxel);
        live.unwrap_or_else(|| rec.is_some_and(|r| r.voxel))
    }

    fn device_pane(&mut self, t: &Theme, cx: &mut Context<Self>) -> gpui::Div {
        let snap = self.snap.clone();
        let rec = ipc::load_firmware_record(&self.paths);
        // What the board says right now: over USB, else over Bluetooth (its
        // INFO characteristic); else the last record.
        let live = snap.as_ref().filter(|s| s.link == "connected" && s.device_env.is_some());
        let env = self
            .device
            .info
            .as_ref()
            .map(|i| i.env.clone())
            .or_else(|| live.and_then(|s| s.device_env.clone()))
            .or_else(|| rec.as_ref().map(|r| r.env.clone()));
        let ver = self
            .device
            .info
            .as_ref()
            .map(|i| i.ver.clone())
            .or_else(|| live.and_then(|s| s.device_ver.clone()))
            .or_else(|| rec.as_ref().map(|r| r.ver.clone()))
            .or_else(|| snap.as_ref().and_then(|s| s.device_firmware.clone()));
        let board = env.as_deref().and_then(boards::board);
        let custom = env.as_deref().is_some_and(diy::is_custom);
        let over_bluetooth = !custom && live.is_some_and(|s| s.device_env == env && s.device_ota == Some(true));
        let needs_setup = self.device.info.as_ref().is_some_and(|i| custom && i.link == "setup");
        let name: SharedString = match (board, &env) {
            (Some(b), _) => b.name.into(),
            (None, Some(e)) => e.clone().into(),
            (None, None) => "Board not identified".into(),
        };
        // Without a live answer (USB or Bluetooth), the identity is what was
        // last seen.
        let cached = self.device.info.is_none() && live.is_none() && env.is_some();
        let detail: Option<SharedString> = match (board, cached) {
            (Some(b), true) => Some(format!("{} · last detected", b.product).into()),
            (Some(b), false) => Some(b.product.into()),
            (None, true) => Some("Last detected".into()),
            (None, false) => None,
        };
        let update = snap.as_ref().and_then(|s| s.update_for(ver.as_deref()).map(str::to_owned));
        // Looking for the board: "Searching" counts up its dots, as on the
        // Overview.
        let (link_tone, link, searching): (Tone, SharedString, bool) = match snap.as_ref() {
            None => (Tone::Plain, "Clawdmeter isn't running".into(), false),
            Some(s) => match s.link.as_str() {
                "connected" => (Tone::Ok, "Bluetooth connected".into(), false),
                "no_adapter" => (Tone::Bad, "Bluetooth unavailable".into(), false),
                "connecting" => (Tone::Accent, "Connecting…".into(), false),
                _ => (Tone::Plain, "Searching".into(), true),
            },
        };
        let link = div().flex().child(link).when(searching, |d| d.child(self.dots.clone()));
        let usb: SharedString = match (&self.device.port, self.device.probing) {
            (_, true) => "Checking USB…".into(),
            (Some(p), _) => format!("USB: {}", p.path).into(),
            (None, _) if custom => "Choose the USB port in Flash to change wiring.".into(),
            (None, _) if board.is_none() => "Connect USB to identify the board.".into(),
            (None, _) => "USB not connected".into(),
        };
        let firmware: SharedString = match (&ver, &update) {
            (Some(v), Some(u)) => {
                format!("Firmware v{} · v{} available", v.trim_start_matches('v'), u.trim_start_matches('v')).into()
            }
            (Some(v), None) => format!("Firmware v{}", v.trim_start_matches('v')).into(),
            (None, _) => "Firmware version unknown".into(),
        };
        let art = div().flex().flex_shrink_0().items_center().justify_center().size(px(150.)).child(match board {
            Some(b) => img(b.illustration()).size(px(150.)).into_any_element(),
            None => super::widgets::clawd(4.).into_any_element(),
        });
        let (label, kind) = match &update {
            Some(_) => ("Update firmware", ButtonKind::Primary),
            None => ("Flash firmware…", ButtonKind::Normal),
        };
        let card = card(t).flex_row().items_center().gap(px(20.)).p(px(20.)).child(art).child(
            div()
                .flex()
                .flex_col()
                .flex_1()
                .min_w_0()
                .gap(px(8.))
                .child(
                    div()
                        .flex()
                        .flex_col()
                        .gap(px(2.))
                        .child(div().font_family(FONT_DISPLAY).text_size(px(20.)).child(name))
                        .when_some(detail, |d, x| d.child(div().text_size(px(12.5)).text_color(t.mute).child(x))),
                )
                .child(
                    div()
                        .flex()
                        .flex_wrap()
                        .gap(px(6.))
                        .child(pill(t, link, link_tone))
                        .when(over_bluetooth, |d| d.child(pill(t, "Updates over Bluetooth", Tone::Plain))),
                )
                .child(div().text_size(px(13.)).text_color(t.dim).child(firmware))
                .child(div().text_size(px(13.)).text_color(t.mute).child(usb))
                .child(div().flex().pt(px(4.)).child(button(
                    t,
                    "update-now",
                    label,
                    kind,
                    true,
                    cx.listener(|_, _, _, cx| cx.emit(Navigate(Page::Flash))),
                ))),
        );
        let mut pane = div()
            .flex()
            .flex_col()
            .gap(px(6.))
            .child(heading(t, "Device"))
            .child(div().pt(px(8.)).pb(px(10.)).child(card));

        let me = cx.entity().downgrade();
        pane = pane.child(field(
            t,
            "Clock",
            "Replaces the Usage title with a clock. Auto follows this computer's time format.",
            segmented(
                t,
                "clock",
                &[
                    (ClockMode::Off, "Off"),
                    (ClockMode::Auto, "Auto"),
                    (ClockMode::H12, "12 h"),
                    (ClockMode::H24, "24 h"),
                ],
                &self.settings.clock,
                true,
                move |m, _, cx| {
                    let _ = me.update(cx, |v, cx| {
                        v.save(|s, _| s.clock = m);
                        cx.notify();
                    });
                },
            ),
        ));
        let me = cx.entity().downgrade();
        pane = pane.child(field(
            t,
            "Reset time",
            "How the meters say when usage resets: in 4h 16m, at 4:40pm, or both. On a narrow board \
             a line shows the time alone, or the countdown where even that doesn't fit.",
            segmented(
                t,
                "reset-time",
                &ResetTime::ALL.map(|r| (r, reset_time_label(r))),
                &self.settings.reset_time,
                true,
                move |r, _, cx| {
                    let _ = me.update(cx, |v, cx| {
                        v.save(|s, _| s.reset_time = r);
                        cx.notify();
                    });
                },
            ),
        ));
        let me = cx.entity().downgrade();
        let level = self.settings.liveliness;
        pane = pane.child(field_stacked(
            t,
            "Animation silliness",
            "How lively Clawd is",
            div()
                .w_full()
                .flex()
                .flex_col()
                .items_center()
                .gap(px(10.))
                .child(stepped_slider(
                    t,
                    "liveliness",
                    LIVELINESS_MAX,
                    level,
                    &[(1, "No-nonsense"), (3, "Some-nonsense"), (5, "All-nonsense")],
                    true,
                    move |level, _, cx| {
                        let _ = me.update(cx, |v, cx| {
                            v.save(|s, _| s.liveliness = level);
                            cx.notify();
                        });
                    },
                ))
                .child(
                    div()
                        .debug_selector(move || format!("liveliness-info-{level}"))
                        .text_size(px(13.))
                        .text_color(t.dim)
                        .text_center()
                        .child(liveliness_info(level)),
                ),
        ));
        if self.can_voxel(rec.as_ref()) {
            let on = self.settings.voxel_world;
            self.voxel.update(cx, |v, _| v.follow(on));
            pane = pane.child(self.voxel.clone());
            if on {
                let me = cx.entity().downgrade();
                pane = pane.child(field(
                    t,
                    "Weather",
                    "Over Clawd's home in Voxel World. With Random it snows now and then from December to February, \
                     and Christmas is white. Snow keeps it white all year.",
                    segmented(
                        t,
                        "voxel-weather",
                        &VoxelWeather::ALL.map(|w| (w, voxel_weather_label(w))),
                        &self.settings.voxel_weather,
                        true,
                        move |w, _, cx| {
                            let _ = me.update(cx, |v, cx| {
                                v.save(|s, _| s.voxel_weather = w);
                                cx.notify();
                            });
                        },
                    ),
                ));
            }
        }
        let me = cx.entity().downgrade();
        pane = pane.child(field(
            t,
            "Attention animation",
            "How long Clawd points and waves when Claude needs you. The alert stays up either way.",
            segmented(
                t,
                "attention-anim",
                &AttentionAnim::ALL.map(|a| (a, attention_anim_label(a))),
                &self.settings.attention_anim,
                true,
                move |a, _, cx| {
                    let _ = me.update(cx, |v, cx| {
                        v.save(|s, _| s.attention_anim = a);
                        cx.notify();
                    });
                },
            ),
        ));
        let me = cx.entity().downgrade();
        pane = pane.child(field(
            t,
            "Screensaver",
            "How long the device sits quiet before Clawd's face covers the meters. Off keeps the meters up.",
            segmented(
                t,
                "screensaver",
                &ScreensaverAfter::ALL.map(|a| (a, screensaver_label(a))),
                &self.settings.screensaver,
                true,
                move |a, _, cx| {
                    let _ = me.update(cx, |v, cx| {
                        v.save(|s, _| s.screensaver = a);
                        cx.notify();
                    });
                },
            ),
        ));
        let me = cx.entity().downgrade();
        let tap = self.settings.tap_face;
        pane = pane.child(field(
            t,
            "Face on tap",
            "Tapping the meters brings Clawd's face up for a few minutes. Off, a tap leaves the meters as they are.",
            toggle(t, "tap-face", tap, true, move |_, _, cx| {
                let _ = me.update(cx, |v, cx| {
                    v.save(|s, _| s.tap_face = !tap);
                    cx.notify();
                });
            }),
        ));
        let me = cx.entity().downgrade();
        pane = pane.child(field(
            t,
            "Display sleep",
            "Darkens the panel while plugged in: through quiet hours, or while the Bluetooth link to the computer \
             is down. A touch or a button lights it for a moment.",
            segmented(
                t,
                "display-sleep",
                &DisplaySleep::ALL.map(|d| (d, display_sleep_label(d))),
                &self.settings.display_sleep,
                true,
                move |d, _, cx| {
                    let _ = me.update(cx, |v, cx| {
                        v.save(|s, _| s.display_sleep = d);
                        cx.notify();
                    });
                },
            ),
        ));
        if self.settings.display_sleep == DisplaySleep::QuietHours {
            pane = pane
                .child(field(
                    t,
                    "Quiet from",
                    "The panel goes dark and the chimes silent at this time every day, whatever the computer is doing. \
                     Type the hour and the minute, or step them with the arrows.",
                    self.time_field(t, QuietEnd::From, cx),
                ))
                .child(field(
                    t,
                    "Quiet until",
                    "When it lights up again. The same time as above means never quiet.",
                    self.time_field(t, QuietEnd::To, cx),
                ));
        }
        let me = cx.entity().downgrade();
        let pace = self.settings.pace_marker;
        pane = pane.child(field(
            t,
            "Pace marker",
            "Marks how far into the session and the week you are. Bars turn amber when usage is ahead of it.",
            toggle(t, "pace-marker", pace, true, move |_, _, cx| {
                let _ = me.update(cx, |v, cx| {
                    v.save(|s, _| s.pace_marker = !pace);
                    cx.notify();
                });
            }),
        ));
        if let Some(mut b) = board.copied() {
            if custom {
                // Only the live profile identifies the panel. Keep its revision
                // paired with the same USB or Bluetooth report as the env.
                let rev = self
                    .device
                    .info
                    .as_ref()
                    .map(|i| i.rev.as_str())
                    .or_else(|| live.and_then(|s| s.device_rev.as_deref()));
                let profile = rev.and_then(|rev| diy::Profile::from_revision(b.env, rev));
                b.orientation = boards::Orientation::fixed(profile.map_or(0, |p| p.panel.turns()));
            }
            if b.orientation.any() {
                pane = pane.child(self.rotation_field(t, &b, cx));
            }
        }
        let world = self.settings.voxel_world && self.can_voxel(rec.as_ref());
        if let Some(buttons) = self.buttons_field(t, board, world, cx) {
            pane = pane.child(buttons);
        }
        pane = pane.child(self.colors_field(t, cx));
        let (me1, me2) = (cx.entity().downgrade(), cx.entity().downgrade());
        let (alert, reset) = (self.settings.alert_chime, self.settings.reset_chime);
        pane = pane
            .child(field(
                t,
                "Alert chime",
                "Chimes when Claude needs you, on boards with a speaker or buzzer.",
                toggle(t, "alert-chime", alert, true, move |_, _, cx| {
                    let _ = me1.update(cx, |v, cx| {
                        v.save(|s, _| s.alert_chime = !alert);
                        cx.notify();
                    });
                }),
            ))
            .child(field(
                t,
                "Session reset chime",
                "Chimes when your session usage resets, on boards with a speaker or buzzer. \
                 On accounts with no 5-hour limit, that's the weekly usage.",
                toggle(t, "reset-chime", reset, true, move |_, _, cx| {
                    let _ = me2.update(cx, |v, cx| {
                        v.save(|s, _| s.reset_chime = !reset);
                        cx.notify();
                    });
                }),
            ));
        let me = cx.entity().downgrade();
        let on = self.settings.update_check;
        pane = pane.child(field(
            t,
            "Check for updates",
            "Checks GitHub every 6 hours. Firmware updates appear here and in the tray, app updates in the sidebar.",
            toggle(t, "update-check", on, true, move |_, _, cx| {
                let _ = me.update(cx, |v, cx| {
                    v.save(|s, _| s.update_check = !on);
                    cx.notify();
                });
            }),
        ));
        let p = self.paths.clone();
        pane = pane.child(field(
            t,
            "Clear saved device",
            "Clears the app's saved address and searches for a paired Clawdmeter. Bluetooth pairing stays in place.",
            button(t, "forget", "Clear", ButtonKind::Small, true, move |_, _, _| command(&p, AppCommand::Forget)),
        ));
        let on_usb = self.device.port.is_some();
        let me = cx.entity().downgrade();
        pane = pane.child(field(
            t,
            "Clear the board's pairing",
            if needs_setup {
                "Finish display setup in Flash before clearing the board’s pairing."
            } else if !on_usb && custom {
                "Hold BOOT for 3 seconds and release to clear the board’s pairing."
            } else if on_usb {
                "Makes the board forget every computer it was paired with, so it can pair again."
            } else {
                "Makes the board forget every computer it was paired with. Connect USB to use this."
            },
            button(
                t,
                "unpair",
                "Clear pairing",
                ButtonKind::Small,
                on_usb && !needs_setup && !self.device.busy,
                move |_, _, cx| {
                    let _ = me.update(cx, |v, cx| v.unpair(cx));
                },
            ),
        ));
        if let Some((tone, msg)) = &self.device.unpair {
            pane = pane.child(notice(t, *tone, msg.clone()));
        }
        pane
    }

    /// The board's colours: a card per preset, each a small preview in its
    /// own colours, with each OS-following theme (System, Solarized) just
    /// before its dark preset, half dark and half light; then Custom +, which
    /// opens a chip per colour; the chosen chip opens a grid of swatches to
    /// pick from.
    fn colors_field(&self, t: &Theme, cx: &mut Context<Self>) -> impl IntoElement {
        let theme = self.settings.theme;
        let mut cards = div().w_full().flex().flex_wrap().items_start().gap(px(8.));
        let choices = PRESETS.iter().flat_map(|p| {
            let follow = FOLLOWING.iter().copied().filter(move |f| std::ptr::eq(f.dark, p));
            follow.map(|f| (f.id, f.name, DeviceTheme::Follow(f), follow_board(t, f))).chain(std::iter::once((
                p.id,
                p.name,
                DeviceTheme::Preset(p),
                theme_board(t, &p.colors),
            )))
        });
        for (id, name, choice, board) in choices {
            let me = cx.entity().downgrade();
            cards = cards.child(theme_card(t, id, name, board, theme == choice).on_click(move |_, window, cx| {
                window.blur(); // the hex field shows the new colour
                let _ = me.update(cx, |v, cx| {
                    v.color_pick = None;
                    v.save(|s, cfg| {
                        s.theme = choice;
                        // An old `theme = clawd` already reads as System; clear it too.
                        if choice == DeviceTheme::default() {
                            cfg.remove("theme");
                        }
                    });
                    cx.notify();
                });
            }));
        }
        // Custom starts from the theme on screen until it has colours of its own.
        let on = theme == DeviceTheme::Custom;
        let me = cx.entity().downgrade();
        let appearance = self.appearance;
        let preview = self.settings.custom_colors.unwrap_or_else(|| self.settings.colors(appearance));
        cards = cards.child(
            theme_card(t, "custom", if on { "Custom" } else { "Custom +" }, theme_board(t, &preview), on).on_click(
                move |_, window, cx| {
                    window.blur(); // the hex field shows the new colour
                    let _ = me.update(cx, |v, cx| {
                        v.save(|s, _| s.choose_custom(appearance));
                        cx.notify();
                    });
                },
            ),
        );
        let mut body = div().w_full().flex().flex_col().gap(px(10.)).child(cards);
        if on {
            body = body.child(self.custom_colors(t, cx));
        }
        field_stacked(
            t,
            "Colors",
            "The board's colors, Clawd's included. System theme switches between Dark and Light with this \
             computer's light or dark mode, Solarized between Solarized Dark and Light. Pick a theme, or \
             Custom + to choose each color yourself (the first time, it starts from the theme you're on). The \
             board repaints with the app's next update, within seconds while usage is current.",
            body,
        )
    }

    /// Custom: a chip per colour; the chosen one opens a grid of swatches.
    fn custom_colors(&self, t: &Theme, cx: &mut Context<Self>) -> impl IntoElement {
        let colors = self.settings.custom_colors.unwrap_or_default();
        let pick = self.color_pick;
        let mut chips = div().w_full().flex().flex_wrap().gap(px(6.));
        for tok in ColorToken::ALL {
            let me = cx.entity().downgrade();
            let on = pick == Some(tok);
            chips = chips.child(
                div()
                    .id(tok.key())
                    .debug_selector(move || tok.key().to_owned())
                    .flex()
                    .items_center()
                    .gap(px(8.))
                    .px(px(8.))
                    .py(px(5.))
                    .rounded(px(R_ITEM))
                    .border_1()
                    .border_color(if on { t.text } else { t.line })
                    .when(on, |d| d.bg(t.selected))
                    .cursor_pointer()
                    .hover(|s| s.bg(t.hover))
                    .on_click(move |_, window, cx| {
                        window.blur(); // the hex field shows the new colour
                        let _ = me.update(cx, |v, cx| {
                            v.color_pick = if on { None } else { Some(tok) };
                            v.hex_draft.clear();
                            cx.notify();
                        });
                    })
                    .child(swatch(t, colors.get(tok), 16.))
                    .child(div().text_size(px(13.)).text_color(t.text).child(tok.label()))
                    .child(
                        div()
                            .font_family(FONT_MONO)
                            .text_size(px(11.5))
                            .text_color(t.mute)
                            .child(format!("{:06x}", colors.get(tok))),
                    ),
            );
        }
        let me = cx.entity().downgrade();
        let mut body = div()
            .w_full()
            .flex()
            .flex_col()
            .gap(px(10.))
            .child(caption(t, "Pick a color, then click a swatch or type a hex code such as 647d99."))
            .child(chips);
        if let Some(tok) = pick {
            body = body.child(self.color_grid(t, tok, cx));
        }
        body.child(div().flex().child(button(
            t,
            "colors-reset-all",
            "Reset all colors",
            ButtonKind::Small,
            colors != Palette::default(),
            move |_, window, cx| {
                window.blur(); // the hex field shows the new colour
                let _ = me.update(cx, |v, cx| {
                    v.save(|s, _| s.custom_colors = Some(Palette::default()));
                    cx.notify();
                });
            },
        )))
    }

    /// Swatches for `tok`, its current colour outlined.
    fn color_grid(&self, t: &Theme, tok: ColorToken, cx: &mut Context<Self>) -> impl IntoElement {
        let current = self.settings.custom_colors.unwrap_or_default().get(tok);
        let mut grid = div().flex().flex_col().gap(px(4.));
        for (r, row) in SWATCH_ROWS.iter().enumerate() {
            let mut line = div().flex().flex_wrap().gap(px(4.));
            for (c, &color) in row.iter().enumerate() {
                let me = cx.entity().downgrade();
                let id = format!("swatch-{r}-{c}");
                let sel = id.clone();
                line = line.child(
                    div()
                        .id(SharedString::from(id))
                        .debug_selector(move || sel)
                        .size(px(22.))
                        .rounded(px(5.))
                        .bg(rgb(color))
                        .map(|d| {
                            if color == current {
                                d.border_2().border_color(t.text)
                            } else {
                                d.border_1().border_color(t.line)
                            }
                        })
                        .cursor_pointer()
                        .on_click(move |_, window, cx| {
                            window.blur(); // the hex field shows the new colour
                            let _ = me.update(cx, |v, cx| {
                                v.save(|s, _| s.custom_colors.get_or_insert_default().set(tok, color));
                                cx.notify();
                            });
                        }),
                );
            }
            grid = grid.child(line);
        }
        let me = cx.entity().downgrade();
        card(t)
            .gap(px(10.))
            .child(
                div()
                    .flex()
                    .items_center()
                    .gap(px(10.))
                    .child(swatch(t, current, 22.))
                    .child(div().flex_1().child(subheading(t, tok.label())))
                    .child(self.hex_field(t, current, cx))
                    .child(button(
                        t,
                        "color-default",
                        "Default",
                        ButtonKind::Small,
                        current != tok.default_rgb(),
                        move |_, window, cx| {
                            window.blur(); // the hex field shows the new colour
                            let _ = me.update(cx, |v, cx| {
                                v.save(|s, _| s.custom_colors.get_or_insert_default().set(tok, tok.default_rgb()));
                                cx.notify();
                            });
                        },
                    )),
            )
            .child(grid)
    }

    /// A field for an exact colour: click it, then type or paste six hex
    /// digits (a leading `#` is fine); the sixth one applies it.
    fn hex_field(&self, t: &Theme, current: u32, cx: &mut Context<Self>) -> impl IntoElement {
        let focused = self.hex_focused;
        let (text, color) =
            if focused { (format!("#{}", self.hex_draft), t.text) } else { (format!("#{current:06x}"), t.dim) };
        div()
            .id("color-hex")
            .debug_selector(|| "color-hex".to_owned())
            .track_focus(&self.hex_focus)
            .flex()
            .items_center()
            .w(px(96.))
            .h(px(28.))
            .px(px(8.))
            .rounded(px(R_ITEM))
            .bg(t.surface)
            .border_1()
            .border_color(if focused { t.focus } else { t.line })
            .cursor_text()
            .font_family(FONT_MONO)
            .text_size(px(13.))
            .text_color(color)
            .child(text)
            .when(focused, |d| d.child(div().w(px(1.)).h(px(15.)).bg(t.text)))
            .on_click(cx.listener(|v, _, window, cx| {
                v.hex_draft.clear();
                window.focus(&v.hex_focus);
                cx.notify();
            }))
            .on_key_down(cx.listener(|v, ev: &KeyDownEvent, window, cx| v.hex_key(ev, window, cx)))
    }

    /// One end of the quiet hours: its hour and its minute, a number field
    /// each.
    fn time_field(&self, t: &Theme, end: QuietEnd, cx: &mut Context<Self>) -> impl IntoElement {
        div()
            .flex()
            .items_center()
            .gap(px(4.))
            .child(self.number_field(t, TimeField { end, part: TimePart::Hour }, cx))
            .child(div().text_size(px(13.)).text_color(t.dim).child(":"))
            .child(self.number_field(t, TimeField { end, part: TimePart::Minute }, cx))
    }

    /// The hour or the minute of a time: two typed digits, saved once they
    /// make one, beside arrows that step it (as the Up and Down keys do).
    fn number_field(&self, t: &Theme, field: TimeField, cx: &mut Context<Self>) -> impl IntoElement {
        let focused = self.time_focused == Some(field);
        // Focused, it shows the digits being typed, or its number until
        // there are some (after a click, or a step).
        let text = if focused && !self.time_draft.is_empty() {
            self.time_draft.clone()
        } else {
            format!("{:02}", field.get(self.settings.quiet_hours))
        };
        let color = if focused { t.text } else { t.dim };
        let hover = t.hover;
        let arrow = |up: bool| {
            let id = format!("{}-{}", field.id(), if up { "up" } else { "down" });
            let selector = id.clone();
            div()
                .id(SharedString::from(id))
                .debug_selector(move || selector)
                .flex()
                .items_center()
                .justify_center()
                .w(px(16.))
                .h(px(14.))
                .rounded(px(R_S))
                .cursor_pointer()
                .hover(move |s| s.bg(hover))
                .child(icon(if up { "chevron-up" } else { "chevron-down" }, 12., t.dim))
                .on_click(cx.listener(move |v, _, _, cx| v.step_time(field, up, cx)))
        };
        let input = div()
            .id(field.id())
            .debug_selector(move || field.id().to_owned())
            .track_focus(&self.time_focus[field.index()])
            .flex()
            .items_center()
            .w(px(38.))
            .h(px(28.))
            .px(px(8.))
            .rounded(px(R_ITEM))
            .bg(t.surface)
            .border_1()
            .border_color(if focused { t.focus } else { t.line })
            .cursor_text()
            .font_family(FONT_MONO)
            .text_size(px(13.))
            .text_color(color)
            .child(text)
            .when(focused, |d| d.child(div().w(px(1.)).h(px(15.)).bg(t.text)))
            .on_click(cx.listener(move |v, _, window, cx| {
                v.time_draft.clear();
                window.focus(&v.time_focus[field.index()]);
                cx.notify();
            }))
            .on_key_down(cx.listener(move |v, ev: &KeyDownEvent, window, cx| v.time_key(field, ev, window, cx)));
        div()
            .flex()
            .items_center()
            .gap(px(2.))
            .child(input)
            .child(div().flex().flex_col().child(arrow(true)).child(arrow(false)))
    }

    fn step_time(&mut self, field: TimeField, up: bool, cx: &mut Context<Self>) {
        self.time_draft.clear();
        self.save(|s, _| s.quiet_hours = field.stepped(s.quiet_hours, up));
        cx.notify();
    }

    /// Save the digits typed into `field`, if they make an hour or a minute.
    fn commit_time(&mut self, field: TimeField) {
        let typed = self.time_draft.parse().ok().and_then(|value| field.set(self.settings.quiet_hours, value));
        if let Some(quiet) = typed.filter(|quiet| *quiet != self.settings.quiet_hours) {
            self.save(|s, _| s.quiet_hours = quiet);
        }
    }

    /// A key in a number field: digits (two are saved at once), Backspace,
    /// Up and Down to step it, Enter or Tab to leave with what is typed, and
    /// Escape to leave without it.
    fn time_key(&mut self, field: TimeField, ev: &KeyDownEvent, window: &mut Window, cx: &mut Context<Self>) {
        let k = &ev.keystroke;
        let shortcut = k.modifiers.control || k.modifiers.platform || k.modifiers.alt;
        match k.key.as_str() {
            "backspace" => {
                self.time_draft.pop();
            }
            "enter" | "tab" => {
                self.commit_time(field);
                self.time_draft.clear();
                window.blur();
            }
            "escape" => {
                self.time_draft.clear();
                window.blur();
            }
            "up" => self.step_time(field, true, cx),
            "down" => self.step_time(field, false, cx),
            _ if shortcut => {}
            key => {
                let typed = k.key_char.as_deref().unwrap_or(key);
                let mut chars = typed.chars();
                if let (Some(c), None) = (chars.next(), chars.next()) {
                    if c.is_ascii_digit() {
                        if self.time_draft.len() >= 2 {
                            self.time_draft.clear(); // a new number after a full one
                        }
                        self.time_draft.push(c);
                    }
                }
            }
        }
        if self.time_draft.len() == 2 {
            self.commit_time(field);
        }
        cx.stop_propagation();
        cx.notify();
    }

    /// A key in the hex field: hex digits, Backspace, Escape (leave), Enter
    /// (leave), and paste.
    fn hex_key(&mut self, ev: &KeyDownEvent, window: &mut Window, cx: &mut Context<Self>) {
        let Some(tok) = self.color_pick else { return };
        let k = &ev.keystroke;
        let shortcut = k.modifiers.control || k.modifiers.platform || k.modifiers.alt;
        if k.modifiers.secondary() && k.key == "v" {
            if let Some(text) = cx.read_from_clipboard().and_then(|c| c.text()) {
                if let Some(hex) = pasted_hex(&text) {
                    self.hex_draft = hex;
                }
            }
        } else {
            match k.key.as_str() {
                "backspace" => {
                    self.hex_draft.pop();
                }
                "escape" | "enter" | "tab" => {
                    self.hex_draft.clear();
                    window.blur();
                }
                _ if shortcut => {} // Ctrl+A and the like are not hex digits
                key => {
                    let typed = k.key_char.as_deref().unwrap_or(key);
                    let mut chars = typed.chars();
                    if let (Some(c), None) = (chars.next(), chars.next()) {
                        if c.is_ascii_hexdigit() {
                            if self.hex_draft.len() >= 6 {
                                self.hex_draft.clear(); // a new colour after a full one
                            }
                            self.hex_draft.push(c);
                        }
                    }
                }
            }
        }
        self.hex_draft.make_ascii_lowercase();
        if let Some(rgb) = parse_rgb(&self.hex_draft) {
            if rgb != self.settings.custom_colors.unwrap_or_default().get(tok) {
                self.save(|s, _| s.custom_colors.get_or_insert_default().set(tok, rgb));
            }
        }
        cx.stop_propagation();
        cx.notify();
    }

    /// The Controls field: a keycap per button the board has, in the order
    /// they sit on it, showing what it does. Clicking one opens its editor
    /// underneath. Until the board is known, all three show by their usual
    /// names; a board without buttons the app can remap has no field.
    /// `world`: Voxel World is on, on a board that can draw it.
    fn buttons_field(
        &mut self,
        t: &Theme,
        board: Option<&BoardInfo>,
        world: bool,
        cx: &mut Context<Self>,
    ) -> Option<impl IntoElement> {
        const UNKNOWN: &[(Button, &str)] =
            &[(Button::Primary, "BOOT"), (Button::Secondary, "Button 2"), (Button::Pwr, "PWR")];
        let layout = board.map_or(UNKNOWN, |b| b.buttons);
        if layout.is_empty() {
            return None;
        }
        let open = self.button_open.and_then(|b| layout.iter().find(|(x, _)| *x == b).copied());
        let mut row = div().w_full().flex().gap(px(10.));
        for &(b, name) in layout {
            let on = open.is_some_and(|(x, _)| x == b);
            row = row.child(
                div()
                    .flex()
                    .flex_col()
                    .flex_1()
                    .min_w_0()
                    .max_w(px(220.))
                    .child(self.keycap(t, (b, name), on, world, cx))
                    .when(open.is_some(), |d| d.child(notch(t, on))),
            );
        }
        let mut body = div().w_full().flex().flex_col().child(row);
        if let Some((b, _)) = open {
            body = body.child(self.button_editor(t, b, world, cx));
        }
        Some(field_stacked(t, "Controls", "Remap the keybindings for the buttons", body))
    }

    /// A button drawn as a key: its name on the board, then what it does.
    fn keycap(
        &self,
        t: &Theme,
        (b, name): (Button, &'static str),
        open: bool,
        world: bool,
        cx: &mut Context<Self>,
    ) -> impl IntoElement {
        let id = button_id(b);
        let action = self.settings.buttons[b.index()];
        let listening = self.recording == Some(b);
        let (glyph, label, hint) = match listening {
            true => ("keyboard", "Press keys…".to_owned(), "Recording a shortcut"),
            false => (
                action_icon(action),
                action.label(LabelStyle::current()),
                action_hint(b, action, self.settings.accounts().nth(1).is_some(), world),
            ),
        };
        let label_color = match (listening, action) {
            (true, _) => t.focus,
            (false, ButtonAction::None) => t.dim,
            _ => t.text,
        };
        let mono = !listening && matches!(action, ButtonAction::Chord(_));
        div()
            .id(id)
            .debug_selector(move || id.to_owned())
            .w_full()
            .flex()
            .flex_col()
            .gap(px(8.))
            .px(px(12.))
            .pt(px(10.))
            .pb(px(9.))
            .rounded(px(R_M))
            .border_1()
            .border_b_3()
            .border_color(if open { t.focus } else { t.line })
            .bg(if open { t.selected } else { t.panel })
            .cursor_pointer()
            .when(!open, |d| d.hover(|s| s.bg(t.hover)))
            .on_click(cx.listener(move |v, _, window, cx| {
                v.toggle_editor(b, window);
                cx.notify();
            }))
            .child(
                div()
                    .flex()
                    .items_center()
                    .justify_between()
                    .gap(px(6.))
                    .child(div().min_w_0().truncate().text_size(px(11.5)).text_color(t.mute).child(name.to_uppercase()))
                    .child(icon(
                        if open { "chevron-down" } else { "chevron-right" },
                        14.,
                        if open { t.focus } else { t.mute },
                    )),
            )
            .child(
                div()
                    .flex()
                    .items_center()
                    .gap(px(8.))
                    .min_w_0()
                    .child(icon(glyph, 16., if listening { t.focus } else { t.dim }))
                    .child(
                        div()
                            .min_w_0()
                            .truncate()
                            .text_size(px(15.))
                            .text_color(label_color)
                            .when(mono, |d| d.font_family(FONT_MONO).text_size(px(13.5)))
                            .child(label),
                    ),
            )
            .child(div().truncate().text_size(px(12.)).text_color(t.mute).child(hint))
    }

    /// A button's editor: keys, media keys, the board's own actions and a
    /// recorded shortcut. Picking a choice closes it; a recorded shortcut
    /// keeps it open for its modifiers and hold.
    fn button_editor(&self, t: &Theme, b: Button, world: bool, cx: &mut Context<Self>) -> impl IntoElement {
        let id = button_id(b);
        let action = self.settings.buttons[b.index()];
        let style = LabelStyle::current();
        let me = cx.entity().downgrade();
        let pick = Rc::new(move |a: ButtonAction, cx: &mut gpui::App| {
            let _ = me.update(cx, |v, cx| {
                v.button_open = None;
                v.save(|s, _| s.buttons[b.index()] = a);
                cx.notify();
            });
        });
        let choice = |key: String, a: ButtonAction, label: String| {
            let pick = pick.clone();
            choice_chip(t, key, action_icon(a), label, action == a).on_click(move |_, _, cx| pick(a, cx))
        };
        let chips = || div().flex().flex_wrap().gap(px(6.));
        let mut keys = chips();
        for (i, a) in ButtonAction::KEYS.into_iter().enumerate() {
            keys = keys.child(choice(format!("{id}-key-{i}"), a, a.label(style)));
        }
        let mut media = chips();
        for (i, m) in MediaKey::ALL.into_iter().enumerate() {
            media = media.child(choice(format!("{id}-media-{i}"), ButtonAction::Media(m), m.label().into()));
        }
        // With one account there's no other to show: offered once a second
        // is listed, or while it's what the button does.
        let next_account = self.settings.accounts().nth(1).is_some() || action == ButtonAction::NextAccount;
        let other = chips()
            .child(choice(format!("{id}-brightness"), ButtonAction::Brightness, "Brightness".into()))
            .when(next_account, |d| {
                d.child(choice(format!("{id}-next-account"), ButtonAction::NextAccount, "Next account".into()))
            })
            // The same with Voxel World: only where there is one to go to.
            .when(world || action == ButtonAction::WorldMeters, |d| {
                d.child(choice(format!("{id}-world-meters"), ButtonAction::WorldMeters, "World / meters".into()))
            })
            .child(choice(format!("{id}-nothing"), ButtonAction::None, "Nothing".into()));
        div()
            .w_full()
            .flex()
            .flex_col()
            .gap(px(14.))
            .p(px(16.))
            .rounded(px(R_M))
            .bg(t.panel)
            .child(editor_section(t, "Keys", keys))
            .child(editor_section(t, "Media", media))
            .child(editor_section(t, "Other", other))
            .child(editor_section(t, "Shortcut", self.shortcut_editor(t, b, cx)))
    }

    /// The recorded shortcut (outlined while it's what the button does), a
    /// Record/Cancel button, then the modifier and hold switches once there
    /// is one, for combinations the OS keeps to itself while recording.
    fn shortcut_editor(&self, t: &Theme, b: Button, cx: &mut Context<Self>) -> gpui::Div {
        let id = button_id(b);
        let style = LabelStyle::current();
        let chord = match self.settings.buttons[b.index()] {
            ButtonAction::Chord(c) => Some(c),
            _ => None,
        };
        let recording = self.recording == Some(b);
        let mods = &self.record_mods;
        let (text, color, mono) = match (recording, chord) {
            (true, _) => {
                let mut held = 0;
                for (on, bit) in
                    [(mods.control, MOD_CTRL), (mods.shift, MOD_SHIFT), (mods.alt, MOD_ALT), (mods.platform, MOD_GUI)]
                {
                    if on {
                        held |= bit;
                    }
                }
                let prefix = style.prefix(held);
                match prefix.is_empty() {
                    true => ("Press a shortcut…".to_owned(), t.dim, false),
                    false => (format!("{prefix}…"), t.text, true),
                }
            }
            (false, Some(c)) => (c.label(style), t.text, true),
            (false, None) => ("Record a shortcut".to_owned(), t.mute, false),
        };
        let chosen = chord.is_some() && !recording;
        let mut shown = div()
            .id(SharedString::from(format!("{id}-shortcut")))
            .debug_selector(move || format!("{id}-shortcut"))
            .flex()
            .items_center()
            .gap(px(8.))
            .min_w(px(200.))
            .h(px(28.))
            .px(px(10.))
            .rounded(px(R_ITEM))
            .bg(if chosen { t.selected } else { t.surface })
            .border_1()
            .border_color(if recording || chosen { t.focus } else { t.line })
            .cursor_pointer()
            .text_size(px(13.))
            .text_color(color)
            .child(icon("keyboard", 14., if recording { t.focus } else { t.dim }))
            .child(div().when(mono, |d| d.font_family(FONT_MONO)).child(text))
            .on_click(cx.listener(move |v, _, window, cx| {
                v.start_recording(b, window);
                cx.notify();
            }));
        if recording {
            shown = shown
                .track_focus(&self.record_focus)
                .on_key_down(cx.listener(|v, ev: &KeyDownEvent, window, cx| v.record_key(ev, window, cx)))
                .on_modifiers_changed(cx.listener(|v, ev: &ModifiersChangedEvent, _, cx| {
                    v.record_mods = ev.modifiers;
                    cx.notify();
                }));
        }
        let me = cx.entity().downgrade();
        let action = button(
            t,
            SharedString::from(format!("{id}-record")),
            if recording { "Cancel" } else { "Record" },
            ButtonKind::Small,
            true,
            move |_, window, cx| {
                let _ = me.update(cx, |v, cx| {
                    if recording {
                        v.stop_recording();
                        window.blur();
                    } else {
                        v.start_recording(b, window);
                    }
                    cx.notify();
                });
            },
        );
        let mut recorder = div().flex().items_center().gap(px(8.)).child(shown).child(action);
        if recording {
            // A click anywhere but here stops listening (a click on blank page
            // takes no focus, so the focus check in render can't see it).
            recorder = recorder.on_mouse_down_out(cx.listener(|v, _, window, cx| {
                v.stop_recording();
                window.blur();
                cx.notify();
            }));
        }
        let mut editor = div().flex().flex_col().gap(px(8.)).child(recorder);
        if let Some((_, msg)) = self.record_error.as_ref().filter(|(eb, _)| *eb == b) {
            editor = editor.child(
                div()
                    .debug_selector(move || format!("{id}-error"))
                    .text_size(px(12.5))
                    .text_color(t.bad)
                    .child(msg.clone()),
            );
        }
        let Some(c) = chord else { return editor };
        let mut row = div().flex().flex_wrap().items_center().gap(px(6.));
        for bit in [MOD_CTRL, MOD_SHIFT, MOD_ALT, MOD_GUI] {
            let on = c.mods & bit != 0;
            let me = cx.entity().downgrade();
            row = row.child(
                div()
                    .id(SharedString::from(format!("{id}-mod-{bit}")))
                    .debug_selector(move || format!("{id}-mod-{bit}"))
                    .flex()
                    .items_center()
                    .h(px(28.))
                    .px(px(10.))
                    .rounded(px(R_ITEM))
                    .border_1()
                    .border_color(if on { t.focus } else { t.line })
                    .bg(if on { t.selected } else { t.surface })
                    .text_size(px(13.))
                    .text_color(if on { t.text } else { t.dim })
                    .cursor_pointer()
                    .child(modifier_name(style, bit))
                    .on_click(move |_, _, cx| {
                        let _ = me.update(cx, |v, cx| {
                            v.save(|s, _| {
                                s.buttons[b.index()] = ButtonAction::Chord(KeyChord { mods: c.mods ^ bit, ..c })
                            });
                            cx.notify();
                        });
                    }),
            );
        }
        if b.can_hold() {
            let me = cx.entity().downgrade();
            row = row.child(div().w(px(10.))).child(toggle(
                t,
                SharedString::from(format!("{id}-hold")),
                c.hold,
                true,
                move |_, _, cx| {
                    let _ = me.update(cx, |v, cx| {
                        v.save(|s, _| s.buttons[b.index()] = ButtonAction::Chord(KeyChord { hold: !c.hold, ..c }));
                        cx.notify();
                    });
                },
            ));
            row = row.child(div().text_size(px(13.)).text_color(t.dim).child("Hold while pressed"));
        }
        editor.child(row)
    }

    /// A keycap click: open its editor, or close it if it's open.
    fn toggle_editor(&mut self, b: Button, window: &mut Window) {
        if self.recording.is_some() {
            self.stop_recording();
            window.blur();
        }
        self.button_open = if self.button_open == Some(b) { None } else { Some(b) };
    }

    fn start_recording(&mut self, b: Button, window: &mut Window) {
        self.recording = Some(b);
        self.record_error = None;
        self.record_mods = Modifiers::default();
        self.record_focused = false;
        window.focus(&self.record_focus);
    }

    fn stop_recording(&mut self) {
        self.recording = None;
        self.record_error = None;
    }

    /// A key while recording: the first one that maps to a HID key, with
    /// the modifiers held, becomes the button's shortcut (keeping its hold
    /// setting). Escape is recorded like any other key.
    fn record_key(&mut self, ev: &KeyDownEvent, window: &mut Window, cx: &mut Context<Self>) {
        let Some(b) = self.recording else { return };
        let m = &ev.keystroke.modifiers;
        match KeyChord::from_keystroke(&ev.keystroke.key, m.control, m.alt, m.shift, m.platform) {
            Ok(mut chord) => {
                chord.hold = matches!(self.settings.buttons[b.index()], ButtonAction::Chord(c) if c.hold);
                self.stop_recording();
                window.blur();
                self.save(|s, _| s.buttons[b.index()] = ButtonAction::Chord(chord));
            }
            Err(Unmappable(msg)) => self.record_error = Some((b, msg)),
        }
        cx.stop_propagation();
        cx.notify();
    }

    fn accounts_pane(&mut self, t: &Theme, cx: &mut Context<Self>) -> gpui::Div {
        let me = cx.entity().downgrade();
        let mut pane = div()
            .flex()
            .flex_col()
            .gap(px(14.))
            .child(div().flex().items_center().justify_between().child(heading(t, "Accounts")).child(button(
                t,
                "add-dir",
                "Add account folder…",
                ButtonKind::Small,
                true,
                move |_, _, cx| {
                    let _ = me.update(cx, |v, cx| v.add_account(cx));
                },
            )))
            .child(para(
                t,
                "The default Claude Code folder is ~/.claude. Add a config folder for each other account you want \
                 to monitor. The device follows the account whose usage increased most recently (weekly usage, on \
                 accounts with no 5-hour limit), unless you pick one at the top of the Overview.",
            ))
            .child(caption(
                t,
                "Codex accounts are a trial. ~/.codex is found on its own; add other Codex folders (the ones with an \
                 auth.json) the same way.",
            ))
            .when_some(self.snap.as_ref(), |d, snap| {
                d.child(caption(
                    t,
                    match &snap.claude {
                        Some(c) => {
                            format!("Usage is read with {}.", crate::claude_label(Path::new(c), &self.paths.home))
                        }
                        None => "Claude Code not found, usage updates every 12 min.".to_owned(),
                    },
                ))
            });
        let active = self.snap.as_ref().and_then(|s| s.account.clone());
        let errors: Vec<ipc::AccountError> = self.snap.as_ref().map(|s| s.errors.clone()).unwrap_or_default();
        // The last Claude folder can't be removed; Codex folders always can.
        let only_one = self.settings.config_dirs.len() <= 1;
        let mut list = div().flex().flex_col().rounded(px(R_M)).border_1().border_color(t.line);
        let rows = self.settings.config_dirs.iter().map(|d| (d.clone(), false));
        let rows: Vec<(PathBuf, bool)> =
            rows.chain(self.settings.codex_dirs.iter().map(|d| (d.clone(), true))).collect();
        for (i, (d, codex)) in rows.into_iter().enumerate() {
            let ds = d.display().to_string();
            let err = errors.iter().find(|e| e.dir == ds).cloned();
            let is_active = active.as_deref() == Some(ds.as_str());
            let (meta, chip) = match (&err, is_active) {
                // Transient errors retry on their own; the rest need the user.
                (Some(e), _) if e.retrying => (e.message.clone(), Some(pill(t, "Retrying", Tone::Warn))),
                (Some(e), _) => (e.message.clone(), Some(pill(t, "Needs attention", Tone::Bad))),
                (None, true) => (String::new(), Some(pill(t, "On device", Tone::Ok))),
                (None, false) if self.snap.is_some() => ("Not selected for the device".to_string(), None),
                (None, false) => ("Start Clawdmeter to check usage.".to_string(), None),
            };
            let me = cx.entity().downgrade();
            let dir = d.clone();
            list = list.child(
                div()
                    .flex()
                    .items_center()
                    .gap(px(12.))
                    .px(px(14.))
                    .py(px(12.))
                    .when(i > 0, |r| r.border_t_1().border_color(t.line))
                    .child(
                        div()
                            .flex()
                            .flex_col()
                            .flex_1()
                            .min_w_0()
                            .gap(px(2.))
                            .child(
                                div()
                                    .flex()
                                    .items_center()
                                    .gap(px(8.))
                                    .child(
                                        div()
                                            .font_family(FONT_MONO)
                                            .text_size(px(13.))
                                            .child(tilde(&ds, &self.paths.home)),
                                    )
                                    .when(codex, |r| {
                                        r.child(
                                            div()
                                                .px(px(7.))
                                                .rounded(px(R_S))
                                                .border_1()
                                                .border_color(t.line)
                                                .text_size(px(11.5))
                                                .text_color(t.mute)
                                                .child("Codex"),
                                        )
                                    }),
                            )
                            .when(!meta.is_empty(), |d| {
                                d.child(div().text_size(px(12.5)).text_color(t.mute).child(meta))
                            }),
                    )
                    .when_some(chip, |r, c| r.child(c))
                    .child(button(
                        t,
                        SharedString::from(format!("rm-{i}")),
                        "Remove",
                        ButtonKind::Small,
                        codex || !only_one,
                        move |_, _, cx| {
                            let dir = dir.clone();
                            let _ = me.update(cx, |v, cx| {
                                v.save(|s, _| {
                                    s.config_dirs.retain(|x| *x != dir);
                                    s.codex_dirs.retain(|x| *x != dir);
                                    // A removed account can't stay on the device.
                                    if s.device_account.as_ref() == Some(&dir) {
                                        s.device_account = None;
                                    }
                                });
                                cx.notify();
                            });
                        },
                    )),
            );
        }
        pane = pane.child(list).child(caption(
            t,
            if only_one {
                "Removing a folder stops monitoring it; its files and installed hooks stay in place. The last \
                 folder can't be removed."
            } else {
                "Removing a folder stops monitoring it; its files and installed hooks stay in place."
            },
        ));
        if self.snap.is_none() {
            pane = pane.child(notice(t, Tone::Plain, not_running_text()));
        }
        pane
    }

    fn hooks_pane(&mut self, t: &Theme, cx: &mut Context<Self>) -> gpui::Div {
        let mut pane = div().flex().flex_col().gap(px(14.)).when(!self.embedded, |d| {
            d.child(heading(t, "Hooks")).child(para(
                t,
                "Hooks let Clawd react to activity and show alerts. The event log stores timestamps, event types, \
                 and session IDs. Alerts also store notification or question text for the device. Usage meters work \
                 without hooks.",
            ))
        });
        let busy = self.preview.is_some();
        // With one account to change, the review button below is the only
        // entry point; rows keep their own actions when there are several.
        let single = self.pending_hooks() == 1;
        let mut list = div().flex().flex_col().rounded(px(R_M)).border_1().border_color(t.line);
        for (i, row) in self.hooks.iter().enumerate() {
            let (meta, chip, action): (String, (&str, Tone), Option<(&str, HookAction)>) = match &row.status {
                HookStatus::Installed => (
                    format!("{} hooks installed", HOOKS.len()),
                    ("Installed", Tone::Ok),
                    Some(("Review removal", HookAction::Remove)),
                ),
                HookStatus::Missing => (
                    "Clawdmeter hooks are not installed. Other hooks are kept.".into(),
                    ("Not installed", Tone::Plain),
                    Some(("Review install", HookAction::Install)),
                ),
                HookStatus::Legacy => (
                    "Uses attention-hook.sh. Update to the built-in Clawdmeter hooks.".into(),
                    ("Legacy hooks", Tone::Warn),
                    Some(("Review update", HookAction::Install)),
                ),
                HookStatus::Stale(old) => (
                    if let Some(u) = clawdmeter_core::launch::unstable(Path::new(old)) {
                        format!("Runs {}, {}.", tilde(old, &self.paths.home), u.location())
                    } else if Path::new(old).exists() {
                        format!("Uses another Clawdmeter executable: {}.", tilde(old, &self.paths.home))
                    } else {
                        format!("Runs {}, which no longer exists.", tilde(old, &self.paths.home))
                    },
                    ("Out of date", Tone::Warn),
                    Some(("Review update", HookAction::Install)),
                ),
                HookStatus::Partial => (
                    "Some hooks are missing.".into(),
                    ("Incomplete", Tone::Warn),
                    Some(("Review update", HookAction::Install)),
                ),
                HookStatus::Unreadable(e) => (e.clone(), ("Unreadable", Tone::Bad), None),
            };
            let mut r = div()
                .flex()
                .items_center()
                .gap(px(12.))
                .px(px(14.))
                .py(px(12.))
                .when(i > 0, |r| r.border_t_1().border_color(t.line))
                .child(
                    div()
                        .flex()
                        .flex_col()
                        .flex_1()
                        .min_w_0()
                        .gap(px(3.))
                        .child(
                            div()
                                .font_family(FONT_MONO)
                                .text_size(px(13.))
                                .truncate()
                                .child(tilde(&row.dir.join("settings.json").display().to_string(), &self.paths.home)),
                        )
                        .child(div().text_size(px(12.5)).text_color(t.mute).child(meta)),
                )
                .child(pill(t, chip.0, chip.1));
            let action = action.filter(|(_, a)| !(single && *a == HookAction::Install));
            if let Some((label, action)) = action {
                let me = cx.entity().downgrade();
                let dir = row.dir.clone();
                r = r.child(button(
                    t,
                    SharedString::from(format!("hook-{i}")),
                    label,
                    ButtonKind::Small,
                    !busy,
                    move |_, _, cx| {
                        let dir = dir.clone();
                        let _ = me.update(cx, |v, cx| {
                            v.plan_hooks(action, vec![dir]);
                            cx.notify();
                        });
                    },
                ));
            }
            list = list.child(r);
        }
        pane = pane.child(list);

        if let Some(p) = &self.preview {
            let n = p.plans.len();
            let title = match (p.action, n) {
                (HookAction::Install, 1) => "Review 1 file".to_string(),
                (HookAction::Install, n) => format!("Review {n} files"),
                (HookAction::Remove, _) => "Review hook removal".to_string(),
            };
            let (me1, me2) = (cx.entity().downgrade(), cx.entity().downgrade());
            let apply = match p.action {
                HookAction::Install => "Install hooks",
                HookAction::Remove => "Remove hooks",
            };
            pane = pane.child(
                div()
                    .flex()
                    .items_center()
                    .gap(px(8.))
                    .pt(px(6.))
                    .child(div().flex_1().child(subheading(t, title)))
                    .child(button(t, "apply-hooks", apply, ButtonKind::Primary, true, move |_, _, cx| {
                        let _ = me1.update(cx, |v, cx| {
                            v.apply_hooks();
                            cx.notify();
                        });
                    }))
                    .child(button(t, "cancel-hooks", "Cancel", ButtonKind::Normal, true, move |_, _, cx| {
                        let _ = me2.update(cx, |v, cx| {
                            v.preview = None;
                            cx.notify();
                        });
                    })),
            );
            pane =
                pane.child(caption(t, "Review before applying. Your original settings are kept in settings.json.bak."));
            for plan in &p.plans {
                // Diff what changes, not how the file was formatted: compare
                // against the old file pretty-printed the way it will be saved.
                let before = plan.before.as_deref().unwrap_or("");
                let pretty_before = serde_json::from_str::<serde_json::Value>(before)
                    .ok()
                    .and_then(|v| serde_json::to_string_pretty(&v).ok())
                    .map(|s| s + "\n");
                let reformatted = pretty_before.as_deref().is_some_and(|p| p.trim() != before.trim());
                let diff = with_context(line_diff(pretty_before.as_deref().unwrap_or(before), &plan.after), 2);
                let mut block = div()
                    .flex()
                    .flex_col()
                    .py(px(10.))
                    .rounded(px(R_S))
                    .bg(t.bg)
                    .border_1()
                    .border_color(t.line)
                    .font_family(FONT_MONO)
                    .text_size(px(12.))
                    .line_height(px(18.));
                for l in diff {
                    let (sign, text, fg, bg) = match l {
                        DiffLine::Same(s) => (" ", s, t.mute, None),
                        DiffLine::Added(s) => ("+", s, t.ok, Some(with_alpha(t.ok, 0.10))),
                        DiffLine::Removed(s) => ("-", s, t.bad, Some(with_alpha(t.bad, 0.10))),
                    };
                    block = block.child(
                        div()
                            .flex()
                            .px(px(12.))
                            .text_color(fg)
                            .when_some(bg, |d, bg| d.bg(bg))
                            .child(div().w(px(16.)).flex_shrink_0().child(sign))
                            .child(div().flex_1().min_w_0().child(text)),
                    );
                }
                let file = tilde(&plan.path.display().to_string(), &self.paths.home);
                let what = match (plan.before.is_none(), reformatted) {
                    (true, _) => format!("{file} (new file)"),
                    (false, true) => format!("{file} (also re-indented)"),
                    (false, false) => file,
                };
                pane = pane.child(div().flex().flex_col().gap(px(6.)).child(caption(t, what)).child(block));
            }
        } else {
            let pending: Vec<PathBuf> =
                self.hooks.iter().filter(|h| h.status.needs_install()).map(|h| h.dir.clone()).collect();
            let any_old = self.hooks.iter().any(|h| h.status.needs_install() && h.status != HookStatus::Missing);
            let me1 = cx.entity().downgrade();
            let n = pending.len();
            let label = match (any_old, n) {
                (true, 1) => "Review update".to_string(),
                (true, n) => format!("Review updates for {n} accounts"),
                (false, 1) => "Review installation".to_string(),
                (false, n) => format!("Review installation in {n} accounts"),
            };
            pane = pane.child(div().flex().items_center().gap(px(8.)).when(n > 0, |d| {
                d.child(button(t, "install-all", label, ButtonKind::Primary, true, move |_, _, cx| {
                    let pending = pending.clone();
                    let _ = me1.update(cx, |v, cx| {
                        v.plan_hooks(HookAction::Install, pending);
                        cx.notify();
                    });
                }))
            }));
        }
        if let Some((tone, m)) = &self.hook_msg {
            pane = pane.child(notice(t, *tone, m.clone()));
        }
        if !self.embedded && self.preview.is_none() {
            pane = pane.child(self.alert_kinds(t, cx));
        }
        pane
    }

    /// Which waits alert (`alert_on`), for every account at once. The hooks
    /// stay installed as they are; the app drops the kinds that are off.
    fn alert_kinds(&self, t: &Theme, cx: &mut Context<Self>) -> impl IntoElement {
        type Pick = fn(&mut AlertOn) -> &mut bool;
        let rows: [(&'static str, &'static str, &'static str, Pick); 4] = [
            ("alert-permission", "Tool approvals", "Claude needs permission to run a tool.", |a| &mut a.permission),
            ("alert-question", "Questions", "Claude has a question for you.", |a| &mut a.question),
            ("alert-idle", "Idle sessions", "Claude has been waiting for your next prompt.", |a| &mut a.idle),
            ("alert-elicitation", "MCP requests", "An MCP server needs information from you.", |a| &mut a.elicitation),
        ];
        let mut list = div()
            .flex()
            .flex_col()
            .pt(px(10.))
            .child(subheading(t, "Alert types"))
            .child(caption(t, "Applies to all accounts, on the device and in the tray."));
        let current = self.settings.alert_on;
        for (id, label, help, pick) in rows {
            let mut probe = current;
            let on = *pick(&mut probe);
            let me = cx.entity().downgrade();
            list = list.child(checkbox(t, id, label, help, on, move |_, _, cx| {
                let _ = me.update(cx, |v, cx| {
                    v.save(|s, _| {
                        let flag = pick(&mut s.alert_on);
                        *flag = !*flag;
                    });
                    cx.notify();
                });
            }));
        }
        // Try the alert types (and the chimes) from here.
        let me = cx.entity().downgrade();
        let label = if self.test_alert == Some(Ok(())) { "Sent" } else { "Send test alert" };
        list.child(
            div()
                .flex()
                .items_center()
                .gap(px(8.))
                .pt(px(12.))
                .child(button(t, "test-alert", label, ButtonKind::Normal, true, move |_, _, cx| {
                    let _ = me.update(cx, |v, cx| {
                        v.send_test_alert(cx);
                        cx.notify();
                    });
                }))
                .when_some(self.test_alert.clone().and_then(Result::err), |d, why| {
                    d.child(div().text_size(px(12.5)).text_color(t.bad).child(why))
                }),
        )
    }

    fn settings_pane(&mut self, t: &Theme, cx: &mut Context<Self>) -> gpui::Div {
        let me = cx.entity().downgrade();
        let on = self.autostart_on;
        let home = self.paths.home.clone();
        // A newer app release, a skipped one included, opens the Update page.
        let release = self.update.as_ref().and_then(|u| u.read(cx).available().map(str::to_owned));
        let title =
            div().flex().items_center().justify_between().child(heading(t, "Settings")).when_some(release, |d, tag| {
                d.child(
                    update_pill(t, "settings-app-update", &tag, false, true)
                        .on_click(cx.listener(|_, _, _, cx| cx.emit(Navigate(Page::Update)))),
                )
            });
        let mut pane = div().flex().flex_col().gap(px(6.)).child(title).child(field(
            t,
            "Start at login",
            "Opens Clawdmeter when you sign in.",
            toggle(t, "autostart", on, true, move |_, _, cx| {
                let home = home.clone();
                let _ = me.update(cx, |v, cx| {
                    let r = match v.launchable(false) {
                        _ if on => autostart::disable(&home, LaunchMode::Tray).map_err(|e| errors::io_message(&e)),
                        Ok(exe) => autostart::enable(&home, &exe, LaunchMode::Tray).map_err(|e| errors::io_message(&e)),
                        Err(why) => Err(why),
                    };
                    if let Err(why) = r {
                        v.notice = Some((Tone::Bad, format!("Couldn't change Start at login. {why}")));
                    }
                    v.reload();
                    cx.notify();
                });
            }),
        ));
        if let (Some(old), Some(exe)) = (self.autostart_stale.clone(), self.launch_exe.clone()) {
            let text = match old {
                Some(o) if clawdmeter_core::launch::unstable(&o).is_some() => format!(
                    "Start at login opens {}, {}.",
                    tilde(&o.display().to_string(), &self.paths.home),
                    clawdmeter_core::launch::unstable(&o).map_or("", |u| u.location())
                ),
                Some(o) if !o.exists() => format!(
                    "Start at login opens {}, which no longer exists.",
                    tilde(&o.display().to_string(), &self.paths.home)
                ),
                Some(o) => format!(
                    "Start at login opens another copy of Clawdmeter: {}.",
                    tilde(&o.display().to_string(), &self.paths.home)
                ),
                None => "Start at login can't be read.".into(),
            };
            let me = cx.entity().downgrade();
            let home = self.paths.home.clone();
            pane =
                pane.child(div().pb(px(6.)).child(notice(t, Tone::Warn, text).child(div().flex().pl(px(18.)).child(
                    button(t, "fix-autostart", "Use this copy", ButtonKind::Small, true, move |_, _, cx| {
                        let _ = me.update(cx, |v, cx| {
                            let r = match v.launchable(false) {
                                Ok(_) => {
                                    autostart::enable(&home, &exe, LaunchMode::Tray).map_err(|e| errors::io_message(&e))
                                }
                                Err(why) => Err(why),
                            };
                            if let Err(why) = r {
                                v.notice = Some((Tone::Bad, format!("Couldn't change Start at login. {why}")));
                            }
                            v.reload();
                            cx.notify();
                        });
                    }),
                ))));
        }

        // Only macOS draws text beside a tray icon.
        if cfg!(target_os = "macos") {
            let me = cx.entity().downgrade();
            let on = self.settings.menu_bar_usage;
            pane = pane.child(field(
                t,
                "Show usage in the menu bar",
                "Shows the higher of your session and weekly usage beside the Clawd icon, then your Fable usage if \
                 you have a Fable limit, such as 91% · 100%.",
                toggle(t, "menu-bar-usage", on, true, move |_, _, cx| {
                    let _ = me.update(cx, |v, cx| {
                        v.save(|s, _| s.menu_bar_usage = !on);
                        cx.notify();
                    });
                }),
            ));
        }

        let poll = if self.settings.poll_interval_explicit {
            PollChoice::Every(self.settings.poll_interval)
        } else {
            PollChoice::Auto
        };
        let mut options = vec![
            (PollChoice::Auto, "Automatic"),
            (PollChoice::Every(120), "While working: 2 min"),
            (PollChoice::Every(300), "While working: 5 min"),
        ];
        let custom;
        if let PollChoice::Every(n) = poll {
            if n != 120 && n != 300 {
                custom = format!("While working: {n} s");
                options.push((poll, custom.as_str()));
            }
        }
        let me = cx.entity().downgrade();
        pane = pane.child(field_stacked(
            t,
            "Usage checks",
            "Automatic checks every 3 minutes while working, then less often when quiet. Retry delays apply to \
             every check.",
            segmented(t, "poll", &options, &poll, true, move |c, _, cx| {
                let _ = me.update(cx, |v, cx| {
                    let paths = v.paths.clone();
                    v.save(|s, cfg| match c {
                        PollChoice::Auto => {
                            cfg.remove("poll_interval");
                            let fresh = Settings::from_config(cfg, &paths, None);
                            s.poll_interval = fresh.poll_interval;
                            s.poll_interval_explicit = false;
                        }
                        PollChoice::Every(n) => {
                            s.poll_interval = n;
                            cfg.set("poll_interval", &n.to_string());
                        }
                    });
                    cx.notify();
                });
            }),
        ));
        // A missing CLI stops everything, so it isn't tucked under Advanced.
        if self.snap.as_ref().is_some_and(|s| s.claude.is_none()) {
            let cfgp = self.paths.config_file.clone();
            let label = if cfgp.exists() { "Open config" } else { "Create config" };
            pane = pane.child(
                div().pt(px(12.)).child(
                    notice(
                        t,
                        Tone::Plain,
                        "Claude Code wasn't found, so usage updates every 12 minutes. Install Claude Code or the Claude \
                         desktop app for updates while you work, or set claude_path in the config file.",
                    )
                    .child(div().flex().pl(px(18.)).child(button(
                        t,
                        "fix-cli",
                        label,
                        ButtonKind::Small,
                        true,
                        move |_, _, cx| open_config(&cfgp, cx),
                    ))),
                ),
            );
        }
        let p = self.paths.clone();
        pane = pane.child(field(
            t,
            "Quit Clawdmeter",
            "Stops usage updates and closes Clawdmeter. The device retains its last reading.",
            button(t, "quit", "Quit", ButtonKind::Small, self.snap.is_some(), move |_, window, _| {
                command(&p, AppCommand::Quit);
                window.remove_window();
            }),
        ));
        if let Some(legacy) = self.legacy.clone() {
            let me = cx.entity().downgrade();
            let home = self.paths.home.clone();
            pane = pane.child(field(
                t,
                "Legacy service detected",
                format!(
                    "Disable {} so only one Clawdmeter process connects to the device.",
                    tilde(&legacy.describe(), &self.paths.home)
                ),
                button(t, "legacy", "Disable legacy service", ButtonKind::Primary, true, move |_, _, cx| {
                    autostart::disable_legacy(&home);
                    let _ = me.update(cx, |v, cx| {
                        v.reload();
                        if let Some(still) = &v.legacy {
                            v.notice = Some((
                                Tone::Bad,
                                format!(
                                    "Couldn't disable {}. Remove it by hand.",
                                    tilde(&still.describe(), &v.paths.home)
                                ),
                            ));
                        }
                        cx.notify();
                    });
                }),
            ));
        }
        // Rarely needed: where things live and which CLI runs.
        let open = self.advanced;
        let text = t.text;
        pane = pane.child(
            div()
                .id("advanced")
                .group("advanced")
                .debug_selector(|| "advanced".into())
                .flex()
                .items_center()
                .gap(px(6.))
                .pt(px(14.))
                .pb(px(4.))
                .text_size(px(14.))
                .text_color(t.dim)
                .cursor_pointer()
                .hover(|s| s.text_color(t.text))
                .on_click(cx.listener(|v, _, _, cx| {
                    v.advanced = !v.advanced;
                    cx.notify();
                }))
                .child(
                    icon(if open { "chevron-down" } else { "chevron-right" }, 16., t.dim)
                        .group_hover("advanced", move |s| s.text_color(text)),
                )
                .child("Advanced"),
        );
        if open {
            let mut advanced = div().flex().flex_col();
            let claude = self.snap.as_ref().and_then(|s| s.claude.clone());
            advanced = advanced.child(field(
                t,
                "Claude Code executable",
                match &claude {
                    Some(c) => format!("Usage is read with {}.", crate::claude_label(Path::new(c), &self.paths.home)),
                    None if self.snap.is_some() => "Not found.".into(),
                    None => "Start Clawdmeter to detect Claude Code.".into(),
                },
                div(),
            ));
            let log = self.paths.state_dir.join("daemon.log");
            advanced = advanced.child(field(
                t,
                "Log file",
                tilde(&log.display().to_string(), &self.paths.home),
                button(t, "open-log", "Open log", ButtonKind::Small, log.exists(), move |_, _, cx| {
                    cx.open_with_system(&log)
                }),
            ));
            let cfgp = self.paths.config_file.clone();
            advanced = advanced.child(field(
                t,
                "Config file",
                tilde(&cfgp.display().to_string(), &self.paths.home),
                button(
                    t,
                    "open-cfg",
                    if cfgp.exists() { "Open config" } else { "Create config" },
                    ButtonKind::Small,
                    true,
                    move |_, _, cx| open_config(&cfgp, cx),
                ),
            ));
            pane = pane.child(advanced);
        }
        pane
    }
}

/// What a new config file starts with: the keys people reach for, commented.
const CONFIG_TEMPLATE: &str = "\
# Clawdmeter settings: key = value. The app re-reads this file within a few seconds.
# claude_path = /path/to/claude
# config_dirs = ~/.claude, ~/.claude-work
# heartbeat_interval = 60
";

/// Open the config file in the system editor, creating it first if needed.
fn open_config(path: &std::path::Path, cx: &mut gpui::App) {
    if !path.exists() {
        let made =
            path.parent().map_or(Ok(()), std::fs::create_dir_all).and_then(|_| std::fs::write(path, CONFIG_TEMPLATE));
        if let Err(e) = made {
            log::warn!("couldn't create {}: {e}", path.display());
            return;
        }
    }
    cx.open_with_system(path);
}

fn with_alpha(c: gpui::Rgba, a: f32) -> gpui::Hsla {
    let mut h: gpui::Hsla = c.into();
    h.a = a;
    h
}

impl Render for SettingsView {
    fn render(&mut self, window: &mut Window, cx: &mut Context<Self>) -> impl IntoElement {
        self.hex_focused = self.hex_focus.is_focused(window);
        self.time_focused = TimeField::ALL.into_iter().find(|f| self.time_focus[f.index()].is_focused(window));
        // The recorder stops when it loses focus (e.g. the hex field takes it).
        let record_focused = self.record_focus.is_focused(window);
        if self.recording.is_some() && self.record_focused && !record_focused {
            self.stop_recording();
        }
        self.record_focused = record_focused;
        let t = Theme::for_appearance(window.appearance());
        let mut pane = match self.page {
            Page::Accounts => self.accounts_pane(&t, cx),
            Page::Hooks => self.hooks_pane(&t, cx),
            Page::Settings => self.settings_pane(&t, cx),
            _ => self.device_pane(&t, cx),
        };
        if let Some(e) = self.config_error.clone().or_else(|| self.notice.as_ref().map(|(_, m)| m.clone())) {
            pane = pane.child(div().pt(px(12.)).text_size(px(13.)).text_color(t.bad).child(e));
        }
        pane
    }
}

/// A choice's icon in a button's editor, and on its keycap.
fn action_icon(a: ButtonAction) -> &'static str {
    match a {
        ButtonAction::None => "ban",
        ButtonAction::Space => "mic",
        ButtonAction::Tab => "arrow-right-to-line",
        ButtonAction::Enter => "corner-down-left",
        ButtonAction::ShiftTab | ButtonAction::Escape | ButtonAction::Chord(_) => "keyboard",
        ButtonAction::Brightness => "sun",
        ButtonAction::NextAccount => "users",
        ButtonAction::WorldMeters => "box",
        ButtonAction::Media(MediaKey::PlayPause) => "play",
        ButtonAction::Media(MediaKey::Previous) => "skip-back",
        ButtonAction::Media(MediaKey::Next) => "skip-forward",
        ButtonAction::Media(MediaKey::VolumeDown) => "volume-1",
        ButtonAction::Media(MediaKey::VolumeUp) => "volume-2",
        ButtonAction::Media(MediaKey::Mute) => "volume-x",
    }
}

/// The line under a keycap's action. `several`: two or more accounts are
/// listed, so Next account has another to show. `world`: Voxel World is on, on
/// a board that can draw it.
fn action_hint(b: Button, a: ButtonAction, several: bool, world: bool) -> &'static str {
    match a {
        ButtonAction::None => "Unassigned",
        ButtonAction::Space if b.can_hold() => "Push to talk",
        ButtonAction::ShiftTab => "Claude Code mode",
        ButtonAction::Space | ButtonAction::Tab | ButtonAction::Enter | ButtonAction::Escape => "Key",
        ButtonAction::Brightness => "Cycles the brightness",
        ButtonAction::NextAccount if several => "Shows the next account",
        ButtonAction::NextAccount => "Needs two accounts",
        ButtonAction::WorldMeters if world => "Voxel World and back",
        ButtonAction::WorldMeters => "Needs Voxel World",
        ButtonAction::Media(_) => "Media key",
        ButtonAction::Chord(c) if c.hold && b.can_hold() => "Shortcut, held",
        ButtonAction::Chord(_) => "Shortcut",
    }
}

/// One choice in a button's editor: an icon and a label, outlined when it's
/// what the button does.
fn choice_chip(
    t: &Theme,
    id: String,
    glyph: &'static str,
    label: impl Into<SharedString>,
    on: bool,
) -> gpui::Stateful<gpui::Div> {
    let selector = id.clone();
    let group = SharedString::from(id.clone());
    let text = t.text;
    div()
        .id(SharedString::from(id))
        .debug_selector(move || selector)
        .group(group.clone())
        .flex()
        .items_center()
        .gap(px(6.))
        .h(px(28.))
        .px(px(10.))
        .rounded(px(R_ITEM))
        .border_1()
        .border_color(if on { t.focus } else { t.line })
        .bg(if on { t.selected } else { t.surface })
        .text_size(px(13.))
        .whitespace_nowrap()
        .text_color(if on { t.text } else { t.dim })
        .cursor_pointer()
        .when(!on, |d| d.hover(|s| s.bg(t.hover).text_color(text)))
        .child(icon(glyph, 14., if on { t.text } else { t.dim }).group_hover(group, move |s| s.text_color(text)))
        .child(label.into())
}

/// A section of a button's editor: what kind of choice, then the choices.
fn editor_section(t: &Theme, label: &'static str, content: impl IntoElement) -> impl IntoElement {
    div()
        .flex()
        .flex_col()
        .gap(px(8.))
        .child(div().text_size(px(11.5)).text_color(t.mute).child(label.to_uppercase()))
        .child(content)
}

/// The pointer from an open keycap down to its editor.
fn notch(t: &Theme, on: bool) -> impl IntoElement {
    let color = t.panel;
    div().w_full().h(px(10.)).when(on, |d| {
        d.child(
            canvas(
                |_, _, _| (),
                move |bounds: Bounds<Pixels>, _, window, _| {
                    let x = bounds.center().x;
                    let mut path = PathBuilder::fill();
                    path.move_to(point(x - px(9.), bounds.bottom()));
                    path.line_to(point(x, bounds.top() + px(1.)));
                    path.line_to(point(x + px(9.), bounds.bottom()));
                    path.close();
                    if let Ok(path) = path.build() {
                        window.paint_path(path, color);
                    }
                },
            )
            .size_full(),
        )
    })
}

/// The debug-selector prefix of a button's keycap and editor.
fn button_id(b: Button) -> &'static str {
    match b {
        Button::Primary => "button-primary",
        Button::Secondary => "button-secondary",
        Button::Pwr => "button-pwr",
    }
}

/// A modifier switch's label: macOS spells the name out beside its symbol.
fn modifier_name(style: LabelStyle, bit: u8) -> String {
    match (style, bit) {
        (LabelStyle::Mac, MOD_CTRL) => "⌃ Control".into(),
        (LabelStyle::Mac, MOD_SHIFT) => "⇧ Shift".into(),
        (LabelStyle::Mac, MOD_ALT) => "⌥ Option".into(),
        (LabelStyle::Mac, _) => "⌘ Command".into(),
        _ => style.modifier(bit).into(),
    }
}

/// Re-read the config file, apply `change`, write only the keys whose
/// value differs, and tell the tray's daemon to re-read it.
pub(crate) fn write_settings(
    paths: &Paths,
    change: impl FnOnce(&mut Settings, &mut ConfigFile),
) -> std::io::Result<()> {
    let path = &paths.config_file;
    let mut cfg = ConfigFile::load(path)?;
    let mut s = Settings::from_config(&cfg, paths, None);
    s.discover_codex(&cfg, paths, std::env::var("CODEX_HOME").ok().as_deref());
    change(&mut s, &mut cfg);
    s.apply_to(&mut cfg, paths);
    if let Some(dir) = path.parent() {
        std::fs::create_dir_all(dir)?;
    }
    cfg.save(path)?;
    // The daemon re-reads the file every few seconds anyway; this makes a
    // device setting reach the device at once.
    command(paths, AppCommand::SettingsChanged);
    Ok(())
}

/// An OS-following theme's preview: its dark board on the left, its light
/// one on the right.
fn follow_board(t: &Theme, f: &FollowTheme) -> gpui::Div {
    div().relative().w_full().child(theme_board(t, &f.dark.colors)).child(
        div()
            .absolute()
            .top_0()
            .bottom_0()
            .right_0()
            .w(relative(0.5))
            .overflow_hidden()
            .child(div().absolute().top_0().right_0().w(relative(2.)).child(theme_board(t, &f.light.colors))),
    )
}

/// A small board in a palette's colours: background, a card with a bar, Clawd.
fn theme_board(t: &Theme, c: &Palette) -> gpui::Div {
    let col = |tok| rgb(c.get(tok));
    div()
        .w_full()
        .flex()
        .flex_col()
        .gap(px(4.))
        .p(px(6.))
        .rounded(px(5.))
        .bg(col(ColorToken::Bg))
        .border_1()
        .border_color(t.line)
        .child(
            div()
                .flex()
                .items_center()
                .justify_between()
                .child(div().w(px(26.)).h(px(5.)).rounded(px(2.)).bg(col(ColorToken::Text)))
                .child(div().size(px(10.)).rounded(px(2.)).bg(col(ColorToken::Clawd))),
        )
        .child(
            div()
                .flex()
                .flex_col()
                .gap(px(4.))
                .p(px(5.))
                .rounded(px(3.))
                .bg(col(ColorToken::Panel))
                .child(div().w(px(18.)).h(px(4.)).rounded(px(1.)).bg(col(ColorToken::Dim)))
                .child(
                    // The weekly bar: the fill, and the Fable overlay over it.
                    div()
                        .relative()
                        .w_full()
                        .h(px(5.))
                        .rounded(px(2.))
                        .bg(col(ColorToken::BarBg))
                        .child(div().w(relative(0.6)).h_full().rounded(px(2.)).bg(col(ColorToken::Green)))
                        .child(
                            div()
                                .absolute()
                                .top_0()
                                .left_0()
                                .w(relative(0.2))
                                .h_full()
                                .rounded_l(px(2.))
                                .bg(col(ColorToken::Fable)),
                        ),
                ),
        )
}

/// A theme to pick: its board over its name.
fn theme_card(
    t: &Theme,
    id: &'static str,
    name: &'static str,
    board: impl IntoElement,
    on: bool,
) -> gpui::Stateful<gpui::Div> {
    let sel = format!("theme-{id}");
    div()
        .id(SharedString::from(sel.clone()))
        .debug_selector(move || sel)
        .w(px(140.))
        .flex()
        .flex_col()
        .gap(px(6.))
        .p(px(5.))
        .rounded(px(R_M))
        .border_2()
        .border_color(if on { t.text } else { gpui::transparent_black().into() })
        .cursor_pointer()
        .hover(|s| s.bg(t.hover))
        .child(board)
        .child(div().px(px(2.)).text_size(px(12.5)).text_color(t.text).child(name))
}

/// A colour sample with a hairline edge (black and the panel's grey still show).
fn swatch(t: &Theme, color: u32, size: f32) -> impl IntoElement {
    div().flex_shrink_0().size(px(size)).rounded(px(4.)).bg(rgb(color)).border_1().border_color(t.line)
}

/// The colour picker's swatches: the default palette, a grey ramp, then
/// twelve hues (every 30°) from light to nearly black, with a greyish row.
static SWATCH_ROWS: LazyLock<Vec<Vec<u32>>> = LazyLock::new(|| {
    let mut defaults: Vec<u32> = Vec::new();
    for c in ColorToken::ALL.map(ColorToken::default_rgb) {
        if !defaults.contains(&c) {
            defaults.push(c);
        }
    }
    let mut rows = vec![defaults, (0..12).map(|i| (i * 255 / 11) * 0x010101).collect()];
    for (s, l) in [(0.85, 0.80), (0.75, 0.64), (0.62, 0.50), (0.60, 0.36), (0.22, 0.50), (0.25, 0.22), (0.15, 0.10)] {
        rows.push((0..12).map(|i| hsl_rgb(i as f32 * 30.0, s, l)).collect());
    }
    rows
});

/// A pasted colour: six hex digits, optionally after `#` or `0x`; anything
/// else is ignored rather than half-read.
fn pasted_hex(text: &str) -> Option<String> {
    let t = text.trim();
    let t = t.strip_prefix('#').or_else(|| t.strip_prefix("0x")).or_else(|| t.strip_prefix("0X")).unwrap_or(t);
    (t.len() == 6 && t.bytes().all(|b| b.is_ascii_hexdigit())).then(|| t.to_owned())
}

/// HSL (hue in degrees, saturation and lightness 0-1) to 0xRRGGBB.
fn hsl_rgb(h: f32, s: f32, l: f32) -> u32 {
    let c = (1.0 - (2.0 * l - 1.0).abs()) * s;
    let hp = (h.rem_euclid(360.0)) / 60.0;
    let x = c * (1.0 - (hp % 2.0 - 1.0).abs());
    let (r, g, b) = match hp as u32 {
        0 => (c, x, 0.0),
        1 => (x, c, 0.0),
        2 => (0.0, c, x),
        3 => (0.0, x, c),
        4 => (x, 0.0, c),
        _ => (c, 0.0, x),
    };
    let m = l - c / 2.0;
    let to = |v: f32| ((v + m) * 255.0).round().clamp(0.0, 255.0) as u32;
    (to(r) << 16) | (to(g) << 8) | to(b)
}

/// What Clawd does at a liveliness level, under the slider.
fn liveliness_info(level: u8) -> &'static str {
    match level {
        1 => "Still in his corner, a new verb once a minute. Taps and alerts still get a reaction.",
        2 => "Mostly still: fewer corner acts, and shows only after long busy stretches.",
        3 => "Corner acts now and then, a show after a busy stretch, a screensaver while you're away.",
        4 => "Livelier: more corner acts, and shows come sooner and more often.",
        _ => "Frequent shows and reactions. Even a moderately busy stretch earns a show.",
    }
}

fn screensaver_label(a: ScreensaverAfter) -> &'static str {
    match a {
        ScreensaverAfter::Off => "Off",
        ScreensaverAfter::Min2 => "2m",
        ScreensaverAfter::Min5 => "5m",
        ScreensaverAfter::Min10 => "10m",
        ScreensaverAfter::Min30 => "30m",
    }
}

fn reset_time_label(r: ResetTime) -> &'static str {
    match r {
        ResetTime::Countdown => "Countdown",
        // Not "Clock": that's the title clock's setting just above, which
        // this doesn't need.
        ResetTime::Time => "Time",
        ResetTime::Both => "Both",
    }
}

fn voxel_weather_label(w: VoxelWeather) -> &'static str {
    match w {
        VoxelWeather::Off => "Off",
        VoxelWeather::Random => "Random",
        VoxelWeather::Snow => "Snow",
    }
}

fn display_sleep_label(d: DisplaySleep) -> &'static str {
    match d {
        DisplaySleep::Off => "Off",
        DisplaySleep::QuietHours => "Quiet hours",
        DisplaySleep::WithComputer => "With computer",
    }
}

/// How far an arrow moves the minute of a time; the hour moves by one.
const MINUTE_STEP: u16 = 5;

/// One end of the quiet hours.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum QuietEnd {
    From,
    To,
}

/// One number of a time of day.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum TimePart {
    Hour,
    Minute,
}

/// One of the Device page's number fields for the quiet hours.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
struct TimeField {
    end: QuietEnd,
    part: TimePart,
}

impl TimeField {
    const ALL: [TimeField; 4] = [
        TimeField { end: QuietEnd::From, part: TimePart::Hour },
        TimeField { end: QuietEnd::From, part: TimePart::Minute },
        TimeField { end: QuietEnd::To, part: TimePart::Hour },
        TimeField { end: QuietEnd::To, part: TimePart::Minute },
    ];

    /// Its place in [`TimeField::ALL`].
    fn index(self) -> usize {
        self.end as usize * 2 + self.part as usize
    }

    fn id(self) -> &'static str {
        match (self.end, self.part) {
            (QuietEnd::From, TimePart::Hour) => "quiet-from-hour",
            (QuietEnd::From, TimePart::Minute) => "quiet-from-minute",
            (QuietEnd::To, TimePart::Hour) => "quiet-to-hour",
            (QuietEnd::To, TimePart::Minute) => "quiet-to-minute",
        }
    }

    /// Its number in `quiet`.
    fn get(self, quiet: QuietHours) -> u16 {
        let at = match self.end {
            QuietEnd::From => quiet.from,
            QuietEnd::To => quiet.to,
        };
        match self.part {
            TimePart::Hour => at.hour(),
            TimePart::Minute => at.minute(),
        }
    }

    /// `quiet` with its number set to `value`; `None` when that is no hour
    /// or no minute.
    fn set(self, mut quiet: QuietHours, value: u16) -> Option<QuietHours> {
        let at = match self.end {
            QuietEnd::From => &mut quiet.from,
            QuietEnd::To => &mut quiet.to,
        };
        *at = match self.part {
            TimePart::Hour => TimeOfDay::new(value, at.minute())?,
            TimePart::Minute => TimeOfDay::new(at.hour(), value)?,
        };
        Some(quiet)
    }

    /// `quiet` with its number a step up or down, round the end of its
    /// range: 23 to 0 and back, 55 to 0 and back.
    fn stepped(self, quiet: QuietHours, up: bool) -> QuietHours {
        let (range, step) = match self.part {
            TimePart::Hour => (24, 1),
            TimePart::Minute => (60, MINUTE_STEP),
        };
        let value = (self.get(quiet) + if up { step } else { range - step }) % range;
        self.set(quiet, value).unwrap_or(quiet)
    }
}

fn attention_anim_label(a: AttentionAnim) -> &'static str {
    match a {
        AttentionAnim::Min2 => "2m",
        AttentionAnim::S30 => "30s",
        AttentionAnim::S10 => "10s",
        AttentionAnim::Off => "Off",
    }
}

/// A fixed orientation's name on this board: degrees on a square panel,
/// else portrait or landscape by the shape it gives, "flipped" for the
/// second of a kind.
fn turn_name(b: &boards::BoardInfo, q: u8) -> String {
    if b.width == b.height {
        return format!("Fixed at {}°", u32::from(q) * 90);
    }
    let portrait = q.is_multiple_of(2) == (b.height > b.width);
    let name = if portrait { "Portrait" } else { "Landscape" };
    if q >= 2 && b.orientation.turns & (1 << (q - 2)) != 0 {
        format!("{name}, flipped")
    } else {
        name.to_owned()
    }
}

#[cfg(test)]
mod tests {
    use gpui::{Modifiers, TestAppContext, VisualTestContext};

    use super::*;

    #[test]
    fn orientation_names() {
        let b = |env| boards::board(env).unwrap();
        assert_eq!(turn_name(b("esp32_2432s028r"), 0), "Portrait");
        assert_eq!(turn_name(b("esp32_2432s028r"), 1), "Landscape");
        assert_eq!(turn_name(b("esp32_2432s024c"), 1), "Landscape");
        let lcd35 = b("waveshare_lcd_35_c");
        let names: Vec<String> = (0..4).map(|q| turn_name(lcd35, q)).collect();
        assert_eq!(names, ["Portrait", "Landscape", "Portrait, flipped", "Landscape, flipped"]);
        assert_eq!(turn_name(b("waveshare_amoled_216"), 3), "Fixed at 270°");
    }

    fn home(tag: &str) -> Paths {
        let root = std::env::temp_dir().join(format!("cm-settings-{tag}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&root);
        let paths = Paths::under(&root);
        std::fs::create_dir_all(&paths.state_dir).unwrap();
        std::fs::create_dir_all(root.join("acct")).unwrap();
        std::fs::write(&paths.config_file, format!("# mine\nconfig_dirs = {}\n", root.join("acct").display())).unwrap();
        paths
    }

    fn click(cx: &mut VisualTestContext, selector: &'static str) {
        cx.run_until_parked();
        let b = cx.debug_bounds(selector).unwrap_or_else(|| panic!("{selector} isn't on screen"));
        cx.simulate_click(b.center(), Modifiers::none());
        cx.run_until_parked();
    }

    // "Next account" needs another account to show: it's offered with two
    // or more (a Codex home counts), or while it's what the button does.
    #[gpui::test]
    fn next_account_is_offered_with_two_accounts(cx: &mut TestAppContext) {
        let paths = home("next");
        let root = std::env::temp_dir().join(format!("cm-settings-next-{}", std::process::id()));
        let (one, two) = (root.join("acct"), root.join("work"));
        std::fs::create_dir_all(&two).unwrap();
        let single = format!("config_dirs = {}\ncodex_dirs =\n", one.display());
        let both = format!("config_dirs = {}, {}\ncodex_dirs =\n", one.display(), two.display());
        let left = format!("{single}button_pwr = next-account\n");
        for (config, offered) in [(single, false), (left, true), (both, true)] {
            std::fs::write(&paths.config_file, &config).unwrap();
            let p = paths.clone();
            let (_, cx) = cx.add_window_view(move |_, cx| SettingsView::with_usb(p, Page::Device, false, cx));
            cx.simulate_resize(gpui::size(px(2400.), px(1600.)));
            click(cx, "button-pwr");
            assert_eq!(cx.debug_bounds("button-pwr-next-account").is_some(), offered, "{config}");
            if offered {
                click(cx, "button-pwr-next-account");
                assert!(std::fs::read_to_string(&paths.config_file).unwrap().contains("button_pwr = next-account"));
            }
        }
        assert_eq!(action_hint(Button::Pwr, ButtonAction::NextAccount, true, false), "Shows the next account");
        assert_eq!(action_hint(Button::Pwr, ButtonAction::NextAccount, false, false), "Needs two accounts");
    }

    // "World / meters" needs both: a board that says it can draw Voxel World
    // and the setting on. What a button already does stays in its editor.
    #[gpui::test]
    fn world_and_meters_is_offered_with_voxel_world(cx: &mut TestAppContext) {
        let paths = home("world");
        let on = "voxel_world = true\n";
        let left = "button_pwr = world-meters\n";
        for (board, config, offered) in
            [(true, "", false), (false, on, false), (true, on, true), (false, left, true), (true, left, true)]
        {
            std::fs::write(&paths.config_file, config).unwrap();
            let rec = FirmwareRecord { env: "waveshare_amoled_175c".into(), ver: "3.1.0".into(), voxel: board };
            ipc::save_firmware_record(&paths, &rec).unwrap();
            let p = paths.clone();
            let (_, cx) = cx.add_window_view(move |_, cx| SettingsView::with_usb(p, Page::Device, false, cx));
            cx.simulate_resize(gpui::size(px(2400.), px(2400.)));
            click(cx, "button-pwr");
            assert_eq!(cx.debug_bounds("button-pwr-world-meters").is_some(), offered, "{board} {config}");
            if offered {
                click(cx, "button-pwr-world-meters");
                assert!(std::fs::read_to_string(&paths.config_file).unwrap().contains(left));
            }
        }
        assert_eq!(action_hint(Button::Pwr, ButtonAction::WorldMeters, false, true), "Voxel World and back");
        assert_eq!(action_hint(Button::Pwr, ButtonAction::WorldMeters, false, false), "Needs Voxel World");
    }

    #[gpui::test]
    fn toggles_and_choices_write_the_config(cx: &mut TestAppContext) {
        let paths = home("cfg");
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |_, cx| SettingsView::with_usb(p, Page::Device, false, cx));
        // Big enough for the whole Device page, Custom's editor included. On
        // its own (no app column around it) the page doesn't wrap the theme
        // cards, so it's wider than the app's.
        cx.simulate_resize(gpui::size(px(2400.), px(1600.)));
        click(cx, "reset-chime");
        let text = std::fs::read_to_string(&paths.config_file).unwrap();
        assert!(text.starts_with("# mine\n"), "comments kept: {text}");
        assert!(text.contains("reset_chime = on"), "{text}");
        assert!(cx.debug_bounds("liveliness-info-3").is_some(), "the default level's line");
        click(cx, "liveliness-1");
        assert!(std::fs::read_to_string(&paths.config_file).unwrap().contains("liveliness = 1"));
        assert!(cx.debug_bounds("liveliness-info-1").is_some(), "the line follows the slider");
        click(cx, "liveliness-3"); // Back to the default: the key stays, the value follows.
        assert!(std::fs::read_to_string(&paths.config_file).unwrap().contains("liveliness = 3"));
        click(cx, "attention-anim-0"); // Off
        assert!(std::fs::read_to_string(&paths.config_file).unwrap().contains("attention_anim = off"));
        click(cx, "attention-anim-2"); // 30 s
        assert!(std::fs::read_to_string(&paths.config_file).unwrap().contains("attention_anim = 30s"));
        click(cx, "pace-marker");
        assert!(std::fs::read_to_string(&paths.config_file).unwrap().contains("pace_marker = on"));
        click(cx, "reset-time-2"); // Both
        assert!(std::fs::read_to_string(&paths.config_file).unwrap().contains("reset_time = both"));
        // A keycap opens its editor; a choice saves and closes it.
        click(cx, "button-primary");
        click(cx, "button-primary-key-3"); // Enter
        assert!(std::fs::read_to_string(&paths.config_file).unwrap().contains("button_primary = enter"));
        // (Test frames keep every debug bound ever drawn: check the state.)
        let open = |cx: &mut VisualTestContext| view.read_with(cx, |v, _| v.button_open);
        assert_eq!(open(cx), None, "the editor closed");
        click(cx, "button-secondary");
        click(cx, "button-secondary-nothing");
        assert!(std::fs::read_to_string(&paths.config_file).unwrap().contains("button_secondary = none"));
        click(cx, "button-pwr");
        click(cx, "button-pwr-media-4"); // Vol +
        assert!(std::fs::read_to_string(&paths.config_file).unwrap().contains("button_pwr = volume-up"));
        click(cx, "button-pwr");
        click(cx, "button-pwr-brightness"); // its default
        assert!(std::fs::read_to_string(&paths.config_file).unwrap().contains("button_pwr = brightness"));
        // An open keycap closes again, and one editor is open at a time.
        click(cx, "button-pwr");
        assert_eq!(open(cx), Some(Button::Pwr));
        click(cx, "button-pwr");
        assert_eq!(open(cx), None);
        click(cx, "button-primary");
        click(cx, "button-secondary");
        assert_eq!(open(cx), Some(Button::Secondary));
        click(cx, "button-secondary");
        // A preset is one click; Custom opens the per-colour editor, starting
        // from the theme on screen. System theme comes first; Solarized sits
        // just before Solarized Dark and Light.
        let config = || std::fs::read_to_string(&paths.config_file).unwrap();
        let xs: Vec<_> = ["theme-system", "theme-dark", "theme-light"]
            .map(|id| cx.debug_bounds(id).expect(id).origin.x)
            .into_iter()
            .collect();
        assert!(xs[0] < xs[1] && xs[1] < xs[2], "{xs:?}");
        let at = |id: &'static str| {
            let o = cx.debug_bounds(id).expect(id).origin;
            (o.y, o.x)
        };
        let order = ["theme-one_dark", "theme-solarized", "theme-solarized_dark", "theme-solarized_light"].map(at);
        assert!(order.windows(2).all(|w| w[0] < w[1]), "{order:?}");
        click(cx, "theme-solarized");
        assert!(config().contains("theme = solarized\n"), "{}", config());
        click(cx, "theme-dark");
        assert!(config().contains("theme = dark"));
        click(cx, "theme-dracula");
        assert!(config().contains("theme = dracula"));
        click(cx, "theme-custom");
        let text = config();
        assert!(text.contains("theme = custom") && text.contains("color_bg = 21222c"), "{text}");
        click(cx, "theme-system");
        assert!(!config().contains("theme ="), "the default leaves the file");
        std::fs::write(&paths.config_file, config() + "theme = clawd\n").unwrap();
        view.update(cx, |v, _| v.reload());
        click(cx, "theme-system");
        assert!(!config().contains("theme ="), "the old default goes too");
        assert!(config().contains("color_bg = 21222c"), "Custom keeps its colours for later");
        click(cx, "theme-custom");
        assert!(config().contains("theme = custom"));
        click(cx, "colors-reset-all");
        assert!(config().contains("color_bg = 000000"), "reset: the defaults, now Custom's own");
        assert_eq!(view.update(cx, |v, _| v.color_pick), None, "the grid opens on a pick");
        click(cx, "color_accent");
        assert_eq!(view.update(cx, |v, _| v.color_pick), Some(ColorToken::Accent));
        click(cx, "swatch-1-0"); // black, from the grey ramp
        assert!(std::fs::read_to_string(&paths.config_file).unwrap().contains("color_accent = 000000"));
        click(cx, "color-default");
        assert!(config().contains("color_accent = d97757"));
        click(cx, "color-hex");
        cx.simulate_keystrokes("ctrl-a ctrl-c"); // shortcuts type nothing
        cx.simulate_input("#647D9");
        assert!(config().contains("color_accent = d97757"), "five digits: not yet");
        cx.simulate_keystrokes("9");
        assert!(std::fs::read_to_string(&paths.config_file).unwrap().contains("color_accent = 647d99"));
        cx.simulate_keystrokes("backspace 8");
        assert!(std::fs::read_to_string(&paths.config_file).unwrap().contains("color_accent = 647d98"));
        cx.simulate_keystrokes("escape");
        click(cx, "swatch-1-11"); // white
        click(cx, "color_accent"); // closes the grid again
        assert_eq!(view.update(cx, |v, _| v.color_pick), None);
        click(cx, "colors-reset-all");
        let text = config();
        assert!(text.contains("color_accent = d97757"), "{text}");
        // Only the first Custom starts from the theme on screen, even when
        // Custom's colours are the defaults.
        click(cx, "theme-dracula");
        click(cx, "theme-custom");
        let text = config();
        assert!(text.contains("color_bg = 000000") && !text.contains("21222c"), "{text}");

        click(cx, "screensaver-0"); // Off
        assert!(config().contains("screensaver = off"));
        click(cx, "screensaver-4"); // 30 min
        assert!(config().contains("screensaver = 30m"));
        click(cx, "tap-face");
        assert!(config().contains("tap_face = off"));
        click(cx, "display-sleep-2"); // With computer
        assert!(config().contains("display_sleep = computer"));
        click(cx, "display-sleep-1"); // Quiet hours, which shows their two ends
        assert!(config().contains("display_sleep = quiet"));
        click(cx, "quiet-from-hour");
        cx.simulate_keystrokes("2");
        assert!(!config().contains("quiet_from"), "one digit waits for a second, or for Enter");
        cx.simulate_keystrokes("escape");
        assert!(!config().contains("quiet_from"), "Escape leaves it as it was");
        click(cx, "quiet-from-hour");
        cx.simulate_keystrokes("9 enter");
        assert!(config().contains("quiet_from = 09:00"), "Enter takes a single digit");
        click(cx, "quiet-from-hour");
        cx.simulate_keystrokes("2 2 enter");
        click(cx, "quiet-from-minute");
        cx.simulate_keystrokes("7 5"); // no minute: not saved
        cx.simulate_keystrokes("3 0 escape");
        assert!(config().contains("quiet_from = 22:30"));
        click(cx, "quiet-to-hour-down"); // 07:00 to 06:00
        click(cx, "quiet-to-minute-up");
        assert!(config().contains("quiet_to = 06:05"));
        click(cx, "quiet-to-minute");
        cx.simulate_keystrokes("down down up escape"); // 06:00, 06:55, 06:00
        assert!(config().contains("quiet_to = 06:00"));

        view.update(cx, |v, cx| v.show(Page::Settings, false, cx));
        click(cx, "poll-2"); // While working: 5 min
        let text = std::fs::read_to_string(&paths.config_file).unwrap();
        assert!(text.contains("poll_interval = 300"), "{text}");
        click(cx, "poll-0"); // Automatic removes the key again.
        assert!(!std::fs::read_to_string(&paths.config_file).unwrap().contains("poll_interval"));
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    #[test]
    fn time_fields_set_and_step_one_number() {
        let at = |h, m| TimeOfDay::new(h, m).unwrap();
        let night = QuietHours::default(); // 23:00 to 07:00
        let [from_hour, from_minute, to_hour, to_minute] = TimeField::ALL;
        assert_eq!(TimeField::ALL.map(TimeField::index), [0, 1, 2, 3]);
        assert_eq!(TimeField::ALL.map(|f| f.get(night)), [23, 0, 7, 0]);

        assert_eq!(from_minute.set(night, 45), Some(QuietHours { from: at(23, 45), ..night }));
        assert_eq!(to_hour.set(night, 6), Some(QuietHours { to: at(6, 0), ..night }));
        assert_eq!(from_hour.set(night, 24), None);
        assert_eq!(to_minute.set(night, 60), None);

        assert_eq!(from_hour.stepped(night, true).from, at(0, 0), "23 goes round to 0");
        assert_eq!(from_hour.stepped(night, false).from, at(22, 0));
        assert_eq!(to_minute.stepped(night, false).to, at(7, 55), "0 goes round to 55, the hour stays");
        assert_eq!(to_minute.stepped(QuietHours { to: at(7, 58), ..night }, true).to, at(7, 3));
    }

    #[test]
    fn pasted_hex_takes_six_digits_or_nothing() {
        assert_eq!(pasted_hex("647d99").as_deref(), Some("647d99"));
        assert_eq!(pasted_hex(" #647D99\n").as_deref(), Some("647D99"));
        assert_eq!(pasted_hex("0x647D99").as_deref(), Some("647D99"));
        assert_eq!(pasted_hex("647d9"), None);
        assert_eq!(pasted_hex("rgb(100, 125, 153)"), None);
        assert_eq!(pasted_hex("#647d99ff"), None);
    }

    #[test]
    fn hsl_hits_the_primaries() {
        assert_eq!(hsl_rgb(0.0, 1.0, 0.5), 0xff0000);
        assert_eq!(hsl_rgb(120.0, 1.0, 0.5), 0x00ff00);
        assert_eq!(hsl_rgb(240.0, 1.0, 0.5), 0x0000ff);
        assert_eq!(hsl_rgb(30.0, 0.0, 1.0), 0xffffff);
    }

    #[gpui::test]
    fn hooks_install_after_preview(cx: &mut TestAppContext) {
        let paths = home("hooks");
        let settings = paths.home.join("acct/settings.json");
        let before = r#"{"hooks":{"Stop":[{"hooks":[{"type":"command","command":"/old/attention-hook.sh event"}]}]}}"#;
        std::fs::write(&settings, before).unwrap();
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |_, cx| SettingsView::with_usb(p, Page::Hooks, false, cx));
        view.read_with(cx, |v, _| assert_eq!(v.hooks[0].status, HookStatus::Legacy));

        click(cx, "install-all");
        // Nothing is written until the preview is confirmed.
        assert_eq!(std::fs::read_to_string(&settings).unwrap(), before);
        view.read_with(cx, |v, _| assert!(v.preview.is_some()));
        click(cx, "apply-hooks");

        let after = std::fs::read_to_string(&settings).unwrap();
        assert!(!after.contains("attention-hook.sh"), "{after}");
        assert!(after.contains(" hook clear event"), "{after}");
        assert_eq!(std::fs::read_to_string(settings.with_extension("json.bak")).unwrap(), before);
        view.read_with(cx, |v, _| {
            assert_eq!(v.hooks[0].status, HookStatus::Installed);
            assert!(v.preview.is_none());
        });
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    #[gpui::test]
    fn custom_board_can_turn_without_auto_or_a_prior_choice(cx: &mut TestAppContext) {
        let paths = home("custom-rotation");
        ipc::save_firmware_record(&paths, &FirmwareRecord { env: diy::ENV.into(), ver: "1.9.0".into(), voxel: false })
            .unwrap();
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |_, cx| SettingsView::with_usb(p, Page::Device, false, cx));
        // Standalone, without the app’s page-width constraint, the settings
        // column takes its intrinsic width. Keep the controls inside the window.
        cx.simulate_resize(gpui::size(px(2400.), px(1600.)));
        cx.run_until_parked();
        assert!(cx.debug_bounds("rotation-pick-0").is_none(), "the cached env alone cannot identify the display");
        view.update(cx, |v, cx| {
            v.device.info = Some(FirmwareInfo {
                env: diy::ENV.into(),
                ver: "dev".into(),
                rev: diy::Profile::default().encode(),
                link: "ble".into(),
            });
            cx.notify();
        });
        for (turn, id) in
            ["rotation-pick-0", "rotation-pick-1", "rotation-pick-2", "rotation-pick-3"].into_iter().enumerate()
        {
            click(cx, id);
            view.read_with(cx, |v, _| assert_eq!(v.settings.rotation, Some(Rotation::Fixed(turn as u8))));
        }
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    #[gpui::test]
    fn custom_rotation_follows_the_connected_panel(cx: &mut TestAppContext) {
        use diy::{Controller, Panel, Profile};

        let paths = home("custom-panel");
        let narrow = Profile::new(Controller::C6).with_panel(Panel::St7789_135x240);
        let snap = StatusSnapshot {
            updated_at: clawdmeter_core::unix_now(),
            link: "connected".into(),
            device_env: Some(narrow.controller.env().into()),
            device_rev: Some(narrow.encode()),
            ..Default::default()
        };
        ipc::write_status(&paths, &snap).unwrap();
        // USB takes precedence even when its profile cannot be read.
        let round = Profile::new(Controller::S3).with_panel(Panel::Co5300_466x466);
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |_, cx| {
            let mut view = SettingsView::with_usb(p, Page::Device, false, cx);
            view.device.info = Some(FirmwareInfo {
                env: round.controller.env().into(),
                ver: "dev".into(),
                rev: round.encode(),
                link: "ble".into(),
            });
            view
        });
        cx.simulate_resize(gpui::size(px(2400.), px(1600.)));
        cx.run_until_parked();
        assert!(cx.debug_bounds("rotation-pick-0").is_none());
        assert!(cx.debug_bounds("rotation-turn").is_none());
        for rev in ["invalid", ""] {
            view.update(cx, |v, cx| {
                v.device.info.as_mut().unwrap().rev = rev.into();
                cx.notify();
            });
            cx.run_until_parked();
            assert!(cx.debug_bounds("rotation-pick-0").is_none());
        }

        // With USB unplugged, only the narrow Bluetooth panel's two turns are available.
        view.update(cx, |v, cx| {
            v.device.info = None;
            cx.notify();
        });
        click(cx, "rotation-pick-0");
        view.read_with(cx, |v, _| assert_eq!(v.settings.rotation, Some(Rotation::Fixed(0))));
        click(cx, "rotation-pick-1");
        view.read_with(cx, |v, _| assert_eq!(v.settings.rotation, Some(Rotation::Fixed(2))));
        assert!(cx.debug_bounds("rotation-pick-2").is_none());
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    #[gpui::test]
    fn keycaps_follow_the_board(cx: &mut TestAppContext) {
        // Primary, secondary, PWR: BOOT + GPIO 18 + PWR; BOOT + PWR; none;
        // BOOT is the PWR role (CYD, SenseCap); BOOT, PWR a hardware reset.
        for (env, shown) in [
            ("waveshare_amoled_216", [true, true, true]),
            ("waveshare_amoled_18", [true, false, true]),
            ("waveshare_lcd_2", [false, false, false]),
            ("esp32_2432s028r", [false, false, true]),
            (diy::ENV, [false, false, true]),
            (diy::Controller::S3.env(), [false, false, true]),
            (diy::Controller::C6.env(), [false, false, true]),
            ("sensecap_indicator_d1l", [false, false, true]),
            ("waveshare_lcd_4", [true, false, false]),
        ] {
            let paths = home(env);
            let rec = FirmwareRecord { env: env.into(), ver: "2.3.3".into(), voxel: false };
            ipc::save_firmware_record(&paths, &rec).unwrap();
            let p = paths.clone();
            let (_, cx) = cx.add_window_view(move |_, cx| SettingsView::with_usb(p, Page::Device, false, cx));
            cx.simulate_resize(gpui::size(px(2400.), px(1600.)));
            cx.run_until_parked();
            for (b, shown) in Button::ALL.into_iter().zip(shown) {
                assert_eq!(cx.debug_bounds(button_id(b)).is_some(), shown, "{env} {b:?}");
            }
            // The 2.16's keys sit as on the board: left, PWR, right.
            if env == "waveshare_amoled_216" {
                let [left, pwr, right] = [Button::Primary, Button::Pwr, Button::Secondary]
                    .map(|b| cx.debug_bounds(button_id(b)).unwrap().left());
                assert!(left < pwr && pwr < right);
            }
            let _ = std::fs::remove_dir_all(&paths.home);
        }
    }

    // Voxel World is offered only for a board that says it can draw it: the
    // connected one, or the last one seen while none is. Its switch and its
    // picture both save the setting, and its weather is there while it's on.
    #[gpui::test]
    fn voxel_world_is_offered_where_it_runs(cx: &mut TestAppContext) {
        let (yes, no, old) = (Some(true), Some(false), None);
        for (remembered, link, live, shown) in [
            (false, "searching", old, false),
            (true, "searching", old, true),
            (true, "connected", old, true), // its INFO couldn't be read this time
            (true, "connected", no, false),
            (false, "connected", yes, true),
        ] {
            let paths = home("voxel");
            let rec = FirmwareRecord { env: "waveshare_amoled_175".into(), ver: "3.1.0".into(), voxel: remembered };
            ipc::save_firmware_record(&paths, &rec).unwrap();
            let now = clawdmeter_core::unix_now();
            let snap = StatusSnapshot { updated_at: now, link: link.into(), device_voxel: live, ..Default::default() };
            ipc::write_status(&paths, &snap).unwrap();
            let p = paths.clone();
            let (view, cx) = cx.add_window_view(move |_, cx| SettingsView::with_usb(p, Page::Device, false, cx));
            // Wide: without the app's shell the column takes the width it likes.
            cx.simulate_resize(gpui::size(px(2400.), px(2400.)));
            cx.run_until_parked();
            let what = format!("remembered {remembered}, {link}, {live:?}");
            assert_eq!(cx.debug_bounds("voxel-world").is_some(), shown, "{what}");
            assert_eq!(cx.debug_bounds("voxel-world-picture").is_some(), shown, "{what}");
            assert!(cx.debug_bounds("voxel-weather-0").is_none(), "no weather while it's off: {what}");
            if shown {
                let saved = || std::fs::read_to_string(&paths.config_file).unwrap();
                assert!(!saved().contains("voxel_world"), "nothing saved by looking");
                click(cx, "voxel-world");
                assert!(saved().contains("voxel_world = true\n"), "{}", saved());
                view.read_with(cx, |v, _| assert!(v.settings.voxel_world));
                assert!(!saved().contains("voxel_weather"), "random, unless another is picked");
                for (choice, text) in [("voxel-weather-2", "snow"), ("voxel-weather-0", "off")] {
                    click(cx, choice);
                    assert!(saved().contains(&format!("voxel_weather = {text}\n")), "{}", saved());
                }
                click(cx, "voxel-world-picture");
                assert!(saved().contains("voxel_world = false\n"), "{}", saved());
                assert!(saved().contains("voxel_weather = off\n"), "kept for the next time");
            }
            let _ = std::fs::remove_dir_all(&paths.home);
        }
    }

    #[gpui::test]
    fn shortcuts_are_recorded_from_a_key_press(cx: &mut TestAppContext) {
        let paths = home("record");
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |_, cx| SettingsView::with_usb(p, Page::Device, false, cx));
        cx.simulate_resize(gpui::size(px(2400.), px(1600.)));
        let config = || std::fs::read_to_string(&paths.config_file).unwrap();
        // Which editor is open and which button listens (test frames keep
        // every debug bound ever drawn, so gone elements still have one).
        let state = |cx: &mut VisualTestContext| view.read_with(cx, |v, _| (v.button_open, v.recording));
        // The shortcut field listens for the next key.
        click(cx, "button-secondary");
        click(cx, "button-secondary-shortcut");
        assert_eq!(state(cx), (Some(Button::Secondary), Some(Button::Secondary)));
        assert!(!config().contains("button_secondary"), "nothing saved before a key");
        // A key the board can't type says so and keeps listening.
        cx.simulate_keystrokes("ö");
        assert!(config().lines().all(|l| !l.starts_with("button_secondary")));
        assert!(cx.debug_bounds("button-secondary-error").is_some(), "the unmappable-key message");
        assert_eq!(state(cx), (Some(Button::Secondary), Some(Button::Secondary)), "still listening");
        cx.simulate_keystrokes("ctrl-shift-m");
        cx.run_until_parked();
        assert!(config().contains("button_secondary = ctrl+shift+m\n"), "{}", config());
        // The editor stays open for its modifiers and hold.
        assert_eq!(state(cx), (Some(Button::Secondary), None));
        click(cx, "button-secondary-mod-4"); // Alt
        assert!(config().contains("button_secondary = ctrl+shift+alt+m\n"), "{}", config());
        click(cx, "button-secondary-hold");
        assert!(config().contains("button_secondary = ctrl+shift+alt+m hold\n"), "{}", config());
        // Re-recording keeps hold, and Escape is a key like any other.
        click(cx, "button-secondary-record");
        cx.simulate_keystrokes("escape");
        cx.run_until_parked();
        assert!(config().contains("button_secondary = escape hold\n"), "{}", config());
        // Cancel stops listening and leaves the shortcut.
        click(cx, "button-secondary-record");
        click(cx, "button-secondary-record");
        cx.simulate_keystrokes("a");
        assert!(config().contains("button_secondary = escape hold\n"), "{}", config());
        // A shifted symbol is its key with Shift; PWR has no hold switch.
        click(cx, "button-pwr");
        click(cx, "button-pwr-record");
        cx.simulate_keystrokes("ctrl-!");
        cx.run_until_parked();
        assert!(config().contains("button_pwr = ctrl+shift+1\n"), "{}", config());
        assert!(cx.debug_bounds("button-pwr-hold").is_none());
        // Picking a choice while listening drops the recording.
        click(cx, "button-primary");
        click(cx, "button-primary-record");
        click(cx, "button-primary-media-0");
        assert_eq!(state(cx), (None, None));
        cx.simulate_keystrokes("b");
        assert!(config().contains("button_primary = play-pause"), "{}", config());
        // So does another setting, or another keycap.
        click(cx, "button-primary");
        click(cx, "button-primary-record");
        click(cx, "pace-marker");
        assert_eq!(state(cx), (Some(Button::Primary), None));
        cx.simulate_keystrokes("b");
        assert!(config().contains("button_primary = play-pause"), "{}", config());
        click(cx, "button-primary-record");
        click(cx, "liveliness-info-3"); // text: takes no focus, saves nothing
        assert_eq!(state(cx), (Some(Button::Primary), None));
        click(cx, "button-primary-record");
        assert_eq!(state(cx), (Some(Button::Primary), Some(Button::Primary)));
        click(cx, "button-secondary");
        assert_eq!(state(cx), (Some(Button::Secondary), None));
        cx.simulate_keystrokes("c");
        assert!(config().contains("button_primary = play-pause"), "{}", config());
        assert!(config().contains("button_secondary = escape hold\n"), "{}", config());
        click(cx, "button-secondary-record");
        cx.simulate_keystrokes("c");
        assert!(config().contains("button_secondary = c hold\n"), "{}", config());
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    #[cfg(target_os = "linux")]
    #[gpui::test]
    fn stale_login_entry_is_offered_a_fix(cx: &mut TestAppContext) {
        let paths = home("autostart");
        let gone = Path::new("/tmp/.mount_Clawdgone/usr/bin/clawdmeter");
        autostart::enable(&paths.home, gone, LaunchMode::Tray).unwrap();
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |_, cx| SettingsView::with_usb(p, Page::Settings, false, cx));
        view.read_with(cx, |v, _| assert_eq!(v.autostart_stale, Some(Some(gone.to_path_buf()))));
        click(cx, "fix-autostart");
        let want = view.read_with(cx, |v, _| {
            assert_eq!(v.autostart_stale, None);
            v.launch_exe.clone().unwrap()
        });
        assert_eq!(autostart::entry_exe(&paths.home, LaunchMode::Tray), Some(want));
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    #[gpui::test]
    fn test_alert_reports_on_its_button(cx: &mut TestAppContext) {
        let paths = home("test-alert");
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |_, cx| SettingsView::with_usb(p, Page::Hooks, false, cx));
        click(cx, "test-alert");
        assert!(paths.attention_file().exists());
        // No app-status.json: the app isn't running to pick it up.
        view.read_with(cx, |v, _| {
            assert_eq!(v.test_alert, Some(Err("Clawdmeter isn't running.".into())));
            assert!(v.hook_msg.is_none(), "no banner");
        });
        cx.executor().advance_clock(TEST_ALERT_FAILED);
        cx.run_until_parked();
        view.read_with(cx, |v, _| assert_eq!(v.test_alert, None));
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    #[gpui::test]
    fn alert_kinds_save_to_the_config(cx: &mut TestAppContext) {
        let paths = home("alerts");
        let p = paths.clone();
        let (_view, cx) = cx.add_window_view(move |_, cx| SettingsView::with_usb(p, Page::Hooks, false, cx));
        click(cx, "alert-idle");
        let text = std::fs::read_to_string(&paths.config_file).unwrap();
        assert!(text.contains("alert_on = permission, question, idle, elicitation"), "{text}");
        click(cx, "alert-permission");
        let text = std::fs::read_to_string(&paths.config_file).unwrap();
        assert!(text.contains("alert_on = question, idle, elicitation"), "{text}");
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    // Removing the account chosen for the device goes back to the latest
    // active one; removing another keeps the choice.
    #[gpui::test]
    fn removing_the_chosen_account_clears_the_choice(cx: &mut TestAppContext) {
        let paths = home("device-account");
        let (a, b, c) = (paths.home.join("acct"), paths.home.join("acct2"), paths.home.join("acct3"));
        std::fs::create_dir_all(&b).unwrap();
        std::fs::create_dir_all(&c).unwrap();
        let dirs = format!("config_dirs = {}, {}, {}\n", a.display(), b.display(), c.display());
        std::fs::write(&paths.config_file, format!("{dirs}device_account = ~/acct2\n")).unwrap();
        let p = paths.clone();
        let (_view, cx) = cx.add_window_view(move |_, cx| SettingsView::with_usb(p, Page::Accounts, false, cx));
        let config = || std::fs::read_to_string(&paths.config_file).unwrap();
        click(cx, "rm-2");
        assert!(config().contains("device_account = ~/acct2\n"), "{}", config());
        click(cx, "rm-1");
        assert!(!config().contains("device_account"), "{}", config());
        let _ = std::fs::remove_dir_all(&paths.home);
    }

    #[gpui::test]
    fn unreadable_accounts_are_counted_apart(cx: &mut TestAppContext) {
        let paths = home("unreadable");
        let (a, b) = (paths.home.join("acct"), paths.home.join("broken"));
        std::fs::create_dir_all(&b).unwrap();
        std::fs::write(b.join("settings.json"), "{ not json").unwrap();
        std::fs::write(&paths.config_file, format!("config_dirs = {}, {}\n", a.display(), b.display())).unwrap();
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |_, cx| SettingsView::with_usb(p, Page::Hooks, false, cx));
        click(cx, "install-all");
        click(cx, "apply-hooks");
        view.read_with(cx, |v, _| {
            assert_eq!((v.installed_hooks(), v.unreadable_hooks(), v.hook_accounts()), (1, 1, 2));
            assert_eq!(v.pending_hooks(), 0, "the broken file can't be fixed by installing");
        });
        let _ = std::fs::remove_dir_all(&paths.home);
    }
}
