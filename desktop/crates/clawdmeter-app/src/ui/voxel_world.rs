//! The Device page's Voxel World checkbox: a block to tick, the name, and a
//! picture of what it does. Unticked, that is a board's screen with Clawd flat
//! on it; ticked, the screen has become the ground of his block world. The one
//! turns into the other and back (`scene` says how, `raster` draws it, `art`
//! has the drawings).
//!
//! It asks for frames only while it changes and is on screen. In between, the
//! hen takes a step whenever the active window redraws anyway.

mod art;
mod raster;
mod scene;

use std::sync::Arc;
use std::time::{Duration, Instant};

use gpui::{canvas, div, prelude::*, px, size, Bounds, Context, Corners, EventEmitter, Pixels, RenderImage, Window};

use super::theme::{Theme, FONT_DISPLAY};
use scene::{Moment, LONG, TICK};

/// The checkbox was clicked: what the setting should be now.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Switched(pub bool);

/// A cell's size where there is room for it.
const CELL: f32 = 3.;
/// Lying down again is quicker than getting up.
const BACK: f32 = 1.4;
const LINE: &str = "Puts Clawd in a little world of blocks.";

#[derive(Debug, Clone, Copy)]
enum Part {
    Block,
    Picture,
}

/// A picture, and what it was drawn for.
struct Shot {
    moment: Moment,
    cell: u32,
    image: Arc<RenderImage>,
}

/// The checkbox and its picture.
pub struct VoxelWorld {
    on: bool,
    /// How far the picture is from off (0) to on (`LONG`).
    at: f32,
    /// The same of the check in its block, which doesn't wait for the picture.
    tick: f32,
    /// The picture was on screen the last time.
    shown: bool,
    hover: bool,
    drawn: Instant,
    since: Instant,
    /// Half seconds since then, while the window was the active one.
    beat: u32,
    shots: [Option<Shot>; 2],
}

impl EventEmitter<Switched> for VoxelWorld {}

impl VoxelWorld {
    /// The checkbox, showing `on`.
    pub fn new(on: bool) -> Self {
        let now = Instant::now();
        VoxelWorld {
            on,
            at: if on { LONG } else { 0. },
            tick: if on { TICK } else { 0. },
            shown: false,
            hover: false,
            drawn: now,
            since: now,
            beat: 0,
            shots: [None, None],
        }
    }

    /// Show the setting as saved.
    pub fn follow(&mut self, on: bool) {
        self.on = on;
    }

    /// Move on to `now`; whether there is more to come.
    fn step(&mut self, now: Instant) -> bool {
        // A slow frame makes it slower, it doesn't skip any of it.
        let dt = now.duration_since(self.drawn).min(Duration::from_millis(40)).as_secs_f32();
        self.drawn = now;
        let mut more = false;
        for (at, long) in [(&mut self.at, LONG), (&mut self.tick, TICK)] {
            let end = if self.on { long } else { 0. };
            *at = match (self.shown, self.on) {
                (false, _) => end,
                (_, true) => (*at + dt).min(long),
                (_, false) => (*at - dt * BACK).max(0.),
            };
            more |= *at != end;
        }
        more
    }

    /// Draw one of the two in the middle of its place, on whole pixels.
    fn paint(&mut self, part: Part, bounds: Bounds<Pixels>, dark: bool, window: &mut Window) {
        let seen = bounds.intersect(&window.content_mask().bounds).size;
        let seen = seen.width > px(0.) && seen.height > px(0.);
        if let Part::Picture = part {
            self.shown = seen;
        }
        if !seen {
            return;
        }
        let mut moment = Moment { at: self.at, beat: self.beat, dark, hover: self.hover };
        // What doesn't show in it is no reason to draw it anew.
        let cells = match part {
            Part::Block => {
                (moment.at, moment.beat) = (self.tick, 0);
                (scene::BLOCK, scene::BLOCK)
            }
            Part::Picture => {
                (moment.dark, moment.hover) = (false, false);
                (scene::WIDE, scene::HIGH)
            }
        };
        let scale = window.scale_factor();
        let room = (bounds.size.width.into(), bounds.size.height.into());
        let room: (f32, f32) = room;
        let cell = (room.0 / cells.0).min(room.1 / cells.1) * scale;
        let cell = (cell + 0.01).floor().max(1.) as u32;
        let kept = &mut self.shots[part as usize];
        if !kept.as_ref().is_some_and(|s| s.moment == moment && s.cell == cell) {
            let (wide, high, pixels) = match part {
                Part::Block => moment.block(cell as f32),
                Part::Picture => moment.picture(cell as f32),
            };
            let Some(pixels) = image::RgbaImage::from_raw(wide, high, pixels) else { return };
            let image = Arc::new(RenderImage::new(vec![image::Frame::new(pixels)]));
            if let Some(old) = kept.replace(Shot { moment, cell, image }) {
                // Two frames on: GPUI's atlas uploads a picture as it
                // presents, and panics when it has been dropped before that.
                // With `test-support` (the demo) it also draws in between.
                window.on_next_frame(|window, _| {
                    window.on_next_frame(move |window, _| {
                        let _ = window.drop_image(old.image);
                    });
                });
            }
        }
        let Some(shot) = kept else { return };
        let pixels = shot.image.size(0);
        let of = size(px(pixels.width.0 as f32 / scale), px(pixels.height.0 as f32 / scale));
        let mut at = bounds.center() - gpui::point(of.width / 2., of.height / 2.);
        at.x = px((f32::from(at.x) * scale).round() / scale);
        at.y = px((f32::from(at.y) * scale).round() / scale);
        let _ = window.paint_image(Bounds::new(at, of), Corners::default(), shot.image.clone(), 0, false);
    }

    fn view(&self, part: Part, dark: bool, cx: &mut Context<Self>) -> impl IntoElement {
        let me = cx.entity();
        canvas(|_, _, _| (), move |bounds, (), window, cx| me.update(cx, |v, _| v.paint(part, bounds, dark, window)))
            .size_full()
    }
}

impl Render for VoxelWorld {
    fn render(&mut self, window: &mut Window, cx: &mut Context<Self>) -> impl IntoElement {
        let t = Theme::for_appearance(window.appearance());
        let now = Instant::now();
        if self.step(now) {
            window.request_animation_frame();
        } else if window.is_window_active() {
            self.beat = if self.on { (now.duration_since(self.since).as_secs_f32() * 2.) as u32 } else { 0 };
        }
        div()
            .id("voxel-world-row")
            .flex()
            .items_center()
            .gap(px(12.))
            .py(px(12.))
            .border_b_1()
            .border_color(t.line)
            .cursor_pointer()
            .on_hover(cx.listener(|v, over: &bool, _, cx| {
                v.hover = *over;
                cx.notify();
            }))
            .on_click(cx.listener(|v, _, _, cx| {
                v.on = !v.on;
                cx.emit(Switched(v.on));
                cx.notify();
            }))
            .child(
                div()
                    .debug_selector(|| "voxel-world".into())
                    .flex_shrink_0()
                    .size(px(scene::BLOCK * CELL))
                    .child(self.view(Part::Block, t.dark, cx)),
            )
            .child(
                div()
                    .flex()
                    .flex_col()
                    .flex_1()
                    .min_w(px(110.))
                    .gap(px(4.))
                    .child(div().font_family(FONT_DISPLAY).text_size(px(20.)).text_color(t.text).child("Voxel World"))
                    .child(div().text_size(px(12.5)).text_color(t.mute).child(LINE)),
            )
            .child(
                div()
                    .debug_selector(|| "voxel-world-picture".into())
                    .w(px(scene::WIDE * CELL))
                    .h(px(scene::HIGH * CELL))
                    .min_w_0()
                    .child(self.view(Part::Picture, t.dark, cx)),
            )
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    // Frames are asked for only while it changes, and only on screen.
    #[test]
    fn it_changes_and_then_stops() {
        let mut now = Instant::now();
        let mut v = VoxelWorld::new(false);
        let mut run = |v: &mut VoxelWorld, most: usize| {
            (0..most)
                .take_while(|_| {
                    now += Duration::from_millis(16);
                    v.step(now)
                })
                .count()
        };
        v.follow(true);
        assert_eq!(run(&mut v, 9), 0, "unseen, a change just is");
        assert_eq!((v.at, v.tick), (LONG, TICK));

        v.shown = true;
        assert_eq!(run(&mut v, 9), 0, "no change, no frames");
        v.follow(false);
        assert_eq!(run(&mut v, 25), 25);
        assert!(v.tick == 0. && v.at > 1., "the check goes at once, the picture takes its time");
        // Back again halfway: it goes on from where it is.
        let from = v.at;
        v.follow(true);
        assert_eq!(run(&mut v, 1), 1);
        assert!(v.at > from && v.at < from + 0.05);
        assert!((10..60).contains(&run(&mut v, 999)));
        assert_eq!((v.at, v.tick), (LONG, TICK));
        v.follow(false);
        assert!((60..100).contains(&run(&mut v, 999)));
        assert_eq!((v.at, v.tick), (0., 0.));
    }

    // After a pause it doesn't skip what it would have shown.
    #[test]
    fn a_slow_frame_makes_it_slower() {
        let mut v = VoxelWorld::new(false);
        v.shown = true;
        v.follow(true);
        assert!(v.step(Instant::now() + Duration::from_secs(5)));
        assert!(v.at <= 0.05, "{}", v.at);
    }
}
