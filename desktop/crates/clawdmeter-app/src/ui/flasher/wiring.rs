//! Opt-in USB setup for a hand-wired display. The draft only lives here.
//! The board's own profile is the starting point for edits and reinstalls.

use clawdmeter_flash::diy::{Controller, Panel};
use gpui::{canvas, fill, point, rgb, size, Bounds, Corner, FocusHandle, KeyDownEvent, Pixels, ScrollHandle};

use super::*;
use crate::art::{cell_rgb, idle_cell, IDLE_H, IDLE_W};
use crate::ui::widgets::{menu_button, menu_row, popover_menu, segmented, toggle};

const SCREEN_WIDTH: f32 = 352.;

#[derive(Default, PartialEq, Eq)]
pub(super) enum Help {
    #[default]
    Closed,
    Open,
    Copied,
}

#[derive(Clone, Copy)]
pub(super) enum Missing {
    Controller,
    Connection(Option<Controller>),
    Screen(Controller),
}

impl Missing {
    fn prompt(self) -> String {
        let request = match self {
            Self::Controller => "Help me add a controller profile for my board. Ask for the exact board and chip, flash size, USB interface and a pinout or product link.".to_owned(),
            Self::Connection(controller) => format!(
                "Flash cannot identify my {}. Ask for its exact model, operating system, USB connection and the error I see. Check USB detection and existing support before proposing a controller profile.",
                controller.map_or("board", Controller::name)
            ),
            Self::Screen(controller) => format!(
                "Help me add a screen profile for my {}. Ask for the screen model, driver, resolution, bus and a datasheet or product link. Verify initialization, offsets and rotation.",
                controller.name()
            ),
        };
        format!("{request}\n\nUse https://github.com/HermannBjorgvin/Clawdmeter. Read docs/porting/adding-a-board.md and firmware/src/boards/diy_esp32/catalog.def. \
            Check whether an existing profile works first. If a new one is needed, verify compatibility and pin constraints from the documentation. \
            Ask me about missing details instead of guessing. Implement the smallest compatible change, preserve existing profile IDs, run the relevant tests and show me the diff. \
            Leave flashing and publishing to me.")
    }
}

#[derive(Clone, Copy, PartialEq, Eq)]
enum Menu {
    Screen,
    Pin(usize),
}

pub(super) struct Editor {
    pub(super) profile: Profile,
    menu: Option<Menu>,
    screens: Vec<Panel>,
    screen_row: usize,
    scroll: ScrollHandle,
    focus: FocusHandle,
}

pub(super) fn panel_label(p: Profile) -> String {
    let (w, h) = p.panel.size();
    let label = format!("{} · {w}×{h}", p.panel.name());
    match p.panel.variant() {
        Some(size) => format!("{label} · {size}"),
        None => label,
    }
}

fn bus(panel: Panel) -> &'static str {
    if panel.qspi() {
        "QSPI"
    } else {
        "SPI"
    }
}

fn screen_label(p: Profile) -> String {
    let shape = if p.panel.round() && p.panel.variant().is_none() { " round" } else { "" };
    format!("{}{shape} · {}", panel_label(p), bus(p.panel))
}

fn pin_label(pin: u8) -> String {
    if pin == 255 {
        "None".into()
    } else {
        format!("GPIO {pin}")
    }
}

// The family identifies the chip. Module shapes and connectors vary by vendor.
fn controller_symbol(c: Controller) -> gpui::Div {
    let mark = match c {
        Controller::Esp32 => "32",
        Controller::S3 => "S3",
        Controller::C6 => "C6",
    };
    let contacts = |vertical: bool| {
        div().flex().gap(px(4.)).when(vertical, |d| d.flex_col()).children((0..8).map(|_| {
            div().rounded(px(1.)).bg(rgb(0xc5a36a)).w(px(if vertical { 6. } else { 3. })).h(px(if vertical {
                3.
            } else {
                6.
            }))
        }))
    };
    div()
        .flex()
        .flex_col()
        .items_center()
        .my(px(10.))
        .child(contacts(false))
        .child(
            div()
                .flex()
                .items_center()
                .child(contacts(true))
                .child(
                    div()
                        .relative()
                        .size(px(70.))
                        .bg(rgb(0x23282c))
                        .rounded(px(6.))
                        .border_2()
                        .border_color(rgb(0x454c52))
                        .flex()
                        .items_center()
                        .justify_center()
                        .child(
                            div()
                                .absolute()
                                .left(px(6.))
                                .top(px(6.))
                                .size(px(5.))
                                .rounded(px(R_PILL))
                                .bg(rgb(0x747e82)),
                        )
                        .child(div().font_family(FONT_MONO).text_size(px(24.)).text_color(rgb(0xd8dcdb)).child(mark)),
                )
                .child(contacts(true)),
        )
        .child(contacts(false))
}

impl FlasherView {
    pub(super) fn missing_profile(&self, t: &Theme, missing: Missing, cx: &mut Context<Self>) -> gpui::Div {
        let (label, note) = match missing {
            Missing::Controller => {
                ("Controller not listed?", "Give your coding agent this prompt and a link to your board.")
            }
            Missing::Screen(_) => {
                ("Screen not listed?", "Give your coding agent this prompt and a link to your screen.")
            }
            Missing::Connection(_) => {
                ("Board not detected?", "Ask your coding agent to check USB and profile support.")
            }
        };
        let open = self.profile_help != Help::Closed;
        let me = cx.entity().downgrade();
        div()
            .flex()
            .flex_col()
            .gap(px(6.))
            .child(
                div().flex().child(
                    div()
                        .id("profile-help")
                        .debug_selector(|| "profile-help".into())
                        .flex()
                        .items_center()
                        .gap(px(4.))
                        .cursor_pointer()
                        .text_size(px(13.))
                        .text_color(t.dim)
                        .hover(|s| s.text_color(t.focus))
                        .child(icon(if open { "chevron-down" } else { "chevron-right" }, 14., t.dim))
                        .child(label)
                        .on_click(cx.listener(move |v, _, _, cx| {
                            v.profile_help = if open { Help::Closed } else { Help::Open };
                            cx.notify();
                        })),
                ),
            )
            .when(open, |d| {
                d.child(
                    div()
                        .flex()
                        .items_center()
                        .gap(px(12.))
                        .child(div().flex_1().min_w_0().max_w(px(300.)).child(para(t, note)))
                        .child(button(
                            t,
                            "copy-profile-prompt",
                            if self.profile_help == Help::Copied { "Copied" } else { "Copy prompt" },
                            ButtonKind::Small,
                            true,
                            move |_, _, cx| {
                                cx.write_to_clipboard(gpui::ClipboardItem::new_string(missing.prompt()));
                                let _ = me.update(cx, |v, cx| {
                                    v.profile_help = Help::Copied;
                                    cx.notify();
                                });
                            },
                        )),
                )
            })
    }

    pub(super) fn saved_profile(&self) -> Option<Profile> {
        let profile = Profile::from_info(self.info.as_ref()?)?;
        (profile.controller == self.controller()?).then_some(profile)
    }

    pub(super) fn profile(&self) -> Option<Profile> {
        let controller = self.controller()?;
        if self.picked()? != controller.env() {
            return None;
        }
        self.wiring
            .as_ref()
            .map(|w| w.profile)
            .or_else(|| self.saved_profile())
            .filter(|p| p.controller == controller && p.validate().is_ok())
    }

    pub(super) fn has_custom_image(&self) -> bool {
        matches!(&self.source, Some(Ok(source)) if source.manifest().boards.iter().any(|b| diy::is_custom(&b.env)))
    }

    /// The ROM identifies the controller. Never infer it from a selected screen or saved profile.
    pub(super) fn controller(&self) -> Option<Controller> {
        let chip = self.chip.as_ref()?;
        let controller = Controller::from_chip(&chip.chip)?;
        let image = self.source.as_ref()?.as_ref().ok()?.manifest().board(controller.env())?;
        (self.via == Via::Usb
            && chip.mac.as_deref().is_some_and(|mac| !mac.is_empty())
            && chip.flash_mb? >= 4
            && image.flash_mb() == Some(4)
            && Controller::from_chip(&image.chip_id()) == Some(controller))
        .then_some(controller)
    }

    pub(super) fn can_wire(&self) -> bool {
        self.controller().is_some()
    }

    /// Choose a controller before configuring a new build.
    pub fn custom_setup(&mut self, cx: &mut Context<Self>) {
        if self.probing || !matches!(self.step, Step::Connect | Step::Identify) {
            return;
        }
        self.restart();
        self.choosing_controller = true;
        cx.notify();
    }

    /// Inspect the chosen USB adapter, as when clicking its row.
    pub fn choose_port(&mut self, port: &str, cx: &mut Context<Self>) {
        if self.step != Step::Connect
            || !self.has_custom_image()
            || self.probing
            || !self.custom_ports.as_ref().is_some_and(|ports| ports.iter().any(|p| p == port))
        {
            return;
        }
        self.profile_help = Help::Closed;
        self.port = Some(port.to_owned());
        self.step = Step::Identify;
        self.identify(cx);
        cx.notify();
    }

    /// Start an edit without changing the detected board.
    pub fn edit_wiring(&mut self, cx: &mut Context<Self>) {
        let Some(controller) = self.controller() else { return };
        if self.step != Step::Identify || self.wiring.is_some() {
            return;
        }
        self.profile_help = Help::Closed;
        if self.selected_controller.is_none() && self.saved_profile().is_none() {
            self.choosing_controller = true;
            cx.notify();
            return;
        }
        let mut screens: Vec<_> = controller.panels().collect();
        screens.sort_by_key(|panel| (panel.qspi(), panel.name(), panel.size(), panel.variant()));
        self.wiring = Some(Editor {
            profile: self.saved_profile().unwrap_or_else(|| Profile::new(controller)),
            menu: None,
            screens,
            screen_row: 0,
            scroll: ScrollHandle::new(),
            focus: cx.focus_handle(),
        });
        cx.notify();
    }

    pub(super) fn custom_link(&self, t: &Theme, cx: &mut Context<Self>, edit: bool) -> gpui::Div {
        let other_port = !edit && self.step == Step::Identify;
        let id = if other_port { "other-custom-port" } else { "custom-setup" };
        let label = if other_port {
            "Set up a custom board on another USB port"
        } else if edit && self.info.as_ref().is_some_and(|i| diy::is_custom(&i.env)) {
            "Change display or wiring"
        } else {
            "Set up a custom board"
        };
        div()
            .flex()
            .items_center()
            .gap(px(5.))
            .text_size(px(13.))
            .text_color(t.dim)
            .when(!other_port && (!edit || self.info.is_none()), |d| d.child("Wired your own display?"))
            .child(
                div()
                    .id(id)
                    .debug_selector(move || id.into())
                    .cursor_pointer()
                    .text_color(t.accent)
                    .hover(|s| s.text_color(t.focus))
                    .on_click(cx.listener(move |v, _, _, cx| {
                        if edit {
                            v.edit_wiring(cx);
                        } else {
                            v.custom_setup(cx);
                        }
                    }))
                    .child(label),
            )
    }

    /// Boards behind a USB serial adapter aren't picked up on their own.
    pub(super) fn port_link(&self, t: &Theme, cx: &mut Context<Self>) -> gpui::Div {
        div()
            .flex()
            .items_center()
            .gap(px(5.))
            .text_size(px(13.))
            .text_color(t.dim)
            .child(if self.step == Step::Identify { "Not this board?" } else { "Connected but not found?" })
            .child(
                div()
                    .id("choose-port")
                    .debug_selector(|| "choose-port".into())
                    .text_color(t.accent)
                    .cursor_pointer()
                    .hover(|s| s.text_color(t.focus))
                    .on_click(cx.listener(|v, _, _, cx| v.choose_existing(cx)))
                    .child("Choose its USB port"),
            )
    }

    fn custom_back(&self, t: &Theme, cx: &mut Context<Self>) -> gpui::Div {
        div().flex().when(self.mode == FlashMode::Page, |d| {
            d.child(button(
                t,
                "custom-back",
                "Back",
                ButtonKind::Small,
                true,
                cx.listener(|v, _, _, cx| {
                    v.back();
                    cx.notify();
                }),
            ))
        })
    }

    pub(super) fn controller_view(&self, t: &Theme, cx: &mut Context<Self>) -> gpui::Div {
        let detected = self.controller();
        let heading = div()
            .flex()
            .items_center()
            .justify_between()
            .child(div().font_family(FONT_DISPLAY).text_size(px(20.)).child("Choose a controller"))
            .when_some(detected, |d, c| d.child(pill(t, format!("{} detected", c.name()), Tone::Ok)));
        let mut body = div().flex().flex_col().gap(px(14.)).child(heading);
        if let Some(problem) = self.source_problem(t, cx) {
            body = body.child(problem);
        } else if !self.has_custom_image() {
            body = body.child(notice(t, Tone::Warn, "This release has no firmware for custom boards."));
        } else if let Some(Ok(source)) = &self.source {
            let hint = if detected.is_some() {
                "Choose a different controller to switch USB ports."
            } else {
                "Your board needs at least 4 MB of flash."
            };
            let mut cards = div().grid().grid_cols(3).gap(px(10.));
            for controller in Controller::ALL {
                let id = format!("controller-{}", controller.chip());
                let available = source
                    .manifest()
                    .board(controller.env())
                    .is_some_and(|image| image.chip_id() == controller.chip() && image.flash_mb() == Some(4));
                let current = detected == Some(controller);
                let detail = match (available, controller) {
                    (false, _) => "No firmware",
                    (true, Controller::Esp32) => "USB serial",
                    (true, _) => "Native USB",
                };
                cards = cards.child(
                    div()
                        .id(SharedString::from(id.clone()))
                        .debug_selector(move || id)
                        .flex()
                        .flex_col()
                        .items_center()
                        .min_w_0()
                        .gap(px(4.))
                        .py(px(16.))
                        .rounded(px(R_M))
                        .border_1()
                        .border_color(if current { t.accent } else { t.line })
                        .when(current, |d| d.bg(t.panel))
                        .child(controller_symbol(controller))
                        .child(div().text_size(px(15.)).child(controller.name()))
                        .child(div().text_size(px(12.5)).text_color(t.dim).child(detail))
                        .when(!available, |d| d.opacity(0.5))
                        .when(available, |d| {
                            d.cursor_pointer()
                                .hover(|s| s.bg(t.selected))
                                .on_click(cx.listener(move |v, _, _, cx| v.choose_controller(controller, cx)))
                        }),
                );
            }
            body = body.child(para(t, hint)).child(cards);
        }
        body.child(self.missing_profile(t, Missing::Controller, cx)).child(
            div().flex().items_center().justify_between().child(self.custom_back(t, cx)).when(
                detected.is_none(),
                |d| {
                    d.child(button(
                        t,
                        "existing-board",
                        "Update a configured board",
                        ButtonKind::Small,
                        self.has_custom_image(),
                        cx.listener(|v, _, _, cx| v.choose_existing(cx)),
                    ))
                },
            ),
        )
    }

    pub(super) fn ports_view(&self, t: &Theme, cx: &mut Context<Self>) -> gpui::Div {
        let title = self.selected_controller.map_or_else(
            || "Connect your board".to_owned(),
            |controller| format!("Connect your {}", controller.name()),
        );
        let hardware = match self.selected_controller {
            Some(Controller::Esp32) => "Use the board’s USB serial adapter.",
            Some(Controller::S3 | Controller::C6) => "Use the board’s native USB port, usually marked USB or USB-JTAG.",
            None => {
                "Choose the board’s USB port. Flash reads its saved settings, or lists the boards that match its chip."
            }
        };
        let mut body = div()
            .flex()
            .flex_col()
            .gap(px(14.))
            .child(div().font_family(FONT_DISPLAY).text_size(px(20.)).child(title))
            .child(
                div()
                    .flex()
                    .items_center()
                    .gap(px(20.))
                    .child(board_art(boards::board(diy::ENV).unwrap(), 116., 120.))
                    .child(div().flex_1().min_w_0().child(para(t, hardware))),
            )
            .child(div().text_size(px(14.)).child("Choose a USB port"));
        if let Some(problem) = self.source_problem(t, cx) {
            body = body.child(problem);
        } else if !self.has_custom_image() {
            body = body.child(notice(t, Tone::Warn, "This release has no firmware for custom boards."));
        } else if let Some(ports) = &self.custom_ports {
            if ports.is_empty() {
                body = body.child(div().flex().child(pill(t, "Waiting for a USB port", Tone::Accent)));
            }
            for (index, port) in ports.iter().enumerate() {
                let port = port.clone();
                body = body.child(
                    card(t)
                        .id(("port", index))
                        .debug_selector(|| format!("port-{index}"))
                        .flex_row()
                        .items_center()
                        .justify_between()
                        .cursor_pointer()
                        .hover(|s| s.bg(t.selected))
                        .child(div().font_family(FONT_MONO).text_size(px(14.)).child(port.clone()))
                        .child(icon("chevron-right", 17., t.dim))
                        .on_click(cx.listener(move |v, _, _, cx| v.choose_port(&port, cx))),
                );
            }
            body = body.child(caption(
                t,
                "Unplug and reconnect your board to see which port appears. Checking it may restart the board.",
            ));
        }
        body.child(self.missing_profile(t, Missing::Connection(self.selected_controller), cx))
            .child(self.custom_back(t, cx))
    }

    fn change_wiring(&mut self, cx: &mut Context<Self>, edit: impl FnOnce(&mut Editor)) {
        if let Some(w) = &mut self.wiring {
            edit(w);
            cx.notify();
        }
    }

    /// Select a compatible display in the current wiring draft.
    pub fn set_display(&mut self, panel: Panel, cx: &mut Context<Self>) {
        if self.step != Step::Identify {
            return;
        }
        self.change_wiring(cx, |editor| {
            if editor.profile.controller.supports(panel) {
                editor.profile = editor.profile.with_panel(panel);
                editor.menu = None;
            }
        });
    }

    fn screen_key(&mut self, e: &KeyDownEvent, _: &mut Window, cx: &mut Context<Self>) {
        let Some(editor) = self.wiring.as_mut().filter(|w| w.menu == Some(Menu::Screen)) else { return };
        let last = editor.screens.len() - 1;
        let row = match e.keystroke.key.as_str() {
            "up" => editor.screen_row.saturating_sub(1),
            "down" => (editor.screen_row + 1).min(last),
            "home" => 0,
            "end" => last,
            "enter" => {
                let panel = editor.screens[editor.screen_row];
                self.set_display(panel, cx);
                cx.stop_propagation();
                return;
            }
            _ => return,
        };
        editor.screen_row = row;
        editor.scroll.scroll_to_item(row);
        cx.stop_propagation();
        cx.notify();
    }

    pub(super) fn wiring_view(&self, t: &Theme, window: &Window, cx: &mut Context<Self>) -> gpui::Div {
        let editor = self.wiring.as_ref().unwrap();
        let p = editor.profile;
        let screen = editor.picker(t, Menu::Screen, window, cx);
        let rows = div()
            .flex()
            .flex_col()
            .flex_1()
            .gap(px(4.))
            .children((0..p.panel.signals().len()).map(|i| editor.wire(t, i, window, cx)));
        div()
            .flex()
            .flex_col()
            .gap(px(12.))
            .child(
                div()
                    .flex()
                    .items_center()
                    .justify_between()
                    .child(div().font_family(FONT_DISPLAY).text_size(px(20.)).child("Display & wiring"))
                    .child(pill(t, format!("{} detected", p.controller.name()), Tone::Ok)),
            )
            .child(div().flex().items_center().justify_between().text_size(px(14.)).child("Screen").child(screen))
            .child(
                card(t)
                    .p(px(12.))
                    .flex_row()
                    .items_center()
                    .gap(px(12.))
                    .child(img("boards/wroom.svg").w(px(84.)).h(px(160.)).flex_shrink_0())
                    .child(rows)
                    .child(display(p)),
            )
            .when(!p.panel.qspi(), |d| d.child(editor.orientation(t, cx)))
            .child(self.missing_profile(t, Missing::Screen(p.controller), cx))
            .child(div().flex().items_center().justify_between().child(self.custom_back(t, cx)).child(button(
                t,
                "review",
                "Review firmware",
                ButtonKind::Primary,
                p.validate().is_ok(),
                cx.listener(|v, _, _, cx| v.start_download(cx)),
            )))
    }
}

impl Editor {
    fn orientation(&self, t: &Theme, cx: &mut Context<FlasherView>) -> gpui::Div {
        let p = self.profile;
        let me = cx.entity().downgrade();
        let turns: Vec<_> = [(0, "0°"), (1, "90°"), (2, "180°"), (3, "270°")]
            .into_iter()
            .filter(|&(turn, _)| p.panel.supports_rotation(turn))
            .collect();
        let rotation = segmented(t, "mount", &turns, &p.rotation, true, move |r, _, cx| {
            let _ = me.update(cx, |v, cx| v.change_wiring(cx, |w| w.profile.rotation = r));
        });
        let invert = toggle(
            t,
            "invert",
            p.inverted,
            true,
            cx.listener(|v, _, _, cx| v.change_wiring(cx, |w| w.profile.inverted = !w.profile.inverted)),
        );
        div()
            .flex()
            .flex_wrap()
            .items_center()
            .justify_between()
            .gap(px(8.))
            .text_size(px(13.))
            .child(div().flex().items_center().gap(px(8.)).child("Initial rotation").child(rotation))
            .child(div().flex().items_center().gap(px(8.)).child("Invert colors").child(invert))
    }

    fn picker(&self, t: &Theme, menu: Menu, window: &Window, cx: &mut Context<FlasherView>) -> gpui::Div {
        let (id, label, width, kind) = match menu {
            Menu::Screen => ("screen".to_owned(), screen_label(self.profile), SCREEN_WIDTH, ButtonKind::Normal),
            Menu::Pin(i) => (format!("pin-{i}"), pin_label(self.profile.pins[i]), 102., ButtonKind::Small),
        };
        let mut picker = div().flex().flex_col().flex_shrink_0().w(px(width)).child(menu_button(
            t,
            SharedString::from(id),
            None,
            label,
            kind,
            true,
            cx.listener(move |v, _, window, cx| {
                v.change_wiring(cx, |w| {
                    if menu == Menu::Screen {
                        w.screen_row = w.screens.iter().position(|&panel| panel == w.profile.panel).unwrap();
                        w.scroll.scroll_to_item(w.screen_row);
                    }
                    w.menu = Some(menu);
                    window.focus(&w.focus);
                })
            }),
        ));
        if self.menu == Some(menu) {
            let (name, content) = match menu {
                Menu::Screen => {
                    picker = picker.on_key_down(cx.listener(FlasherView::screen_key));
                    ("screen-menu", self.screen_menu(t, window, cx))
                }
                Menu::Pin(i) => ("gpio-menu", self.pin_menu(t, i, cx).into_any_element()),
            };
            let me = cx.entity().downgrade();
            picker = picker.children(popover_menu(
                t,
                name,
                &self.focus,
                window.viewport_size(),
                Corner::TopLeft,
                [content],
                move |_, cx| {
                    let _ = me.update(cx, |v, cx| v.change_wiring(cx, |w| w.menu = None));
                },
            ));
        }
        picker
    }

    fn screen_menu(&self, t: &Theme, window: &Window, cx: &mut Context<FlasherView>) -> gpui::AnyElement {
        let rows = self.screens.iter().enumerate().map(|(row, &panel)| {
            let active = panel == self.profile.panel;
            let (w, h) = panel.size();
            let scale = 17. / f32::from(w.max(h));
            let silhouette = div()
                .w(px(f32::from(w) * scale))
                .h(px(f32::from(h) * scale))
                .rounded(px(if panel.round() { R_PILL } else { 2. }))
                .border_1()
                .border_color(if active { t.accent } else { t.dim });
            let label = div()
                .flex()
                .items_center()
                .gap(px(8.))
                .text_size(px(13.))
                .child(div().flex().w(px(18.)).justify_center().child(silhouette))
                .child(div().w(px(70.)).child(panel.name()))
                .child(div().text_color(t.dim).child(format!("{w} × {h}")))
                .when_some(panel.variant(), |d, variant| d.child(div().text_size(px(12.)).child(variant)))
                .when(active, |d| d.child(icon("check", 14., t.accent)));
            menu_row(
                t,
                format!("panel-{}", panel as usize),
                label,
                bus(panel),
                t.dim,
                cx.listener(move |v, _, _, cx| v.set_display(panel, cx)),
            )
            .h(px(30.))
            .gap(px(10.))
            .flex_shrink_0()
            .when(row == self.screen_row, |d| d.bg(t.selected))
        });
        div()
            .id("screens")
            .flex()
            .flex_col()
            .w(px(SCREEN_WIDTH - 10.))
            .max_h(window.viewport_size().height - px(36.))
            .overflow_y_scroll()
            .track_scroll(&self.scroll)
            .children(rows)
            .into_any_element()
    }

    fn wire(&self, t: &Theme, i: usize, window: &Window, cx: &mut Context<FlasherView>) -> gpui::Div {
        let pin = self.profile.pins[i];
        let color = rgb([0xd89e51, 0x6696cc, 0x9678b7, 0x66a890, 0xcb796b, 0xbd8fa2, 0x65b6c0][i]);
        let end = || div().size(px(6.)).rounded(px(R_PILL)).bg(color);
        div()
            .flex()
            .items_center()
            .gap(px(8.))
            .child(self.picker(t, Menu::Pin(i), window, cx))
            .child(
                div()
                    .flex()
                    .items_center()
                    .flex_1()
                    .when(pin != 255, |d| d.child(end()).child(div().h(px(2.)).flex_1().bg(color)).child(end())),
            )
            .child(div().font_family(FONT_MONO).text_size(px(13.)).w(px(34.)).child(self.profile.panel.signals()[i]))
    }

    fn pin_menu(&self, t: &Theme, i: usize, cx: &mut Context<FlasherView>) -> gpui::Div {
        let panel = self.profile.panel;
        let signals = panel.signals();
        let name = match signals[i] {
            "SCK" => "Clock · SCL",
            "MOSI" => "Data · SDA",
            "CS" => "Chip select",
            "DC" => "Data / command",
            "RST" => "Reset",
            "BL" => "Backlight",
            _ => "QSPI data",
        };
        let mut pins = div().grid().grid_cols(4).gap(px(4.));
        for &pin in self.profile.controller.pins() {
            let on = self.profile.pins[i] == pin;
            let taken = signals
                .iter()
                .zip(self.profile.pins)
                .find_map(|(&signal, gpio)| (!on && gpio == pin).then_some(signal));
            pins = pins.child(
                div()
                    .id(("gpio", pin as usize))
                    .debug_selector(|| format!("gpio-{pin}"))
                    .flex()
                    .flex_col()
                    .items_center()
                    .justify_center()
                    .h(px(42.))
                    .rounded(px(R_S))
                    .text_size(px(14.))
                    .bg(if on { t.selected } else { t.panel })
                    .child(pin.to_string())
                    .when_some(taken, |d, signal| d.text_color(t.mute).child(div().text_size(px(10.)).child(signal)))
                    .when(taken.is_none(), |d| {
                        d.cursor_pointer().hover(|s| s.bg(t.selected).text_color(t.accent)).on_click(cx.listener(
                            move |v, _, _, cx| {
                                v.change_wiring(cx, |w| {
                                    w.profile.pins[i] = pin;
                                    w.menu = None;
                                })
                            },
                        ))
                    }),
            );
        }
        div()
            .flex()
            .flex_col()
            .p(px(6.))
            .gap(px(8.))
            .child(div().text_size(px(13.)).child(format!("{} · {name}", signals[i])))
            .child(pins)
            .when(self.profile.controller == Controller::Esp32, |d| {
                d.child(caption(t, "GPIO 2, 5 and 15 can affect startup."))
            })
            .when(panel.optional(i), |d| {
                d.child(button(
                    t,
                    "unwired",
                    "No GPIO connection",
                    ButtonKind::Small,
                    true,
                    cx.listener(move |v, _, _, cx| {
                        v.change_wiring(cx, |w| {
                            w.profile.pins[i] = 255;
                            w.menu = None;
                        })
                    }),
                ))
            })
    }
}

/// Keep the panel stationary. Turn the picture relative to the connector.
fn display(profile: Profile) -> gpui::Div {
    let (w, h) = profile.panel.size();
    let scale = (102. / f32::from(w)).min(136. / f32::from(h));
    let (w, h) = ((f32::from(w) * scale).round(), (f32::from(h) * scale).round());
    let radius = if profile.panel.round() { w / 2. } else { 1. };
    let rotation = profile.rotation;
    div().w(px(114.)).flex_shrink_0().flex().items_center().justify_center().child(
        div().flex().flex_col().items_center().p(px(5.)).rounded(px(radius + 5.)).bg(rgb(0x344052)).child(
            canvas(
                |_, _, _| (),
                move |bounds: Bounds<Pixels>, _, window, _| {
                    window.paint_quad(fill(bounds, rgb(0x0d0e10)).corner_radii(px(radius)));
                    let mut rect = |x: f32, y: f32, a: f32, b: f32, c| {
                        let (x, y, a, b) = match rotation {
                            1 => (-y - b, x, b, a),
                            2 => (-x - a, -y - b, a, b),
                            3 => (y, -x - a, b, a),
                            _ => (x, y, a, b),
                        };
                        window.paint_quad(fill(
                            Bounds::new(bounds.center() + point(px(x), px(y)), size(px(a), px(b))),
                            rgb(c),
                        ));
                    };
                    for row in 0..IDLE_H {
                        for col in 0..IDLE_W {
                            let index = idle_cell(col, row);
                            if index != 0 {
                                rect(col as f32 * 2. - 24., row as f32 * 2. - 25., 2., 2., cell_rgb(index));
                            }
                        }
                    }
                    for (y, len, c) in [(15., 19., 0x788c5d), (23., 34., 0xd97757)] {
                        rect(-24., y, 48., 3., 0x353535);
                        rect(-24., y, len, 3., c);
                    }
                },
            )
            .w(px(w))
            .h(px(h)),
        ),
    )
}

pub(super) fn summary(t: &Theme, p: Profile) -> gpui::Div {
    let mut pins = div().grid().grid_cols(3).gap(px(6.));
    for (&signal, pin) in p.panel.signals().iter().zip(p.pins) {
        pins = pins.child(
            div()
                .flex()
                .gap(px(6.))
                .text_size(px(12.))
                .child(div().font_family(FONT_MONO).w(px(32.)).text_color(t.dim).child(signal))
                .child(pin_label(pin)),
        );
    }
    card(t).flex_row().items_center().gap(px(16.)).child(display(p)).child(
        div()
            .flex()
            .flex_col()
            .flex_1()
            .gap(px(8.))
            .child(div().text_size(px(14.)).child(screen_label(p)))
            .child(caption(
                t,
                if p.panel.qspi() {
                    "BOOT button".to_owned()
                } else {
                    format!(
                        "{}° · Inversion {} · BOOT button",
                        u16::from(p.rotation) * 90,
                        if p.inverted { "on" } else { "off" }
                    )
                },
            ))
            .child(pins),
    )
}
