//! Opt-in USB setup for a hand-wired display. The draft only lives here.
//! The board's own profile is the starting point for edits and reinstalls.

use clawdmeter_flash::diy::Panel;
use gpui::{canvas, fill, point, rgb, size, Bounds, Corner, FocusHandle, Pixels};

use super::*;
use crate::art::{cell_rgb, idle_cell, IDLE_H, IDLE_W};
use crate::ui::widgets::{menu_button, popover_menu, segmented, toggle};

const SIGNALS: [&str; 6] = ["SCK", "MOSI", "CS", "DC", "RST", "BL"];
const SIGNAL_NAMES: [&str; 6] = ["Clock · SCL", "Data · SDA", "Chip select", "Data / command", "Reset", "Backlight"];

pub(super) struct Editor {
    profile: Profile,
    signal: Option<usize>,
    focus: FocusHandle,
}

pub(super) fn panel_label(p: Profile) -> String {
    let (w, h) = p.panel.size();
    format!("{} · {w}×{h}", p.panel.name())
}

fn pin_label(pin: u8) -> String {
    if pin == 255 {
        "None".into()
    } else {
        format!("GPIO {pin}")
    }
}

impl FlasherView {
    pub(super) fn saved_profile(&self) -> Option<Profile> {
        self.info.as_ref().and_then(Profile::from_info)
    }

    pub(super) fn profile(&self) -> Option<Profile> {
        if self.picked() != Some(diy::ENV) || self.via != Via::Usb {
            return None;
        }
        self.wiring.as_ref().map(|w| w.profile).or_else(|| self.saved_profile()).filter(|p| p.validate().is_ok())
    }

    pub(super) fn has_custom_image(&self) -> bool {
        matches!(&self.source, Some(Ok(source)) if source.manifest().board(diy::ENV).is_some())
    }

    pub(super) fn can_wire(&self) -> bool {
        if !self.has_custom_image() || self.via != Via::Usb {
            return false;
        }
        self.chip.as_ref().is_some_and(|chip| {
            chip.chip == "esp32"
                && chip.flash_mb.is_some_and(|n| n >= 4)
                && chip.mac.as_deref().is_some_and(|mac| !mac.is_empty())
        })
    }

    /// Enter the adapter chooser. Never probe a USB serial bridge automatically.
    pub fn custom_setup(&mut self, cx: &mut Context<Self>) {
        if self.probing || !matches!(self.step, Step::Connect | Step::Identify) {
            return;
        }
        self.restart();
        self.custom_ports = Some(self.hw.custom_ports());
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
        self.port = Some(port.to_owned());
        self.step = Step::Identify;
        self.identify(cx);
        cx.notify();
    }

    /// Start an edit without changing the detected board.
    pub fn edit_wiring(&mut self, cx: &mut Context<Self>) {
        if self.step != Step::Identify || !self.can_wire() || self.wiring.is_some() {
            return;
        }
        self.wiring =
            Some(Editor { profile: self.saved_profile().unwrap_or_default(), signal: None, focus: cx.focus_handle() });
        cx.notify();
    }

    pub(super) fn custom_link(&self, t: &Theme, cx: &mut Context<Self>, edit: bool) -> gpui::Div {
        let other_port = !edit && self.step == Step::Identify;
        let label = if other_port {
            "Set up a custom board on another USB port"
        } else if edit && self.info.as_ref().is_some_and(|i| i.env == diy::ENV) {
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
                    .id("custom-setup")
                    .debug_selector(move || if other_port { "other-custom-port".into() } else { "custom-setup".into() })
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

    pub(super) fn ports_view(&self, t: &Theme, cx: &mut Context<Self>) -> gpui::Div {
        let example = div()
            .id("upesy-link")
            .text_size(px(13.))
            .text_color(t.accent)
            .cursor_pointer()
            .hover(|s| s.text_color(t.focus))
            .on_click(|_, _, cx| cx.open_url(boards::CUSTOM.buy_url))
            .child("View the uPesy DevKit ↗");
        let hardware =
            "Use an ESP32-WROOM with at least 4 MB of flash and an ST7789 or ILI9341 display wired over SPI.";
        let mut body = div()
            .flex()
            .flex_col()
            .gap(px(14.))
            .child(div().font_family(FONT_DISPLAY).text_size(px(20.)).child("Connect a custom board"))
            .child(
                div().flex().items_center().gap(px(20.)).child(board_art(&boards::CUSTOM, 116., 120.)).child(
                    div()
                        .flex()
                        .flex_col()
                        .gap(px(8.))
                        .flex_1()
                        .min_w_0()
                        .child(para(t, hardware))
                        .child(div().flex().child(example)),
                ),
            )
            .child(div().text_size(px(14.)).child("Choose your board’s USB port"));
        if let Some(problem) = self.source_problem(t, cx) {
            body = body.child(problem);
        } else if !self.has_custom_image() {
            body = body.child(notice(t, Tone::Warn, "This release has no firmware for custom boards."));
        } else if let Some(ports) = &self.custom_ports {
            if ports.is_empty() {
                body = body.child(div().flex().child(pill(t, "Waiting for a USB adapter", Tone::Accent)));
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
        body.child(self.custom_back(t, cx))
    }

    fn change_wiring(&mut self, cx: &mut Context<Self>, edit: impl FnOnce(&mut Editor)) {
        if let Some(w) = &mut self.wiring {
            edit(w);
            cx.notify();
        }
    }

    pub(super) fn wiring_view(&self, t: &Theme, window: &Window, cx: &mut Context<Self>) -> gpui::Div {
        let editor = self.wiring.as_ref().unwrap();
        let p = editor.profile;
        let mut panels = div().grid().grid_cols(4).gap(px(8.));
        for (i, panel) in Panel::ALL.into_iter().enumerate() {
            let on = p.panel == panel;
            let (w, h) = panel.size();
            panels = panels.child(
                div()
                    .id(("panel", i))
                    .debug_selector(|| format!("panel-{i}"))
                    .rounded(px(R_M))
                    .border_1()
                    .border_color(if on { t.accent } else { t.line })
                    .py(px(7.))
                    .text_center()
                    .text_size(px(13.5))
                    .when(on, |d| d.bg(t.panel))
                    .cursor_pointer()
                    .hover(|s| s.bg(t.panel))
                    .child(div().child(panel.name()))
                    .child(div().text_size(px(12.)).text_color(t.dim).child(format!("{w} × {h}")))
                    .on_click(cx.listener(move |v, _, _, cx| {
                        v.change_wiring(cx, |w| {
                            if w.profile.panel.name() != panel.name() {
                                w.profile.inverted = !matches!(panel, Panel::Ili9341_240x320);
                            }
                            w.profile.panel = panel;
                        })
                    })),
            );
        }
        let me = cx.entity().downgrade();
        let rotation = segmented(
            t,
            "mount",
            &[(0, "0°"), (1, "90°"), (2, "180°"), (3, "270°")],
            &p.rotation,
            true,
            move |r, _, cx| {
                let _ = me.update(cx, |v, cx| v.change_wiring(cx, |w| w.profile.rotation = r));
            },
        );
        let invert = toggle(
            t,
            "invert",
            p.inverted,
            true,
            cx.listener(|v, _, _, cx| v.change_wiring(cx, |w| w.profile.inverted = !w.profile.inverted)),
        );
        let presets = div()
            .flex()
            .items_center()
            .gap(px(8.))
            .child(caption(t, "Presets"))
            .child(button(
                t,
                "standard",
                "Standard",
                ButtonKind::Small,
                p != Profile::default(),
                cx.listener(|v, _, _, cx| v.change_wiring(cx, |w| w.profile = Profile::default())),
            ))
            .child(button(
                t,
                "upesy",
                "uPesy 1.9″",
                ButtonKind::Small,
                p != Profile::upesy(),
                cx.listener(|v, _, _, cx| v.change_wiring(cx, |w| w.profile = Profile::upesy())),
            ));
        let mut rows = div().flex().flex_col().flex_1().gap(px(4.));
        for i in 0..SIGNALS.len() {
            rows = rows.child(editor.wire(t, i, window, cx));
        }
        div()
            .flex()
            .flex_col()
            .gap(px(12.))
            .child(
                div()
                    .flex()
                    .items_center()
                    .justify_between()
                    .child(div().font_family(FONT_DISPLAY).text_size(px(20.)).child("Custom ESP32"))
                    .child(presets),
            )
            .child(panels)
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
            .child(
                div()
                    .flex()
                    .flex_wrap()
                    .items_center()
                    .justify_between()
                    .gap(px(8.))
                    .text_size(px(13.))
                    .child(div().flex().items_center().gap(px(8.)).child("Initial rotation").child(rotation))
                    .child(div().flex().items_center().gap(px(8.)).child("Invert colors").child(invert)),
            )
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
    fn wire(&self, t: &Theme, i: usize, window: &Window, cx: &mut Context<FlasherView>) -> gpui::Div {
        let pin = self.profile.pins[i];
        let color = rgb([0xd89e51, 0x6696cc, 0x9678b7, 0x66a890, 0xcb796b, 0xbd8fa2][i]);
        let mut gpio = div().flex().flex_col().w(px(102.)).flex_shrink_0().child(menu_button(
            t,
            SharedString::from(format!("pin-{i}")),
            None,
            pin_label(pin),
            ButtonKind::Small,
            true,
            cx.listener(move |v, _, window, cx| {
                v.change_wiring(cx, |w| {
                    w.signal = Some(i);
                    window.focus(&w.focus);
                })
            }),
        ));
        if self.signal == Some(i) {
            let me = cx.entity().downgrade();
            gpio = gpio.children(popover_menu(
                t,
                "gpio-menu",
                &self.focus,
                window.viewport_size(),
                Corner::TopLeft,
                [self.pin_menu(t, i, cx).into_any_element()],
                move |_, cx| {
                    let _ = me.update(cx, |v, cx| v.change_wiring(cx, |w| w.signal = None));
                },
            ));
        }
        let end = || div().size(px(6.)).rounded(px(R_PILL)).bg(color);
        div()
            .flex()
            .items_center()
            .gap(px(8.))
            .child(gpio)
            .child(
                div()
                    .flex()
                    .items_center()
                    .flex_1()
                    .when(pin != 255, |d| d.child(end()).child(div().h(px(2.)).flex_1().bg(color)).child(end())),
            )
            .child(div().font_family(FONT_MONO).text_size(px(13.)).w(px(34.)).child(SIGNALS[i]))
    }

    fn pin_menu(&self, t: &Theme, i: usize, cx: &mut Context<FlasherView>) -> gpui::Div {
        let mut pins = div().grid().grid_cols(4).gap(px(4.));
        for &pin in diy::PINS {
            let taken = self.profile.pins.iter().position(|&p| p == pin).filter(|&j| j != i);
            let on = self.profile.pins[i] == pin;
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
                    .when_some(taken, |d, j| d.text_color(t.mute).child(div().text_size(px(10.)).child(SIGNALS[j])))
                    .when(taken.is_none(), |d| {
                        d.cursor_pointer().hover(|s| s.bg(t.selected).text_color(t.accent)).on_click(cx.listener(
                            move |v, _, _, cx| {
                                v.change_wiring(cx, |w| {
                                    w.profile.pins[i] = pin;
                                    w.signal = None;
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
            .child(div().text_size(px(13.)).child(format!("{} · {}", SIGNALS[i], SIGNAL_NAMES[i])))
            .child(pins)
            .child(caption(t, "GPIO 2, 5 and 15 can affect startup."))
            .when(i >= 4, |d| {
                d.child(button(
                    t,
                    "unwired",
                    "No GPIO connection",
                    ButtonKind::Small,
                    true,
                    cx.listener(move |v, _, _, cx| {
                        v.change_wiring(cx, |w| {
                            w.profile.pins[i] = 255;
                            w.signal = None;
                        })
                    }),
                ))
            })
    }
}

/// Keep the panel stationary. Turn the picture relative to the connector.
fn display(profile: Profile) -> gpui::Div {
    let (w, h) = profile.panel.size();
    let (w, h) = (f32::from(w) * 0.425, f32::from(h) * 0.425);
    let rotation = profile.rotation;
    div().w(px(114.)).flex_shrink_0().flex().items_center().justify_center().child(
        div().flex().flex_col().items_center().p(px(5.)).rounded(px(R_S)).bg(rgb(0x344052)).child(
            canvas(
                |_, _, _| (),
                move |bounds: Bounds<Pixels>, _, window, _| {
                    window.paint_quad(fill(bounds, rgb(0x0d0e10)));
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
            .w(px(w.round()))
            .h(px(h)),
        ),
    )
}

pub(super) fn summary(t: &Theme, p: Profile) -> gpui::Div {
    let mut pins = div().grid().grid_cols(3).gap(px(6.));
    for (signal, pin) in SIGNALS.into_iter().zip(p.pins) {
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
            .child(div().text_size(px(14.)).child(panel_label(p)))
            .child(caption(
                t,
                format!(
                    "{}° · Inversion {} · BOOT button",
                    u16::from(p.rotation) * 90,
                    if p.inverted { "on" } else { "off" }
                ),
            ))
            .child(pins),
    )
}
