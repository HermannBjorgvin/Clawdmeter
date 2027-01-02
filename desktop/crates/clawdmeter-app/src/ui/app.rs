//! The window's root: a sidebar of pages, or the setup wizard filling the
//! window. Child views ask for another page with [`Navigate`]; the tray and
//! second launches do it through `window-commands` ([`crate::ipc`]).

use std::path::PathBuf;
use std::sync::Arc;

use clawdmeter_core::Paths;
use gpui::{div, prelude::*, px, Context, Entity, SharedString, Window};

use super::decorations::{self, ButtonLayout};
use super::flasher::FlasherView;
use super::overview::OverviewView;
use super::settings::SettingsView;
use super::setup::{SetupEvent, SetupView};
use super::theme::{Theme, R_ITEM, R_PILL};
use super::update::UpdateView;
use super::widgets::{icon, update_pill};
use super::{chrome, Navigate, REFRESH};
use crate::{ipc, Page};

/// The app window.
pub struct AppView {
    page: Page,
    /// Dark appearance as last drawn.
    dark: Option<bool>,
    /// Header bar buttons as last drawn.
    layout: Arc<ButtonLayout>,
    /// The setup wizard fills the window.
    setup: bool,
    overview: Entity<OverviewView>,
    settings: Entity<SettingsView>,
    flasher: Entity<FlasherView>,
    update: Entity<UpdateView>,
    wizard: Entity<SetupView>,
}

impl AppView {
    /// Build every page and open on `page` (`Page::Setup`: the wizard).
    pub fn new(
        paths: Paths,
        page: Page,
        manifest: Option<PathBuf>,
        window: &mut Window,
        cx: &mut Context<Self>,
    ) -> Self {
        let overview = cx.new(|cx| OverviewView::new(paths.clone(), cx));
        let settings = cx.new(|cx| SettingsView::new(paths.clone(), Page::Device, cx));
        let flasher = cx.new(|cx| FlasherView::new(paths.clone(), manifest, cx));
        Self::build(paths, page, overview, settings, flasher, window, cx)
    }

    /// [`AppView::new`] from ready-made pages (tests and the demo swap the
    /// hardware out).
    pub fn build(
        paths: Paths,
        page: Page,
        overview: Entity<OverviewView>,
        settings: Entity<SettingsView>,
        flasher: Entity<FlasherView>,
        window: &mut Window,
        cx: &mut Context<Self>,
    ) -> Self {
        let wizard = cx.new(|cx| SetupView::new(paths.clone(), flasher.clone(), settings.clone(), cx));
        cx.subscribe(&overview, |v, _, n: &Navigate, cx| v.go(n.0, cx)).detach();
        cx.subscribe(&settings, |v, _, n: &Navigate, cx| v.go(n.0, cx)).detach();
        cx.subscribe(&flasher, |v, _, n: &Navigate, cx| v.go(n.0, cx)).detach();
        let update = cx.new(|cx| UpdateView::new(paths.clone(), cx));
        cx.subscribe(&update, |v, _, n: &Navigate, cx| v.go(n.0, cx)).detach();
        settings.update(cx, |s, cx| s.follow_update(update.clone(), cx));
        cx.subscribe(&wizard, |v, _, e: &SetupEvent, cx| match e {
            SetupEvent::Finished => {
                v.setup = false;
                v.go(Page::Overview, cx);
            }
        })
        .detach();
        // `show <page>` from the tray or a second launch.
        let p = paths;
        cx.spawn_in(window, async move |this, cx| loop {
            cx.background_executor().timer(REFRESH).await;
            let pages = ipc::take_window_commands(&p);
            let r = this.update_in(cx, |v, window, cx| {
                if let Some(page) = pages.last() {
                    v.go(*page, cx);
                    if !window.is_window_active() {
                        log::debug!(
                            "asked to show {}: raising the window (a Wayland compositor may refuse, \
                             and then a minimized window stays minimized)",
                            page.as_str()
                        );
                    }
                    window.activate_window();
                    // On macOS that only orders the window within this app,
                    // which stays behind the active one.
                    #[cfg(target_os = "macos")]
                    cx.activate(true);
                }
                // The desktop's button layout can change while we're open
                // (GNOME Tweaks).
                let layout = decorations::button_layout();
                if v.layout != layout {
                    log::debug!("header bar buttons now {layout:?}");
                    v.layout = layout;
                    cx.notify();
                }
                // Light/dark can change after the first frame (on X11 it
                // arrives from the settings portal). Polled rather than
                // observed: GPUI 0.2.2's X11 client redraws inside the portal
                // callback when someone observes it, and panics.
                let dark = Theme::for_appearance(window.appearance()).dark;
                if v.dark != Some(dark) {
                    v.dark = Some(dark);
                    cx.notify();
                }
            });
            if r.is_err() {
                break;
            }
        })
        .detach();
        let mut v = AppView {
            dark: None,
            layout: decorations::button_layout(),
            page: Page::Overview,
            setup: false,
            overview,
            settings,
            flasher,
            update,
            wizard,
        };
        v.go(page, cx);
        v
    }

    /// The Update page.
    pub fn update_view(&self) -> &Entity<UpdateView> {
        &self.update
    }

    /// The setup wizard.
    pub fn wizard(&self) -> &Entity<SetupView> {
        &self.wizard
    }

    /// The page on screen (`Page::Setup` while the wizard is up).
    pub fn page(&self) -> Page {
        if self.setup {
            Page::Setup
        } else {
            self.page
        }
    }

    /// Show `page`. `Page::Setup` starts the wizard over. While a board is
    /// being written the window stays put: other pages probe USB.
    pub fn go(&mut self, page: Page, cx: &mut Context<Self>) {
        if self.flasher.read(cx).flashing() && page != self.page() {
            return;
        }
        // An open account drop-down closes with any page switch (the tray's
        // `show <page>` included), as the Update page's menu does.
        self.overview.update(cx, |o, cx| {
            if o.account_menu_open() {
                o.set_account_menu_open(false);
                cx.notify();
            }
        });
        if page == Page::Setup {
            self.setup = true;
            self.wizard.update(cx, |w, cx| w.restart(cx));
        } else {
            if self.setup {
                // Leaving the wizard for a page counts as skipping it.
                self.wizard.update(cx, |w, cx| w.leave(cx));
            }
            self.setup = false;
            self.page = page;
            self.settings.update(cx, |s, cx| s.show(page, false, cx));
            self.flasher.update(cx, |f, cx| f.set_active(page == Page::Flash, cx));
            self.update.update(cx, |u, cx| u.set_active(page == Page::Update, cx));
        }
        cx.notify();
    }

    /// The footer's notice of a newer release, until it is skipped: a row
    /// that opens the Update page.
    fn update_notice(&self, t: &Theme, tag: &str, locked: bool, cx: &mut Context<Self>) -> impl IntoElement {
        let on = self.page == Page::Update;
        let enabled = on || !locked;
        update_pill(t, "app-update", tag, on, enabled)
            .mt(px(4.))
            .when(enabled && !on, |d| d.on_click(cx.listener(|v, _, _, cx| v.go(Page::Update, cx))))
    }

    fn nav_item(
        &self,
        t: &Theme,
        page: Page,
        badge: Option<SharedString>,
        locked: bool,
        cx: &mut Context<Self>,
    ) -> impl IntoElement {
        let on = page == self.page;
        let enabled = on || !locked;
        let text = t.text;
        div()
            .id(page.as_str())
            .group(page.as_str())
            .debug_selector(move || format!("nav-{}", page.as_str()))
            .flex()
            .items_center()
            .gap(px(10.))
            .h(px(32.))
            .px(px(10.))
            .rounded(px(R_ITEM))
            .text_color(match (on, enabled) {
                (true, _) => t.text,
                (false, true) => t.dim,
                (false, false) => t.mute,
            })
            .when(on, |d| d.bg(t.selected))
            .when(enabled && !on, |d| {
                d.cursor_pointer()
                    .hover(|s| s.bg(t.hover).text_color(t.text))
                    .on_click(cx.listener(move |v, _, _, cx| v.go(page, cx)))
            })
            .child(
                icon(
                    page_icon(page),
                    16.,
                    match (on, enabled) {
                        (true, _) => t.text,
                        (false, true) => t.dim,
                        (false, false) => t.mute,
                    },
                )
                .group_hover(page.as_str(), move |s| s.text_color(text)),
            )
            .child(div().flex_1().child(page.label()))
            .when_some(badge, |d, b| {
                d.child(
                    div()
                        .min_w(px(18.))
                        .px(px(5.))
                        .rounded(px(R_PILL))
                        .bg(t.selected)
                        .text_color(t.text)
                        .text_size(px(11.))
                        .flex()
                        .justify_center()
                        .child(b),
                )
            })
    }

    fn sidebar(&self, t: &Theme, cx: &mut Context<Self>) -> impl IntoElement {
        let pending_hooks = self.settings.read(cx).pending_hooks();
        let update = self.overview.read(cx).update_available();
        let locked = self.flasher.read(cx).flashing();
        let app_update = self.update.read(cx).announced().map(str::to_owned);
        let badge = |page: Page| -> Option<SharedString> {
            match page {
                Page::Hooks if pending_hooks > 0 => Some(pending_hooks.to_string().into()),
                Page::Flash if update => Some("1".into()),
                _ => None,
            }
        };
        let group = || div().flex().flex_col().gap(px(1.));
        let mut main = group();
        for page in [Page::Overview, Page::Device, Page::Flash] {
            main = main.child(self.nav_item(t, page, badge(page), locked, cx));
        }
        let mut claude = group().child(
            div().px(px(10.)).pt(px(18.)).pb(px(6.)).text_size(px(12.5)).text_color(t.mute).child("Claude Code"),
        );
        for page in [Page::Accounts, Page::Hooks] {
            claude = claude.child(self.nav_item(t, page, badge(page), locked, cx));
        }
        let footer = div()
            .flex()
            .flex_col()
            .gap(px(4.))
            .px(px(10.))
            .pt(px(12.))
            .text_size(px(12.))
            .text_color(t.mute)
            .child(
                div().flex().gap(px(4.)).whitespace_nowrap().child("Created by").child(
                    div()
                        .id("credit")
                        .debug_selector(|| "credit".into())
                        .text_color(t.dim)
                        .cursor_pointer()
                        .hover(|s| s.text_color(t.text).underline())
                        .on_click(|_, _, cx| cx.open_url(CREDIT_URL))
                        .child("@HermannBjorgvin"),
                ),
            )
            .child(format!("Version {}", crate::version()))
            .when_some(app_update, |d, tag| d.child(self.update_notice(t, &tag, locked, cx)));
        div()
            .flex()
            .flex_col()
            .w(px(super::SIDEBAR_W))
            .flex_shrink_0()
            .px(px(8.))
            .pt(px(12.))
            .pb(px(14.))
            .bg(t.bg)
            .border_r_1()
            .border_color(t.line)
            .child(main)
            .child(claude)
            .child(div().flex_1())
            .child(self.nav_item(t, Page::Settings, None, locked, cx))
            .child(footer)
    }
}

/// The author's profile, linked from the sidebar footer.
const CREDIT_URL: &str = "https://x.com/HermannBjorgvin";

/// The sidebar icon for a page.
fn page_icon(page: Page) -> &'static str {
    match page {
        Page::Overview => "gauge",
        Page::Device => "tablet",
        Page::Flash => "zap",
        Page::Accounts => "users",
        Page::Hooks => "webhook",
        Page::Settings => "settings",
        Page::Update => "arrow-down-to-line",
        Page::Setup => "rotate-ccw",
    }
}

impl Render for AppView {
    fn render(&mut self, window: &mut Window, cx: &mut Context<Self>) -> impl IntoElement {
        let t = Theme::for_appearance(window.appearance());
        let body = if self.setup {
            div().size_full().child(self.wizard.clone())
        } else {
            let content = match self.page {
                Page::Overview => self.overview.clone().into_any_element(),
                Page::Flash => self.flasher.clone().into_any_element(),
                Page::Update => self.update.clone().into_any_element(),
                _ => self.settings.clone().into_any_element(),
            };
            let header = match window.window_decorations() {
                gpui::Decorations::Client { .. } => px(super::HEADER_H),
                gpui::Decorations::Server => px(0.),
            };
            let page_h = window.viewport_size().height - header;
            div().size_full().flex().child(self.sidebar(&t, cx)).child(
                div()
                    .id("page")
                    .flex_1()
                    .min_w_0()
                    .h_full()
                    .overflow_y_scroll()
                    // At least the visible height, so a page can pin
                    // something to its foot; taller pages scroll.
                    .child(
                        div()
                            .flex()
                            .flex_col()
                            .min_h(page_h)
                            .max_w(px(super::PAGE_MAX_W))
                            .px(px(super::PAGE_PAD_X))
                            .pt(px(28.))
                            .pb(px(24.))
                            .child(content),
                    ),
            )
        };
        chrome(&t, window, cx, body)
    }
}

#[cfg(test)]
mod tests {
    use std::sync::Arc;

    use gpui::{Modifiers, TestAppContext, VisualTestContext};

    use super::*;
    use crate::ui::flasher::tests::FakeBoard;
    use crate::ui::overview::MOST_RECENT;
    use crate::ui::theme::FONT_DISPLAY;

    /// How wide `text` is on one line in `family` at `size` px.
    fn text_width(window: &Window, text: &str, family: &'static str, size: f32) -> f32 {
        let run = gpui::TextRun {
            len: text.len(),
            font: gpui::font(family),
            color: gpui::black(),
            background_color: None,
            underline: None,
            strikethrough: None,
        };
        let line = window.text_system().shape_line(SharedString::from(text.to_owned()), px(size), &[run], None);
        f32::from(line.width)
    }

    fn click(cx: &mut VisualTestContext, selector: &'static str) {
        cx.run_until_parked();
        let b = cx.debug_bounds(selector).unwrap_or_else(|| panic!("{selector} isn't on screen"));
        cx.simulate_click(b.center(), Modifiers::none());
        cx.run_until_parked();
    }

    #[gpui::test]
    fn sidebar_and_window_commands_switch_pages(cx: &mut TestAppContext) {
        let root = std::env::temp_dir().join(format!("cm-app-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&root);
        let paths = Paths::under(&root);
        std::fs::create_dir_all(&paths.state_dir).unwrap();
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |window, cx| {
            let overview = cx.new(|cx| OverviewView::new(p.clone(), cx));
            let settings = cx.new(|cx| SettingsView::with_usb(p.clone(), Page::Device, false, cx));
            let flasher = cx.new(|cx| FlasherView::with_hardware(p.clone(), None, Arc::new(FakeBoard::default()), cx));
            AppView::build(p, Page::Overview, overview, settings, flasher, window, cx)
        });
        click(cx, "nav-hooks");
        view.read_with(cx, |v, _| assert_eq!(v.page(), Page::Hooks));

        ipc::send_window_command(&paths, Page::Settings).unwrap();
        cx.executor().advance_clock(REFRESH * 2);
        cx.run_until_parked();
        view.read_with(cx, |v, _| assert_eq!(v.page(), Page::Settings));

        click(cx, "nav-overview");
        click(cx, "run-setup");
        view.read_with(cx, |v, _| assert_eq!(v.page(), Page::Setup));
        click(cx, "skip-setup");
        view.read_with(cx, |v, _| assert_eq!(v.page(), Page::Overview));
        assert!(!crate::onboarding::needed(&paths), "skipping counts as done");
        let _ = std::fs::remove_dir_all(&root);
    }

    #[gpui::test]
    fn a_newer_release_is_announced_until_skipped(cx: &mut TestAppContext) {
        let root = std::env::temp_dir().join(format!("cm-app-update-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&root);
        let paths = Paths::under(&root);
        std::fs::create_dir_all(&paths.state_dir).unwrap();
        let status = |latest: &str| {
            let snap = ipc::StatusSnapshot {
                updated_at: clawdmeter_core::unix_now(),
                latest_firmware: Some(latest.into()),
                ..Default::default()
            };
            ipc::write_status(&paths, &snap).unwrap();
        };
        status(crate::version());
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |window, cx| {
            let overview = cx.new(|cx| OverviewView::new(p.clone(), cx));
            let settings = cx.new(|cx| SettingsView::with_usb(p.clone(), Page::Device, false, cx));
            let flasher = cx.new(|cx| FlasherView::with_hardware(p.clone(), None, Arc::new(FakeBoard::default()), cx));
            AppView::build(p, Page::Overview, overview, settings, flasher, window, cx)
        });
        let update = view.read_with(cx, |v, _| v.update_view().clone());
        // Notes are given, so opening the page asks GitHub nothing.
        let notes = |tag: &str| {
            vec![clawdmeter_flash::release::ReleaseNotes {
                tag: tag.into(),
                published: "2026-11-10".into(),
                body: "## New\n- A thing".into(),
            }]
        };
        update.update(cx, |u, _| {
            u.offer(true);
            u.set_package(None);
            u.show_notes("v999.0.0", notes("v999.0.0"));
        });
        cx.run_until_parked();
        assert!(cx.debug_bounds("app-update").is_none(), "this version is the latest");

        // Off screen, the page looks every few seconds.
        status("v999.0.0");
        cx.executor().advance_clock(REFRESH * 12);
        cx.run_until_parked();
        click(cx, "app-update");
        view.read_with(cx, |v, _| assert_eq!(v.page(), Page::Update));
        assert!(cx.debug_bounds("update-download").is_some());

        click(cx, "update-skip");
        view.read_with(cx, |v, _| assert_eq!(v.page(), Page::Overview));
        // (gpui 0.2.2 never forgets a `debug_bounds` entry, so the footer row
        // going away can only be checked through what it is drawn from.)
        update.read_with(cx, |u, _| {
            assert_eq!(u.available(), Some("v999.0.0"), "still there for Settings to open");
            assert_eq!(u.announced(), None);
        });
        let saved = clawdmeter_core::Settings::load(&paths).unwrap().skipped_update;
        assert_eq!(saved.as_deref(), Some("v999.0.0"));

        // The release after the skipped one is announced again.
        status("v999.1.0");
        update.update(cx, |u, _| u.show_notes("v999.1.0", notes("v999.1.0")));
        cx.executor().advance_clock(REFRESH * 12);
        cx.run_until_parked();
        update.read_with(cx, |u, _| assert_eq!(u.announced(), Some("v999.1.0")));

        // With "Check for updates" off, a release found before isn't offered.
        crate::ui::settings::write_settings(&paths, |s, _| s.update_check = false).unwrap();
        cx.executor().advance_clock(REFRESH * 12);
        cx.run_until_parked();
        update.read_with(cx, |u, _| assert_eq!((u.available(), u.announced()), (None, None)));

        // A skipped release is still there beside the Settings heading.
        crate::ui::settings::write_settings(&paths, |s, _| {
            s.update_check = true;
            s.skipped_update = Some("v999.1.0".into());
        })
        .unwrap();
        cx.executor().advance_clock(REFRESH * 12);
        cx.run_until_parked();
        update.read_with(cx, |u, _| assert_eq!((u.available(), u.announced()), (Some("v999.1.0"), None)));
        view.update(cx, |v, cx| v.go(Page::Settings, cx));
        click(cx, "settings-app-update");
        view.read_with(cx, |v, _| assert_eq!(v.page(), Page::Update));
        let _ = std::fs::remove_dir_all(&root);
    }

    // The Flash page follows an update of a firmware whose version is short
    // (a release) or long enough to wrap in the log under the bar (a CI
    // build): the bar's fill is the update's share of its width in both.
    #[gpui::test]
    fn the_progress_bar_fills_above_text_that_wraps(cx: &mut TestAppContext) {
        let root = std::env::temp_dir().join(format!("cm-app-bar-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&root);
        let paths = Paths::under(&root);
        std::fs::create_dir_all(&paths.state_dir).unwrap();
        for version in ["v3.0.0", "v3.0.0-ci.0123456789abcdef0123456789abcdef0123456789abcdef"] {
            let snap = ipc::StatusSnapshot {
                updated_at: clawdmeter_core::unix_now(),
                link: "connected".into(),
                firmware_update: Some(ipc::UpdateSnapshot {
                    id: 1,
                    state: "sending".into(),
                    version: version.into(),
                    done: 40,
                    total: 100,
                    error: None,
                    reinstall: false,
                }),
                ..Default::default()
            };
            ipc::write_status(&paths, &snap).unwrap();
            let p = paths.clone();
            let (_view, cx) = cx.add_window_view(move |window, cx| {
                let overview = cx.new(|cx| OverviewView::new(p.clone(), cx));
                let settings = cx.new(|cx| SettingsView::with_usb(p.clone(), Page::Device, false, cx));
                let board = Arc::new(FakeBoard::default());
                let flasher = cx.new(|cx| FlasherView::with_hardware(p.clone(), None, board, cx));
                AppView::build(p, Page::Flash, overview, settings, flasher, window, cx)
            });
            cx.simulate_resize(gpui::size(px(880.), px(640.)));
            cx.executor().advance_clock(REFRESH);
            cx.run_until_parked();
            let bar = cx.debug_bounds("bar").expect("the bar").size.width;
            let fill = cx.debug_bounds("bar-fill").expect("its fill").size.width;
            assert!((fill - bar * 0.4).abs() <= px(1.), "{version}: {fill:?} of {bar:?}");
        }
        let _ = std::fs::remove_dir_all(&root);
    }

    // The Overview's meters keep their fill in a narrow window, where the
    // firmware notice under them wraps.
    #[gpui::test]
    fn the_meters_fill_above_a_notice_that_wraps(cx: &mut TestAppContext) {
        let root = std::env::temp_dir().join(format!("cm-app-meters-{}", std::process::id()));
        let claude = root.join(".claude");
        let config = format!("config_dirs = {}\ncodex_dirs =\n", claude.display());
        let (paths, _view, overview, cx) = overview_window(cx, &root, &config, &claude);
        let snap = ipc::StatusSnapshot {
            updated_at: clawdmeter_core::unix_now(),
            account: Some(claude.display().to_string()),
            link: "connected".into(),
            session_pct: Some(34),
            week_pct: Some(62),
            window_started: true,
            // The longest one the notice takes, so it wraps whatever else it says.
            latest_firmware: Some("3.0.0-ci.0123456789abcdef0123456789abcde".into()),
            device_firmware: Some("2.9.1".into()),
            device_env: Some("waveshare_amoled_216".into()),
            device_ver: Some("v2.9.1".into()),
            device_ota: Some(true),
            ..Default::default()
        };
        ipc::write_status(&paths, &snap).unwrap();
        for width in [1200., 720.] {
            cx.simulate_resize(gpui::size(px(width), px(640.)));
            cx.executor().advance_clock(REFRESH * 2);
            cx.run_until_parked();
            assert!(overview.read_with(cx, |o, _| o.update_available()), "the notice is there");
            for (track, fill, share) in
                [("meter-Session", "meter-fill-Session", 0.34), ("meter-Weekly", "meter-fill-Weekly", 0.62)]
            {
                let bar = cx.debug_bounds(track).expect(track).size.width;
                let fill = cx.debug_bounds(fill).expect(fill).size.width;
                assert!((fill - bar * share).abs() <= px(1.), "{track} at {width} px: {fill:?} of {bar:?}");
            }
        }
        let _ = std::fs::remove_dir_all(&root);
    }

    /// The app window on the Overview, under `root`, with `config` and a
    /// status showing `shown`.
    fn overview_window<'a>(
        cx: &'a mut TestAppContext,
        root: &std::path::Path,
        config: &str,
        shown: &std::path::Path,
    ) -> (Paths, Entity<AppView>, Entity<OverviewView>, &'a mut VisualTestContext) {
        let _ = std::fs::remove_dir_all(root);
        let paths = Paths::under(root);
        std::fs::create_dir_all(&paths.state_dir).unwrap();
        std::fs::write(&paths.config_file, config).unwrap();
        let snap = ipc::StatusSnapshot {
            updated_at: clawdmeter_core::unix_now(),
            account: Some(shown.display().to_string()),
            ..Default::default()
        };
        ipc::write_status(&paths, &snap).unwrap();
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |window, cx| {
            let overview = cx.new(|cx| OverviewView::new(p.clone(), cx));
            let settings = cx.new(|cx| SettingsView::with_usb(p.clone(), Page::Device, false, cx));
            let flasher = cx.new(|cx| FlasherView::with_hardware(p.clone(), None, Arc::new(FakeBoard::default()), cx));
            AppView::build(p, Page::Overview, overview, settings, flasher, window, cx)
        });
        let overview = view.read_with(cx, |v, _| v.overview.clone());
        (paths, view, overview, cx)
    }

    // With two or more accounts, the Overview's drop-down picks the one the
    // device shows: a folder, or back to Most recent. Escape or a
    // click outside closes it.
    #[gpui::test]
    fn the_overview_picks_the_device_account(cx: &mut TestAppContext) {
        let root = std::env::temp_dir().join(format!("cm-app-device-account-{}", std::process::id()));
        let (claude, codex) = (root.join("acct"), root.join("cx"));
        let config = format!("config_dirs = {}\ncodex_dirs = {}\n", claude.display(), codex.display());
        let (paths, view, overview, cx) = overview_window(cx, &root, &config, &claude);
        let saved = || clawdmeter_core::Settings::load(&paths).unwrap().device_account;
        let open = |cx: &mut VisualTestContext| overview.read_with(cx, |o, _| o.account_menu_open());

        click(cx, "device-account");
        assert!(open(cx));
        click(cx, "device-account-1");
        assert!(!open(cx), "a pick closes it");
        assert_eq!(saved(), Some(codex.clone()));
        assert!(std::fs::read_to_string(&paths.config_file).unwrap().contains("device_account = ~/cx\n"));
        click(cx, "device-account");
        click(cx, "device-account-auto");
        assert_eq!(saved(), None);
        assert!(!std::fs::read_to_string(&paths.config_file).unwrap().contains("device_account"));

        click(cx, "device-account");
        cx.simulate_keystrokes("escape");
        assert!(!open(cx), "Escape closes it");
        click(cx, "device-account");
        click(cx, "nav-accounts");
        assert!(!open(cx), "a click outside closes it");
        view.read_with(cx, |v, _| assert_eq!(v.page(), Page::Overview, "and doesn't land on what's under it"));
        click(cx, "device-account");
        view.update(cx, |v, cx| v.go(Page::Settings, cx));
        assert!(!open(cx), "a page switch (the tray's `show settings`) closes it");
        let _ = std::fs::remove_dir_all(&root);
    }

    // In the narrowest window, with a long folder chosen, the drop-down's
    // label gives way: the compact header (Clawd at 3 px cells) keeps the
    // whole title, the drop-down starts after it and the refresh button
    // stays in the window.
    #[gpui::test]
    fn a_long_choice_truncates_in_a_narrow_window(cx: &mut TestAppContext) {
        let root = std::env::temp_dir().join(format!("cm-app-narrow-{}", std::process::id()));
        let (claude, long) = (root.join("acct"), root.join(".claude-work-account-with-a-long-name"));
        let config = format!(
            "config_dirs = {}, {}\ncodex_dirs =\ndevice_account = {}\n",
            claude.display(),
            long.display(),
            long.display()
        );
        let (_paths, _view, _overview, cx) = overview_window(cx, &root, &config, &claude);
        cx.simulate_resize(gpui::size(px(720.), px(640.)));
        cx.run_until_parked();
        let menu = cx.debug_bounds("device-account").expect("the drop-down");
        let refresh = cx.debug_bounds("refresh").expect("the refresh button");
        let title = cx.debug_bounds("overview-title").expect("the title");
        let whole = cx.update(|window, _| text_width(window, "Searching...", FONT_DISPLAY, 24.));
        assert!(f32::from(title.size.width) >= whole, "{title:?} cuts \"Searching...\" ({whole} px)");
        assert!(menu.left() >= title.right(), "{menu:?} runs into the title {title:?}");
        assert!(refresh.right() <= px(720. - 32.), "{refresh:?}");
        let clawd = cx.debug_bounds("header-clawd").expect("Clawd");
        assert_eq!(clawd.size.width, px(72.), "compact below 760 px");
        let _ = std::fs::remove_dir_all(&root);
    }

    // What the header's one-line texts draw (`widgets::one_line`): with
    // gpui 0.2.2's own ellipsis the drop-down drew "Mos" and the account
    // line "~/." in any window. With two accounts and a long folder, the
    // account line gives way to the drop-down, which reads "Most recent"
    // in full from the default window up and keeps "Most" in the narrowest
    // (the test's text system is wider than the real fonts, which fit it
    // whole there too); each text is whole or a prefix ending in "…".
    // Narrow, wide, then narrow again, as a resize goes.
    #[gpui::test]
    fn the_header_lines_draw_whole_or_with_an_ellipsis(cx: &mut TestAppContext) {
        use crate::ui::widgets::drawn;
        let root = std::env::temp_dir().join(format!("cm-app-ellipsis-{}", std::process::id()));
        let (claude, codex) = (root.join(".claude-personal"), root.join(".codex"));
        let config = format!("config_dirs = {}\ncodex_dirs = {}\n", claude.display(), codex.display());
        let (paths, _view, _overview, cx) = overview_window(cx, &root, &config, &claude);
        let now = clawdmeter_core::unix_now();
        let snap = ipc::StatusSnapshot {
            updated_at: now,
            account: Some(claude.display().to_string()),
            link: "connected".into(),
            read_at: Some(now - 120),
            ..Default::default()
        };
        ipc::write_status(&paths, &snap).unwrap();
        cx.executor().advance_clock(REFRESH * 2);
        cx.run_until_parked();
        let sub = "~/.claude-personal · updated 2 min ago";
        let whole_or_cut = |full: &str, at: f32| {
            let shown = drawn(full).unwrap_or_else(|| panic!("{full:?} not drawn at {at} px"));
            let kept = shown.strip_suffix('…').unwrap_or_else(|| {
                assert_eq!(shown, full, "at {at} px");
                &shown
            });
            assert!(full.starts_with(kept), "at {at} px {full:?} drew {shown:?}");
            shown
        };
        for width in [720., 1200., 880., 720.] {
            crate::ui::widgets::forget_drawn();
            cx.simulate_resize(gpui::size(px(width), px(640.)));
            cx.run_until_parked();
            let label = whole_or_cut(MOST_RECENT, width);
            if width >= 880. {
                assert_eq!(label, MOST_RECENT, "at {width} px");
            } else {
                assert!(label.starts_with("Most"), "at {width} px the drop-down drew {label:?}");
            }
            let line = whole_or_cut(sub, width);
            if width >= 1200. {
                assert_eq!(line, sub, "at {width} px");
            }
        }
        let _ = std::fs::remove_dir_all(&root);
    }

    // With one account, a long headline beside a long refresh note: the
    // note gives way (it's cut short) and the refresh button stays at the
    // page's right edge.
    #[gpui::test]
    fn the_note_gives_way_before_the_title(cx: &mut TestAppContext) {
        let root = std::env::temp_dir().join(format!("cm-app-long-title-{}", std::process::id()));
        let claude = root.join("acct");
        let config = format!("config_dirs = {}\ncodex_dirs =\n", claude.display());
        let (paths, _view, _overview, cx) = overview_window(cx, &root, &config, &claude);
        let now = clawdmeter_core::unix_now();
        let snap = ipc::StatusSnapshot {
            updated_at: now,
            account: Some(claude.display().to_string()),
            link: "connected".into(),
            tray: "Stale".into(),
            read_at: Some(now - 120),
            paused_until: Some(now + 3_600),
            ..Default::default()
        };
        ipc::write_status(&paths, &snap).unwrap();
        cx.executor().advance_clock(REFRESH);
        cx.run_until_parked();
        for width in [880., 720.] {
            cx.simulate_resize(gpui::size(px(width), px(640.)));
            cx.run_until_parked();
            let title = cx.debug_bounds("overview-title").expect("the title");
            let note = cx.debug_bounds("refresh-note").expect("the pause note");
            assert!(note.left() >= title.right(), "{note:?} runs into the title at {width} px");
            let refresh = cx.debug_bounds("refresh").expect("the refresh button");
            assert_eq!(refresh.right(), px(width - 32.), "at {width} px");
        }
        let _ = std::fs::remove_dir_all(&root);
    }

    // Waiting out the gap between checks, the refresh note reads the same as
    // the tray's; a narrow window has no room for the first word.
    #[gpui::test]
    fn the_refresh_note_is_shorter_in_a_narrow_window(cx: &mut TestAppContext) {
        use crate::ui::widgets::drawn;
        let root = std::env::temp_dir().join(format!("cm-app-short-note-{}", std::process::id()));
        let claude = root.join("acct");
        let config = format!("config_dirs = {}\ncodex_dirs =\n", claude.display());
        let (paths, _view, _overview, cx) = overview_window(cx, &root, &config, &claude);
        let now = clawdmeter_core::unix_now();
        let snap = ipc::StatusSnapshot {
            updated_at: now,
            account: Some(claude.display().to_string()),
            link: "connected".into(),
            read_at: Some(now - 60),
            refresh_at: Some(now + 3_640),
            ..Default::default()
        };
        ipc::write_status(&paths, &snap).unwrap();
        cx.executor().advance_clock(REFRESH * 2);
        cx.run_until_parked();
        for (width, long) in [(880., true), (720., false)] {
            crate::ui::widgets::forget_drawn();
            cx.simulate_resize(gpui::size(px(width), px(640.)));
            cx.run_until_parked();
            assert_eq!(drawn("Check again in 1 h 0 min").is_some(), long, "at {width} px");
            assert_eq!(drawn("Again in 1 h 0 min").is_some(), !long, "at {width} px");
        }
        let _ = std::fs::remove_dir_all(&root);
    }

    // Looking for the board, the header reads "Searching" and its dots
    // (`widgets::Dots`) count up without changing its width. On either side
    // of the compact header's switch (760 px) and in the narrowest window,
    // the lines under the title and under the drop-down share a baseline.
    #[gpui::test]
    fn the_overview_header_searches_and_lines_up(cx: &mut TestAppContext) {
        let root = std::env::temp_dir().join(format!("cm-app-searching-{}", std::process::id()));
        let (claude, work) = (root.join("acct"), root.join("work"));
        let config = format!("config_dirs = {}, {}\ncodex_dirs =\n", claude.display(), work.display());
        let (paths, _view, _overview, cx) = overview_window(cx, &root, &config, &claude);
        let now = clawdmeter_core::unix_now();
        let snap = ipc::StatusSnapshot {
            updated_at: now,
            account: Some(claude.display().to_string()),
            link: "searching".into(),
            read_at: Some(now - 60),
            refresh_at: Some(now + 600),
            ..Default::default()
        };
        ipc::write_status(&paths, &snap).unwrap();
        cx.executor().advance_clock(REFRESH);
        cx.run_until_parked();
        let title = cx.debug_bounds("searching").expect("Searching");
        for _ in 0..3 {
            cx.executor().advance_clock(std::time::Duration::from_millis(400));
            cx.run_until_parked();
            assert_eq!(cx.debug_bounds("searching"), Some(title), "the same width");
        }
        for width in [880., 760., 759., 720.] {
            cx.simulate_resize(gpui::size(px(width), px(640.)));
            cx.run_until_parked();
            let sub = cx.debug_bounds("header-sub").expect("the account line");
            let note = cx.debug_bounds("refresh-note").expect("the refresh note");
            assert_eq!((sub.top(), sub.size.height), (note.top(), note.size.height), "at {width} px");
            let clawd = cx.debug_bounds("header-clawd").expect("Clawd").size.width;
            assert_eq!(clawd, px(if width < 760. { 72. } else { 96. }), "Clawd at {width} px");
        }
        let _ = std::fs::remove_dir_all(&root);
    }

    // Fable's number at the right of the Weekly reset line: its (i) explains
    // the strip on hover, and the number itself has no tooltip. (No reading
    // first: gpui's test frames keep the bounds of elements that are gone.)
    #[gpui::test]
    fn the_fable_number_explains_itself_from_its_info_icon(cx: &mut TestAppContext) {
        let root = std::env::temp_dir().join(format!("cm-app-fable-{}", std::process::id()));
        let claude = root.join("acct");
        let config = format!("config_dirs = {}\ncodex_dirs =\n", claude.display());
        let (paths, _view, overview, cx) = overview_window(cx, &root, &config, &claude);
        let now = clawdmeter_core::unix_now();
        let snap = ipc::StatusSnapshot {
            updated_at: now,
            account: Some(claude.display().to_string()),
            link: "connected".into(),
            read_at: Some(now - 60),
            no_session_limit: true,
            week_pct: Some(91),
            week_resets_at: Some(now + 86_400),
            ..Default::default()
        };
        // No Fable reading: no number, no icon.
        ipc::write_status(&paths, &snap).unwrap();
        cx.executor().advance_clock(REFRESH);
        cx.run_until_parked();
        assert_eq!(overview.read_with(cx, |o, _| o.read_week_pct()), Some(91), "the week is drawn");
        assert!(cx.debug_bounds("fable-note").is_none() && cx.debug_bounds("fable-info").is_none());
        ipc::write_status(&paths, &ipc::StatusSnapshot { fable_pct: Some(100), ..snap }).unwrap();
        cx.executor().advance_clock(REFRESH);
        cx.run_until_parked();
        let note = cx.debug_bounds("fable-note").expect("Fable's number");
        let info = cx.debug_bounds("fable-info").expect("its info icon");
        assert!(info.left() > note.left() && info.right() <= note.right(), "the icon ends the note");
        let hover = |cx: &mut gpui::VisualTestContext, at| {
            cx.simulate_mouse_move(at, None, Modifiers::none());
            cx.executor().advance_clock(std::time::Duration::from_secs(1));
            cx.run_until_parked();
            cx.debug_bounds("tooltip").is_some()
        };
        // The dot and the number first: once a tooltip has shown, its bounds
        // stay.
        assert!(!hover(cx, gpui::point(note.left() + px(2.), note.center().y)), "not on the dot");
        assert!(!hover(cx, gpui::point(info.left() - px(20.), note.center().y)), "not on the number");
        assert!(hover(cx, info.center()), "on the (i)");
        let _ = std::fs::remove_dir_all(&root);
    }

    // The chime on this computer: a bell and a switch at the page's foot,
    // the heading as their tooltip; the switch saves `desktop_chime`.
    #[gpui::test]
    fn the_overview_switches_the_desktop_chime(cx: &mut TestAppContext) {
        let root = std::env::temp_dir().join(format!("cm-app-chime-{}", std::process::id()));
        let claude = root.join("acct");
        let config = format!("config_dirs = {}\ncodex_dirs =\n", claude.display());
        let (paths, _view, _overview, cx) = overview_window(cx, &root, &config, &claude);
        cx.run_until_parked();
        let switch = cx.debug_bounds("desktop-chime").expect("the switch");
        cx.simulate_mouse_move(switch.center(), None, Modifiers::none());
        cx.executor().advance_clock(std::time::Duration::from_secs(1));
        cx.run_until_parked();
        assert!(cx.debug_bounds("tooltip").is_some(), "hovering the switch names it");
        let on = || clawdmeter_core::Settings::load(&paths).unwrap().desktop_chime;
        let before = on();
        click(cx, "desktop-chime");
        assert_eq!(on(), !before);
        click(cx, "desktop-chime");
        assert_eq!(on(), before);
        let _ = std::fs::remove_dir_all(&root);
    }

    // A long title ("Bluetooth unavailable") beside the refresh note never
    // runs under the controls, with one account or several, in the default
    // and the narrowest window: the note gives way first, and the title
    // keeps at least 150 px.
    #[gpui::test]
    fn a_long_title_stays_clear_of_the_controls(cx: &mut TestAppContext) {
        for several in [false, true] {
            let root = std::env::temp_dir().join(format!("cm-app-title-{several}-{}", std::process::id()));
            let (claude, work) = (root.join("acct"), root.join("work"));
            let dirs = if several {
                format!("{}, {}", claude.display(), work.display())
            } else {
                claude.display().to_string()
            };
            let config = format!("config_dirs = {dirs}\ncodex_dirs =\n");
            let (paths, _view, _overview, cx) = overview_window(cx, &root, &config, &claude);
            // No Bluetooth, and a refresh that has to wait.
            let snap = ipc::StatusSnapshot {
                updated_at: clawdmeter_core::unix_now(),
                account: Some(claude.display().to_string()),
                link: "no_adapter".into(),
                tray: "Searching".into(),
                refresh_at: Some(clawdmeter_core::unix_now() + 100),
                ..Default::default()
            };
            ipc::write_status(&paths, &snap).unwrap();
            cx.executor().advance_clock(REFRESH * 2);
            cx.run_until_parked();
            for width in [880., 720.] {
                cx.simulate_resize(gpui::size(px(width), px(640.)));
                cx.run_until_parked();
                let title = cx.debug_bounds("overview-title").expect("the title");
                let note = cx.debug_bounds("refresh-note").expect("the note");
                let refresh = cx.debug_bounds("refresh").expect("the refresh button");
                let at = format!("several {several}, {width} px");
                let controls_left = if several {
                    cx.debug_bounds("device-account").expect("the drop-down").left()
                } else {
                    note.left()
                };
                assert!(title.right() <= controls_left, "{at}: {title:?} runs under the controls");
                assert!(title.size.width >= px(150.), "{at}: {title:?}");
                assert!(refresh.right() <= px(width), "{at}: {refresh:?}");
            }
            let _ = std::fs::remove_dir_all(&root);
        }
    }

    // With one account there's nothing to pick: no drop-down.
    #[gpui::test]
    fn one_account_has_no_drop_down(cx: &mut TestAppContext) {
        let root = std::env::temp_dir().join(format!("cm-app-one-account-{}", std::process::id()));
        let claude = root.join("acct");
        let config = format!("config_dirs = {}\ncodex_dirs =\n", claude.display());
        let (_paths, _view, _overview, cx) = overview_window(cx, &root, &config, &claude);
        cx.run_until_parked();
        assert!(cx.debug_bounds("device-account").is_none());
        let _ = std::fs::remove_dir_all(&root);
    }

    #[gpui::test]
    fn firmware_nudge_can_be_skipped(cx: &mut TestAppContext) {
        let root = std::env::temp_dir().join(format!("cm-app-fw-skip-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&root);
        let paths = Paths::under(&root);
        std::fs::create_dir_all(&paths.state_dir).unwrap();
        let status = |latest: &str| {
            let snap = ipc::StatusSnapshot {
                updated_at: clawdmeter_core::unix_now(),
                latest_firmware: Some(latest.into()),
                device_firmware: Some("v1.0.0".into()),
                ..Default::default()
            };
            ipc::write_status(&paths, &snap).unwrap();
        };
        status("v3.99.0");
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |window, cx| {
            let overview = cx.new(|cx| OverviewView::new(p.clone(), cx));
            let settings = cx.new(|cx| SettingsView::with_usb(p.clone(), Page::Device, false, cx));
            let flasher = cx.new(|cx| FlasherView::with_hardware(p.clone(), None, Arc::new(FakeBoard::default()), cx));
            AppView::build(p, Page::Overview, overview, settings, flasher, window, cx)
        });
        let overview = view.read_with(cx, |v, _| v.overview.clone());
        overview.read_with(cx, |o, _| assert!(o.update_available()));

        click(cx, "skip-firmware");
        overview.read_with(cx, |o, _| assert!(!o.update_available(), "no nudge and no Flash badge"));
        let saved = clawdmeter_core::Settings::load(&paths).unwrap().skipped_firmware;
        assert_eq!(saved.as_deref(), Some("v3.99.0"));

        // The same release written without its `v` is still skipped.
        status("3.99.0");
        cx.executor().advance_clock(REFRESH * 2);
        cx.run_until_parked();
        overview.read_with(cx, |o, _| assert!(!o.update_available()));

        // A later release nudges again.
        status("v3.99.1");
        cx.executor().advance_clock(REFRESH * 2);
        cx.run_until_parked();
        overview.read_with(cx, |o, _| assert!(o.update_available()));
        let _ = std::fs::remove_dir_all(&root);
    }

    #[gpui::test]
    fn linux_picks_a_package_from_a_menu(cx: &mut TestAppContext) {
        use clawdmeter_flash::release::{AppPackage, ReleaseNotes};
        let root = std::env::temp_dir().join(format!("cm-app-linux-menu-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&root);
        let paths = Paths::under(&root);
        std::fs::create_dir_all(&paths.state_dir).unwrap();
        let snap = ipc::StatusSnapshot {
            updated_at: clawdmeter_core::unix_now(),
            latest_firmware: Some("v999.0.0".into()),
            ..Default::default()
        };
        ipc::write_status(&paths, &snap).unwrap();
        let p = paths.clone();
        let (view, cx) = cx.add_window_view(move |window, cx| {
            let overview = cx.new(|cx| OverviewView::new(p.clone(), cx));
            let settings = cx.new(|cx| SettingsView::with_usb(p.clone(), Page::Device, false, cx));
            let flasher = cx.new(|cx| FlasherView::with_hardware(p.clone(), None, Arc::new(FakeBoard::default()), cx));
            AppView::build(p, Page::Overview, overview, settings, flasher, window, cx)
        });
        let update = view.read_with(cx, |v, _| v.update_view().clone());
        update.update(cx, |u, _| {
            u.offer(true);
            u.set_choices(AppPackage::for_linux("x86_64"), Some(AppPackage::Deb), false);
            let notes = ReleaseNotes { tag: "v999.0.0".into(), published: String::new(), body: String::new() };
            u.show_notes("v999.0.0", vec![notes]);
        });
        cx.executor().advance_clock(REFRESH * 2);
        click(cx, "app-update");
        view.read_with(cx, |v, _| assert_eq!(v.page(), Page::Update));
        // The menu button's label, in a block parent, is drawn whole.
        let drawn = crate::ui::widgets::drawn;
        assert_eq!(drawn("Download 999.0.0").as_deref(), Some("Download 999.0.0"));

        click(cx, "update-download");
        update.read_with(cx, |u, _| assert!(u.menu_open()));
        assert!(cx.debug_bounds("update-menu-deb").is_some());
        assert!(cx.debug_bounds("update-menu-appimage").is_some());
        // A click anywhere else closes it, and goes no further: not to the
        // sidebar item under it.
        click(cx, "nav-overview");
        update.read_with(cx, |u, _| assert!(!u.menu_open()));
        view.read_with(cx, |v, _| assert_eq!(v.page(), Page::Update));

        click(cx, "update-download");
        update.read_with(cx, |u, _| assert!(u.menu_open()));
        cx.simulate_keystrokes("escape");
        update.read_with(cx, |u, _| assert!(!u.menu_open(), "Escape closes it"));

        // After a failed download the menu is back, to try another package.
        update.update(cx, |u, _| u.show_download_state("v999.0.0", "failed"));
        click(cx, "update-download");
        update.read_with(cx, |u, _| assert!(u.menu_open()));
        assert_eq!(drawn("Try again").as_deref(), Some("Try again"));
        let _ = std::fs::remove_dir_all(&root);
    }
}
