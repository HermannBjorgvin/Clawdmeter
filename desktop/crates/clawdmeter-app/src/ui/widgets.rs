//! The handful of controls the window needs, drawn with the design tokens:
//! buttons, pills, toggles, segmented choices, a stepped slider, setting
//! rows, icons and Clawd.

use std::rc::Rc;
use std::time::Duration;

use gpui::{
    anchored, canvas, deferred, div, fill, img, percentage, point, prelude::*, px, relative, rgb, size, svg, Animation,
    AnimationExt as _, AnyElement, AnyView, App, AvailableSpace, Bounds, ClickEvent, Corner, Div, ElementId,
    FocusHandle, GlobalElementId, Hsla, InspectorElementId, KeyDownEvent, LayoutId, MouseButton, Pixels, Rgba,
    ShapedLine, SharedString, Size, Stateful, Style, Svg, TextAlign, Transformation, Window,
};

use super::theme::{Theme, FONT_BODY, FONT_DISPLAY, FONT_MONO, R_ITEM, R_M, R_PILL, R_S};
use crate::art::{cell_rgb, idle_cell, IDLE_H, IDLE_W};

type Handler = Box<dyn Fn(&ClickEvent, &mut Window, &mut App) + 'static>;

/// Button look.
#[derive(Clone, Copy, PartialEq, Eq)]
pub enum ButtonKind {
    /// Accent fill: the one action that moves things forward. At most one
    /// per view.
    Primary,
    /// Hairline outline.
    Normal,
    /// Hairline outline, compact (row actions).
    Small,
}

/// A rounded button. Disabled buttons are flat and grey whatever their
/// kind, so a disabled primary never reads as a dimmed-but-clickable one.
pub fn button(
    t: &Theme,
    id: impl Into<ElementId>,
    label: impl Into<SharedString>,
    kind: ButtonKind,
    enabled: bool,
    on_click: impl Fn(&ClickEvent, &mut Window, &mut App) + 'static,
) -> impl IntoElement {
    button_with(t, id, None, label, kind, enabled, on_click)
}

/// A [`button`] that opens a menu: an icon before the label (`lead`, if
/// any) and a chevron after it.
pub fn menu_button(
    t: &Theme,
    id: impl Into<ElementId>,
    lead: Option<&str>,
    label: impl Into<SharedString>,
    kind: ButtonKind,
    enabled: bool,
    on_click: impl Fn(&ClickEvent, &mut Window, &mut App) + 'static,
) -> impl IntoElement {
    button_with(t, id, Some(lead), label, kind, enabled, on_click)
}

/// The open menu of a [`menu_button`], drawn over the page: a clear layer
/// over the window that closes it on any click (so that click doesn't also
/// land on what is under it), and the panel of `rows`, which closes on
/// Escape too (it tracks `focus`: focus it when the menu opens). The panel
/// hangs from where these elements are laid out by its `corner`: put them
/// right after the button, in a column that lines them up with the button's
/// left edge (`Corner::TopLeft`) or right edge (`Corner::TopRight`, with
/// `items_end`).
pub fn popover_menu(
    t: &Theme,
    id: &str,
    focus: &FocusHandle,
    viewport: Size<Pixels>,
    corner: Corner,
    rows: impl IntoIterator<Item = AnyElement>,
    on_close: impl Fn(&mut Window, &mut App) + 'static,
) -> [AnyElement; 2] {
    let close = Rc::new(on_close);
    let on_down = close.clone();
    let backdrop_id = SharedString::from(format!("{id}-backdrop"));
    let backdrop_selector = backdrop_id.to_string();
    let backdrop = deferred(
        anchored().position(point(px(0.), px(0.))).child(
            div()
                .id(backdrop_id)
                .debug_selector(move || backdrop_selector)
                .w(viewport.width)
                .h(viewport.height)
                .occlude()
                .on_any_mouse_down(move |_, window, cx| on_down(window, cx)),
        ),
    )
    .with_priority(1);
    let panel_id = SharedString::from(id.to_owned());
    let panel_selector = id.to_owned();
    let menu = deferred(
        // Laid out after the button, so this is the gap under it.
        anchored().anchor(corner).offset(point(px(0.), px(4.))).snap_to_window_with_margin(px(8.)).child(
            div()
                .id(panel_id)
                .debug_selector(move || panel_selector)
                .track_focus(focus)
                .on_key_down(move |e: &KeyDownEvent, window, cx| {
                    if e.keystroke.key == "escape" {
                        close(window, cx);
                    }
                })
                .occlude()
                .flex()
                .flex_col()
                .min_w(px(260.))
                .p(px(4.))
                .rounded(px(R_M))
                .border_1()
                .border_color(t.line)
                .bg(t.surface)
                .shadow_lg()
                .children(rows),
        ),
    )
    .with_priority(2);
    // The anchored panel is positioned absolutely: this empty box, laid out
    // in flow after the button, is the point it hangs from.
    [backdrop.into_any_element(), div().child(menu).into_any_element()]
}

/// One row of a [`popover_menu`]: `name` on the left, `hint` on the right.
pub fn menu_row(
    t: &Theme,
    id: impl Into<SharedString>,
    name: impl IntoElement,
    hint: impl Into<SharedString>,
    hint_color: impl Into<Hsla>,
    on_click: impl Fn(&ClickEvent, &mut Window, &mut App) + 'static,
) -> Stateful<Div> {
    let id: SharedString = id.into();
    let selector = id.to_string();
    let hover = t.hover;
    div()
        .id(id)
        .debug_selector(move || selector)
        .flex()
        .items_center()
        .justify_between()
        .gap(px(24.))
        .h(px(34.))
        .px(px(10.))
        .rounded(px(R_S))
        .cursor_pointer()
        .hover(move |s| s.bg(hover))
        .child(name)
        .child(div().flex_shrink_0().text_size(px(12.5)).text_color(hint_color).child(hint.into()))
        .on_click(on_click)
}

/// [`button`], or with `menu` a [`menu_button`] with that leading icon.
fn button_with(
    t: &Theme,
    id: impl Into<ElementId>,
    menu: Option<Option<&str>>,
    label: impl Into<SharedString>,
    kind: ButtonKind,
    enabled: bool,
    on_click: impl Fn(&ClickEvent, &mut Window, &mut App) + 'static,
) -> impl IntoElement {
    let (bg, fg, border) = match (kind, enabled) {
        (_, false) => (t.panel, t.mute, t.panel),
        (ButtonKind::Primary, true) => (t.accent, t.accent_ink, t.accent),
        (_, true) => (t.surface, t.text, t.line),
    };
    let hover_bg = match kind {
        ButtonKind::Primary => t.focus,
        _ => t.hover,
    };
    let (pad_x, h, size) = if kind == ButtonKind::Small { (12., 28., 13.) } else { (16., 34., 14.) };
    let id: ElementId = id.into();
    let selector = id.to_string();
    let el = div()
        .id(id)
        .debug_selector(|| selector)
        .flex()
        .flex_shrink_0()
        .items_center()
        .justify_center()
        .h(px(h))
        .px(px(pad_x))
        .rounded(px(R_ITEM))
        .border_1()
        .border_color(border)
        .bg(bg)
        .text_color(fg)
        .text_size(px(size))
        .whitespace_nowrap()
        .when_some(menu.flatten(), |el, lead| el.child(icon(lead, 18., fg).flex_shrink_0().ml(px(-2.)).mr(px(7.))))
        // A menu button's label (a choice, which can be long) truncates
        // when its row is short of room; other buttons keep their size.
        .map(|el| match menu {
            Some(_) => el.flex_shrink().min_w_0().child(one_line(div().min_w_0(), label)),
            None => el.child(label.into()),
        })
        .when(menu.is_some(), |el| el.child(icon("chevron-down", 15., fg).flex_shrink_0().ml(px(6.)).mr(px(-4.))));
    if enabled {
        let handler: Handler = Box::new(on_click);
        el.cursor_pointer().hover(move |s| s.bg(hover_bg)).on_click(move |e, w, cx| handler(e, w, cx))
    } else {
        el
    }
}

/// A bundled monochrome icon (`assets/icons/<name>.svg`, Lucide) at `size`
/// px in `color`. GPUI paints an `svg()` only in its own text colour (it
/// doesn't inherit one), so hover changes go through `group_hover`.
pub fn icon(name: &str, size: f32, color: impl Into<Hsla>) -> Svg {
    svg().path(SharedString::from(format!("icons/{name}.svg"))).flex_shrink_0().size(px(size)).text_color(color)
}

/// A hover tooltip: one short line.
struct Tip(SharedString);

impl Render for Tip {
    fn render(&mut self, window: &mut Window, _: &mut gpui::Context<Self>) -> impl IntoElement {
        let t = Theme::for_appearance(window.appearance());
        div()
            .debug_selector(|| "tooltip".into())
            .px(px(8.))
            .py(px(4.))
            .rounded(px(R_S))
            .bg(t.panel)
            .border_1()
            .border_color(t.line)
            .font_family(FONT_BODY)
            .text_size(px(12.5))
            .text_color(t.text)
            .child(self.0.clone())
    }
}

/// A tooltip builder for `.tooltip(…)`: names an icon-only control.
pub fn tooltip(text: &'static str) -> impl Fn(&mut Window, &mut App) -> AnyView + 'static {
    move |_, cx| cx.new(|_| Tip(text.into())).into()
}

/// `icon_button`'s side.
pub const ICON_BUTTON: f32 = 30.;

/// A square icon-only button (page actions) named by `label` in its
/// tooltip. `spinning` turns the glyph while something runs.
pub fn icon_button(
    t: &Theme,
    id: &'static str,
    name: &str,
    label: &'static str,
    enabled: bool,
    spinning: bool,
    on_click: impl Fn(&ClickEvent, &mut Window, &mut App) + 'static,
) -> impl IntoElement {
    let text = t.text;
    let glyph = icon(name, 16., if enabled { t.dim } else { t.mute }).group_hover(id, move |s| s.text_color(text));
    let glyph = if spinning {
        glyph
            .with_animation("spin", Animation::new(Duration::from_millis(900)).repeat(), |g, d| {
                g.with_transformation(Transformation::rotate(percentage(d)))
            })
            .into_any_element()
    } else {
        glyph.into_any_element()
    };
    let el = div()
        .id(id)
        .group(id)
        .debug_selector(move || id.to_owned())
        .flex()
        .flex_shrink_0()
        .items_center()
        .justify_center()
        .size(px(ICON_BUTTON))
        .rounded(px(R_ITEM))
        .tooltip(tooltip(label))
        .child(glyph);
    if enabled {
        let handler: Handler = Box::new(on_click);
        el.cursor_pointer().hover(|s| s.bg(t.hover)).on_click(move |e, w, cx| handler(e, w, cx))
    } else {
        el
    }
}

/// A message box: a tone-coloured dot, body text in the normal colour so it
/// stays readable, optional actions underneath. Problems (warn, bad) tint
/// the box too; everything else stays neutral.
pub fn notice(t: &Theme, tone: Tone, text: impl Into<SharedString>) -> gpui::Div {
    let c = tone_color(t, tone);
    let loud = matches!(tone, Tone::Warn | Tone::Bad);
    div()
        .flex()
        .flex_col()
        .gap(px(10.))
        .px(px(14.))
        .py(px(12.))
        .rounded(px(R_M))
        .bg(if loud { tint(c, 0.08) } else { t.panel.into() })
        .border_1()
        .border_color(if loud { tint(c, 0.45) } else { t.line.into() })
        .child(div().flex().items_start().gap(px(10.)).child(div().mt(px(6.)).child(dot(t, tone))).child(
            div().flex_1().min_w_0().text_size(px(13.)).line_height(px(19.)).text_color(t.text).child(text.into()),
        ))
}

/// Small uppercase-free caption above a block (diffs, logs).
pub fn caption(t: &Theme, text: impl Into<SharedString>) -> impl IntoElement {
    div().text_size(px(12.)).text_color(t.mute).child(text.into())
}

/// The device's bar colour for a usage percentage: green below 50 %,
/// accent (the device's amber) below 80 %, red from 80 %.
pub fn usage_tone(pct: u32) -> Tone {
    match pct {
        0..50 => Tone::Ok,
        50..80 => Tone::Accent,
        _ => Tone::Bad,
    }
}

/// A rounded progress bar, `frac` 0..1.
pub fn bar(t: &Theme, frac: f32, color: Rgba) -> impl IntoElement {
    div()
        .h(px(8.))
        .w_full()
        .rounded(px(R_PILL))
        .bg(t.track)
        .child(div().h_full().w(gpui::relative(frac.clamp(0., 1.))).rounded(px(R_PILL)).bg(color))
}

/// Semantic tone for pills and dots.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Tone {
    /// Neutral.
    Plain,
    /// Clawd / in progress.
    Accent,
    /// Good.
    Ok,
    /// Needs a look.
    Warn,
    /// Broken.
    Bad,
}

/// Colour for a tone.
pub fn tone_color(t: &Theme, tone: Tone) -> Rgba {
    match tone {
        Tone::Plain => t.dim,
        Tone::Accent => t.accent,
        Tone::Ok => t.ok,
        Tone::Warn => t.warn,
        Tone::Bad => t.bad,
    }
}

fn tint(c: Rgba, alpha: f32) -> Hsla {
    let mut h: Hsla = c.into();
    h.a = alpha;
    h
}

/// A small status chip.
pub fn pill(t: &Theme, text: impl IntoElement, tone: Tone) -> impl IntoElement {
    let c = tone_color(t, tone);
    div()
        .flex()
        .flex_shrink_0()
        .items_center()
        .gap(px(6.))
        .px(px(10.))
        .py(px(3.))
        .rounded(px(R_PILL))
        .bg(tint(c, if tone == Tone::Plain { 0.12 } else { 0.16 }))
        .text_color(if tone == Tone::Plain { t.dim } else { c })
        .text_size(px(12.))
        .whitespace_nowrap()
        .child(div().size(px(6.)).rounded(px(R_PILL)).bg(c))
        .child(text)
}

/// `el` holding one line of `text`, which ends in an ellipsis when `el` is
/// short of room.
///
/// Not GPUI's own `text_ellipsis()`: gpui 0.2.2 cuts the text while it
/// measures it and, doing so, shrinks the text's style runs to the cut
/// length for every later measure of that frame
/// (`update_runs_after_truncation`). Layout measures at 0 px before the
/// final width, which cuts the text to "…" (3 bytes), so the final measure
/// shapes only the text's first 3 bytes: "Most recent" drew as "Mos"
/// however wide its box was. (gpui 0.3.0 cuts from a copy.) An
/// [`Ellipsis`] asks layout for its whole width and cuts itself only when
/// it paints, at the width it was given.
pub fn one_line<E: Styled + ParentElement>(el: E, text: impl Into<SharedString>) -> E {
    el.overflow_hidden().child(Ellipsis(text.into()))
}

/// A line of text that its row may shrink, cut to its width with an
/// ellipsis when it paints (see [`one_line`]). It follows the inherited
/// text style, `text_align` included.
struct Ellipsis(SharedString);

/// How far past its box an [`Ellipsis`] may run and still be drawn whole:
/// one pixel of rounding, as at 1x the box can come out a pixel short of
/// the width it asked for.
const ELLIPSIS_SLACK: f32 = 1.;

impl IntoElement for Ellipsis {
    type Element = Self;

    fn into_element(self) -> Self {
        self
    }
}

impl Element for Ellipsis {
    /// The whole text's shaped width.
    type RequestLayoutState = Pixels;
    type PrepaintState = Option<ShapedLine>;

    fn id(&self) -> Option<ElementId> {
        None
    }

    fn source_location(&self) -> Option<&'static std::panic::Location<'static>> {
        None
    }

    fn request_layout(
        &mut self,
        _: Option<&GlobalElementId>,
        _: Option<&InspectorElementId>,
        window: &mut Window,
        _: &mut App,
    ) -> (LayoutId, Pixels) {
        let style = window.text_style();
        let font_size = style.font_size.to_pixels(window.rem_size());
        let line_height = style.line_height_in_pixels(window.rem_size());
        let run = style.to_run(self.0.len());
        let whole = window.text_system().shape_line(self.0.clone(), font_size, &[run], None).width;
        // The whole text's width, rounded up as GPUI's own text is, even as
        // its min-content: a block parent sizes to that (a min-content of
        // nothing left the Update page's menu button no room at all). Its
        // parent's `overflow_hidden` still lets a flex row shrink it.
        let wide = whole.ceil();
        let measure = move |known: Size<Option<Pixels>>, space: Size<AvailableSpace>, _: &mut Window, _: &mut App| {
            let width = match space.width {
                AvailableSpace::Definite(room) => wide.min(room),
                AvailableSpace::MinContent | AvailableSpace::MaxContent => wide,
            };
            size(known.width.unwrap_or(width), known.height.unwrap_or(line_height))
        };
        (window.request_measured_layout(Style::default(), measure), whole)
    }

    fn prepaint(
        &mut self,
        _: Option<&GlobalElementId>,
        _: Option<&InspectorElementId>,
        bounds: Bounds<Pixels>,
        whole: &mut Pixels,
        window: &mut Window,
        cx: &mut App,
    ) -> Option<ShapedLine> {
        let style = window.text_style();
        let font_size = style.font_size.to_pixels(window.rem_size());
        // Fresh runs every time: cutting the text cuts them too.
        let mut runs = vec![style.to_run(self.0.len())];
        // Cut only text that doesn't fit as shaped: `truncate_line` adds up
        // each character's width, kerning left out, and would cut some
        // text that fits.
        let text = if *whole <= bounds.size.width + px(ELLIPSIS_SLACK) {
            self.0.clone()
        } else {
            cx.text_system().line_wrapper(style.font(), font_size).truncate_line(
                self.0.clone(),
                bounds.size.width,
                "…",
                &mut runs,
            )
        };
        // The runs cover the text they shape: runs shorter than their text
        // are how gpui 0.2.2's own ellipsis drew "Mos".
        debug_assert_eq!(runs.iter().map(|r| r.len).sum::<usize>(), text.len(), "runs of {text:?}");
        #[cfg(test)]
        DRAWN.with(|d| d.borrow_mut().insert(self.0.to_string(), text.to_string()));
        Some(window.text_system().shape_line(text, font_size, &runs, None))
    }

    fn paint(
        &mut self,
        _: Option<&GlobalElementId>,
        _: Option<&InspectorElementId>,
        bounds: Bounds<Pixels>,
        _: &mut Pixels,
        line: &mut Option<ShapedLine>,
        window: &mut Window,
        cx: &mut App,
    ) {
        let Some(line) = line.take() else { return };
        let style = window.text_style();
        let x = match style.text_align {
            TextAlign::Left => bounds.left(),
            TextAlign::Center => bounds.left() + (bounds.size.width - line.width) / 2.,
            TextAlign::Right => bounds.right() - line.width,
        };
        let line_height = style.line_height_in_pixels(window.rem_size());
        if let Err(e) = line.paint(point(x, bounds.top()), line_height, window, cx) {
            log::warn!("couldn't draw {:?}: {e}", self.0);
        }
    }
}

#[cfg(test)]
thread_local! {
    /// What each [`Ellipsis`] drew last, by its whole text.
    static DRAWN: std::cell::RefCell<std::collections::HashMap<String, String>> = Default::default();
}

/// What the [`one_line`] holding `text` drew last (tests).
#[cfg(test)]
pub(crate) fn drawn(text: &str) -> Option<String> {
    DRAWN.with(|d| d.borrow().get(text).cloned())
}

/// Forget what every [`one_line`] drew, so the next [`drawn`] reads a new
/// frame (tests).
#[cfg(test)]
pub(crate) fn forget_drawn() {
    DRAWN.with(|d| d.borrow_mut().clear());
}

/// How long each step of [`Dots`] shows.
const DOTS_STEP: Duration = Duration::from_millis(400);

/// Dots after a word while something is under way ("Searching"): `.`,
/// `..`, `...`, round again. Always as wide as three dots (the ones not
/// yet shown are drawn clear), so nothing beside them moves. In the text
/// style it's placed in; its own timer redraws it.
pub struct Dots {
    shown: usize,
}

impl Dots {
    /// One dot, then a step every [`DOTS_STEP`] while the view lives.
    pub fn new(cx: &mut gpui::Context<Self>) -> Self {
        cx.spawn(async move |this, cx| loop {
            cx.background_executor().timer(DOTS_STEP).await;
            let step = |d: &mut Dots, cx: &mut gpui::Context<Dots>| {
                d.shown = next_dots(d.shown);
                cx.notify();
            };
            if this.update(cx, step).is_err() {
                break;
            }
        })
        .detach();
        Dots { shown: 1 }
    }
}

/// The step after showing `shown` dots: 1, 2, 3, then 1 again.
fn next_dots(shown: usize) -> usize {
    shown % 3 + 1
}

impl Render for Dots {
    fn render(&mut self, _: &mut Window, _: &mut gpui::Context<Self>) -> impl IntoElement {
        let shown = self.shown;
        div()
            .flex()
            .flex_shrink_0()
            .children((0..3).map(|i| div().when(i >= shown, |d| d.text_color(gpui::transparent_black())).child(".")))
    }
}

/// A round status dot.
pub fn dot(t: &Theme, tone: Tone) -> impl IntoElement {
    div().flex_shrink_0().size(px(8.)).rounded(px(R_PILL)).bg(tone_color(t, tone))
}

/// An on/off switch.
pub fn toggle(
    t: &Theme,
    id: impl Into<ElementId>,
    on: bool,
    enabled: bool,
    on_click: impl Fn(&ClickEvent, &mut Window, &mut App) + 'static,
) -> impl IntoElement {
    let track = if on { t.accent } else { t.track };
    let knob = if on { t.accent_ink } else { t.dim };
    let id: ElementId = id.into();
    let selector = id.to_string();
    let el = div()
        .id(id)
        .debug_selector(|| selector)
        .flex()
        .flex_shrink_0()
        .items_center()
        .w(px(38.))
        .h(px(22.))
        .p(px(3.))
        .rounded(px(R_PILL))
        .bg(track)
        .when(on, |d| d.justify_end())
        .child(div().size(px(16.)).rounded(px(R_PILL)).bg(knob));
    if enabled {
        let handler: Handler = Box::new(on_click);
        el.cursor_pointer().on_click(move |e, w, cx| handler(e, w, cx))
    } else {
        el.opacity(0.5)
    }
}

/// A checkbox with a label and one line of help; the whole row toggles.
pub fn checkbox(
    t: &Theme,
    id: &'static str,
    label: &'static str,
    help: &'static str,
    on: bool,
    on_click: impl Fn(&ClickEvent, &mut Window, &mut App) + 'static,
) -> impl IntoElement {
    let handler: Handler = Box::new(on_click);
    div()
        .id(id)
        .debug_selector(move || id.to_owned())
        .flex()
        .items_start()
        .gap(px(10.))
        .py(px(6.))
        .cursor_pointer()
        .on_click(move |e, w, cx| handler(e, w, cx))
        .child(
            div()
                .flex()
                .flex_shrink_0()
                .items_center()
                .justify_center()
                .mt(px(1.))
                .size(px(18.))
                .rounded(px(5.))
                .border_1()
                .border_color(if on { t.accent } else { t.line })
                .bg(if on { t.accent } else { t.surface })
                .when(on, |d| d.child(icon("check", 13., t.accent_ink))),
        )
        .child(
            div()
                .flex()
                .flex_col()
                .gap(px(1.))
                .child(div().text_size(px(14.)).text_color(t.text).child(label))
                .child(div().text_size(px(12.5)).text_color(t.mute).child(help)),
        )
}

/// A row of mutually exclusive choices (stands in for a select).
pub fn segmented<V: Clone + PartialEq + 'static>(
    t: &Theme,
    id: &str,
    options: &[(V, &str)],
    selected: &V,
    enabled: bool,
    on_select: impl Fn(V, &mut Window, &mut App) + 'static,
) -> impl IntoElement {
    let on_select = std::rc::Rc::new(on_select);
    let mut row = div()
        .flex()
        .flex_shrink_0()
        .p(px(2.))
        .gap(px(2.))
        .rounded(px(R_ITEM))
        .bg(t.panel)
        .border_1()
        .border_color(t.line);
    for (i, (value, label)) in options.iter().enumerate() {
        let on = value == selected;
        let v = value.clone();
        let cb = on_select.clone();
        let mut seg = div()
            .id(SharedString::from(format!("{id}-{i}")))
            .debug_selector(|| format!("{id}-{i}"))
            .px(px(10.))
            .py(px(4.))
            .rounded(px(R_S))
            .text_size(px(13.))
            .whitespace_nowrap()
            .text_color(match (enabled, on) {
                (false, _) => t.mute,
                (true, true) => t.text,
                (true, false) => t.dim,
            })
            .when(on, |d| d.bg(if enabled { t.selected } else { t.hover }))
            .child(SharedString::from(label.to_string()));
        if enabled && !on {
            seg = seg.cursor_pointer().hover(|s| s.text_color(t.text)).on_click(move |_, w, cx| cb(v.clone(), w, cx));
        }
        row = row.child(seg);
    }
    row
}

/// A slider over a few fixed stops (1..=`count`), the knob on `selected`.
/// It fills its row (up to a comfortable width) and centres there. Press a
/// stop to pick it, or drag across them. `labels` name some stops
/// underneath: the first and last line up with the end stops, the others
/// sit centred under theirs.
pub fn stepped_slider(
    t: &Theme,
    id: &str,
    count: u8,
    selected: u8,
    labels: &[(u8, &str)],
    enabled: bool,
    on_select: impl Fn(u8, &mut Window, &mut App) + 'static,
) -> impl IntoElement {
    const MAX_W: f32 = 560.;
    const KNOB: f32 = 18.;
    const DOT: f32 = 6.;
    const TRACK_H: f32 = 4.;
    const LABEL_Y: f32 = 28.;
    const LABEL_W: f32 = 160.;
    let count = count.max(2);
    let selected = selected.clamp(1, count);
    // Stops as fractions of the rail, which runs between the end stops'
    // centres (inset by half a knob, so the knob never pokes out).
    let at = |i: u8| (i - 1) as f32 / (count - 1) as f32;
    let half_step = 0.5 / (count - 1) as f32;
    let ink = if enabled { t.accent } else { t.mute };
    let track_y = (KNOB - TRACK_H) / 2.;
    let h = LABEL_Y + 16.;

    let mut rail = div()
        .absolute()
        .left(px(KNOB / 2.))
        .right(px(KNOB / 2.))
        .top(px(0.))
        .h(px(h))
        // The track, and the part of it up to the knob.
        .child(div().absolute().left_0().top(px(track_y)).w_full().h(px(TRACK_H)).rounded(px(R_PILL)).bg(t.track))
        .child(
            div()
                .absolute()
                .left_0()
                .top(px(track_y))
                .w(relative(at(selected)))
                .h(px(TRACK_H))
                .rounded(px(R_PILL))
                .bg(ink),
        );
    for i in 1..=count {
        rail = rail.child(
            div()
                .absolute()
                .left(relative(at(i)))
                .ml(px(-DOT / 2.))
                .top(px((KNOB - DOT) / 2.))
                .size(px(DOT))
                .rounded(px(R_PILL))
                .bg(if i <= selected { ink } else { t.line }),
        );
    }
    rail = rail.child(
        div()
            .absolute()
            .left(relative(at(selected)))
            .ml(px(-KNOB / 2.))
            .top(px(0.))
            .size(px(KNOB))
            .rounded(px(R_PILL))
            .border_3()
            .border_color(t.surface)
            .bg(ink),
    );
    for &(i, text) in labels {
        let on = i == selected;
        let label = div()
            .absolute()
            .top(px(LABEL_Y))
            .flex()
            .text_size(px(12.5))
            .whitespace_nowrap()
            .text_color(if on && enabled { t.text } else { t.mute })
            .child(SharedString::from(text.to_string()));
        rail = rail.child(if i == 1 {
            label.left(px(-KNOB / 2.))
        } else if i == count {
            label.right(px(-KNOB / 2.))
        } else {
            label.left(relative(at(i))).ml(px(-LABEL_W / 2.)).w(px(LABEL_W)).justify_center()
        });
    }
    if enabled {
        let on_select = std::rc::Rc::new(on_select);
        for i in 1..=count {
            let (press, drag) = (on_select.clone(), on_select.clone());
            let from = (at(i) - half_step).max(0.);
            let to = (at(i) + half_step).min(1.);
            rail = rail.child(
                div()
                    .id(SharedString::from(format!("{id}-{i}")))
                    .debug_selector(|| format!("{id}-{i}"))
                    .absolute()
                    .left(relative(from))
                    .top(px(0.))
                    .w(relative(to - from))
                    .h(px(h))
                    .cursor_pointer()
                    .on_mouse_down(MouseButton::Left, move |_, w, cx| {
                        if i != selected {
                            press(i, w, cx)
                        }
                    })
                    .on_mouse_move(move |e, w, cx| {
                        if e.pressed_button == Some(MouseButton::Left) && i != selected {
                            drag(i, w, cx)
                        }
                    }),
            );
        }
    }
    div().id(SharedString::from(id.to_string())).relative().w_full().max_w(px(MAX_W)).h(px(h)).child(rail)
}

/// A settings row: label + help on the left, the control on the right.
pub fn field(
    t: &Theme,
    label: impl Into<SharedString>,
    help: impl Into<SharedString>,
    control: impl IntoElement,
) -> impl IntoElement {
    div()
        .flex()
        .items_center()
        .gap(px(16.))
        .py(px(12.))
        .border_b_1()
        .border_color(t.line)
        .child(
            div()
                .flex()
                .flex_col()
                .flex_1()
                .min_w_0()
                .gap(px(3.))
                .child(div().text_size(px(14.)).text_color(t.text).child(label.into()))
                .child(div().text_size(px(12.5)).text_color(t.mute).child(help.into())),
        )
        .child(div().flex_shrink_0().child(control))
}

/// A settings row whose control is too wide to sit beside the text: label,
/// help, then the control underneath.
pub fn field_stacked(
    t: &Theme,
    label: impl Into<SharedString>,
    help: impl Into<SharedString>,
    control: impl IntoElement,
) -> impl IntoElement {
    div()
        .flex()
        .flex_col()
        .gap(px(3.))
        .py(px(12.))
        .border_b_1()
        .border_color(t.line)
        .child(div().text_size(px(14.)).text_color(t.text).child(label.into()))
        .child(div().text_size(px(12.5)).text_color(t.mute).child(help.into()))
        .child(div().flex().pt(px(8.)).child(control))
}

/// Section heading in the display face.
pub fn heading(t: &Theme, text: impl Into<SharedString>) -> impl IntoElement {
    div().font_family(FONT_DISPLAY).text_size(px(20.)).text_color(t.text).child(text.into())
}

/// A heading inside a pane.
pub fn subheading(t: &Theme, text: impl Into<SharedString>) -> impl IntoElement {
    div().text_size(px(15.)).text_color(t.text).child(text.into())
}

/// Secondary paragraph text.
pub fn para(t: &Theme, text: impl Into<SharedString>) -> impl IntoElement {
    div().text_size(px(13.5)).line_height(px(20.)).text_color(t.dim).child(text.into())
}

/// Inline data in the mono face.
pub fn mono(t: &Theme, text: impl Into<SharedString>) -> impl IntoElement {
    div().font_family(FONT_MONO).text_size(px(12.5)).text_color(t.dim).child(text.into())
}

/// "Update available" and the version, in a small outlined pill: the
/// sidebar footer and the Settings heading announce a newer app release
/// with it. `selected` while the Update page shows; the caller adds the
/// click.
pub fn update_pill(t: &Theme, id: &'static str, tag: &str, selected: bool, enabled: bool) -> Stateful<Div> {
    let text = t.text;
    let ink = if enabled { t.text } else { t.mute };
    let hover = t.hover;
    div()
        .id(id)
        .group(id)
        .debug_selector(move || id.into())
        .flex()
        .flex_shrink_0()
        .items_center()
        .gap(px(8.))
        .h(px(28.))
        .px(px(9.))
        .rounded(px(R_ITEM))
        .border_1()
        .border_color(t.line)
        .bg(if selected { t.selected } else { t.surface })
        .text_size(px(12.5))
        .text_color(ink)
        .whitespace_nowrap()
        .when(enabled && !selected, |d| d.cursor_pointer().hover(move |s| s.bg(hover)))
        .child(
            icon("arrow-down-to-line", 14., if enabled { t.dim } else { t.mute })
                .group_hover(id, move |s| s.text_color(text)),
        )
        .child(div().flex_1().child("Update available"))
        .child(div().text_color(t.mute).child(tag.trim_start_matches('v').to_owned()))
}

/// A panel card.
pub fn card(t: &Theme) -> gpui::Div {
    div().flex().flex_col().p(px(16.)).gap(px(10.)).rounded(px(R_M)).bg(t.panel)
}

/// Key/value rows (`dl`).
/// Values that don't fit are cut with an ellipsis (paths, addresses).
pub fn kv(t: &Theme, rows: Vec<(&'static str, SharedString)>) -> impl IntoElement {
    let mut d = div().flex().flex_col().gap(px(6.)).flex_1().min_w_0();
    for (k, v) in rows {
        d = d.child(
            div()
                .flex()
                .gap(px(12.))
                .child(div().w(px(76.)).flex_shrink_0().text_size(px(13.)).text_color(t.mute).child(k))
                .child(div().flex_1().min_w_0().truncate().text_size(px(13.)).text_color(t.text).child(v)),
        );
    }
    d
}

/// The official idle Clawd at `cell` px per cell (whole cells, no smoothing).
pub fn clawd(cell: f32) -> impl IntoElement {
    div().flex_shrink_0().w(px(cell * IDLE_W as f32)).h(px(cell * IDLE_H as f32)).child(
        canvas(
            |_, _, _| (),
            move |bounds: Bounds<gpui::Pixels>, _, window, _| {
                for r in 0..IDLE_H {
                    for c in 0..IDLE_W {
                        let v = idle_cell(c, r);
                        if v == 0 {
                            continue;
                        }
                        let origin = bounds.origin + point(px(c as f32 * cell), px(r as f32 * cell));
                        window.paint_quad(fill(Bounds { origin, size: size(px(cell), px(cell)) }, rgb(cell_rgb(v))));
                    }
                }
            },
        )
        .size_full(),
    )
}

/// The Codex mark, square, in its own colours: lobe-icons' drawing (MIT,
/// `assets/brands/LICENSE-lobe-icons`) of OpenAI's mark, which the README's
/// licensing warning covers with Clawd and the fonts.
pub const CODEX_MARK: &str = "brands/codex.svg";

/// What heads the shown account: Clawd at `cell` px per cell, or for a
/// Codex account its mark in his place, as tall as he is and centred in his
/// width, so the text beside it stays put when the account changes. Clawd
/// is Claude's; the board keeps him either way.
pub fn account_mark(codex: bool, cell: f32) -> AnyElement {
    if codex {
        let (w, h) = (cell * IDLE_W as f32, cell * IDLE_H as f32);
        div()
            .debug_selector(|| "header-codex".into())
            .flex()
            .flex_shrink_0()
            .justify_center()
            .w(px(w))
            .h(px(h))
            .child(img(CODEX_MARK).size(px(h)))
            .into_any_element()
    } else {
        div().debug_selector(|| "header-clawd".into()).child(clawd(cell)).into_any_element()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    // The Codex mark is bundled under the path the header asks for, and
    // square, so `account_mark` centres it in Clawd's slot. A missing one
    // would draw an empty slot (and the macOS panel would keep Clawd).
    #[test]
    fn the_codex_mark_is_bundled_and_square() {
        let svg = std::str::from_utf8(crate::ui::Assets::get(CODEX_MARK).expect("bundled")).unwrap();
        let root = &svg[svg.find("<svg").expect("an svg")..];
        let root = &root[..root.find('>').unwrap()];
        let attr = |name: &str| {
            let at = root.find(&format!(" {name}=\"")).unwrap_or_else(|| panic!("no {name}")) + name.len() + 3;
            root[at..at + root[at..].find('"').unwrap()].to_owned()
        };
        assert_eq!(attr("width"), attr("height"), "square");
        let vb: Vec<f32> = attr("viewBox").split_whitespace().map(|v| v.parse().unwrap()).collect();
        assert_eq!((vb.len(), vb[2]), (4, vb[3]), "a square viewBox");
    }

    #[test]
    fn usage_colours_follow_the_device() {
        // firmware/src/ui.cpp pct_color(): <50 green, <80 amber, else red.
        assert_eq!(usage_tone(0), Tone::Ok);
        assert_eq!(usage_tone(49), Tone::Ok);
        assert_eq!(usage_tone(50), Tone::Accent);
        assert_eq!(usage_tone(79), Tone::Accent);
        assert_eq!(usage_tone(80), Tone::Bad);
        assert_eq!(usage_tone(100), Tone::Bad);
    }

    // `one_line` cuts a text only when it's wider than its box as shaped.
    // GPUI's cutter adds up each character's width, kerning left out, and
    // cuts once that sum (floored) passes the box; with real fonts the sum
    // can run past a box the text fits in. The test text system has no
    // kerning, so a box half a pixel short of the text stands in: the
    // cutter alone would cut there, `one_line` draws it whole, and a box a
    // pixel and a half short is cut.
    #[gpui::test]
    fn a_line_is_cut_only_when_it_does_not_fit(cx: &mut gpui::TestAppContext) {
        // Every character is 0.6 em in the test text system: 6 px at 10 px,
        // so this is 60 px.
        const TEXT: &str = "0123456789";
        struct Line(f32);
        impl Render for Line {
            fn render(&mut self, _: &mut Window, _: &mut Context<Self>) -> impl IntoElement {
                one_line(div().text_size(px(10.)).w(px(self.0)), TEXT)
            }
        }
        for (width, whole) in [(80., true), (60., true), (59.5, true), (58.5, false)] {
            forget_drawn();
            let (_view, cx) = cx.add_window_view(move |_, _| Line(width));
            cx.run_until_parked();
            let shown = drawn(TEXT).unwrap_or_else(|| panic!("not drawn in {width} px"));
            if whole {
                assert_eq!(shown, TEXT, "in {width} px");
            } else {
                assert!(shown.ends_with('…') && shown.len() < TEXT.len() + '…'.len_utf8(), "in {width} px: {shown:?}");
            }
        }
    }

    #[gpui::test]
    fn dots_count_up_and_round_again(cx: &mut gpui::TestAppContext) {
        use gpui::AppContext as _;
        let dots = cx.new(Dots::new);
        let shown = |cx: &mut gpui::TestAppContext| dots.read_with(cx, |d, _| d.shown);
        assert_eq!(shown(cx), 1);
        for want in [2, 3, 1, 2] {
            cx.executor().advance_clock(DOTS_STEP);
            cx.run_until_parked();
            assert_eq!(shown(cx), want);
        }
    }
}
