//! What the Voxel World switch shows at one instant, as pixels. Off is a board's
//! screen as it is today: Clawd, flat, over his two meters. On the way to on he
//! leaps, the screen tips back under him and is the ground, and where he lands
//! its tiles turn over to grass, one ring after another, and his home stands up
//! from it like a pop-up book. Off again is the same way back.
//!
//! x goes right, y up, z towards whoever looks; one unit is one of Clawd's pixels.

use super::art::{art, Drawing};
use super::raster::{self, Camera, Canvas, Rgb, V3};

/// The picture's size in cells.
pub const WIDE: f32 = 84.;
pub const HIGH: f32 = 58.;
/// The check block's.
pub const BLOCK: f32 = 16.;
/// How long the way from off to on takes, in seconds, at the end of which
/// everything rests.
pub const LONG: f32 = 1.75;

/// And how long the check in its block does.
pub const TICK: f32 = 0.46;

/// The screen: its tiles, each `TILE` cells wide and high.
const TILES: (i32, i32) = (24, 18);
const TILE: f32 = 3.;
const SCREEN: (f32, f32) = (TILES.0 as f32 * TILE, TILES.1 as f32 * TILE);
/// Where on the screen his feet are.
const FEET: f32 = 17.;
/// How deep he is, like the renderer's.
const DEEP: f32 = 9.;
/// How deep the ground is at the end, a tile being as deep as it is wide.
const EARTH: f32 = 5.;

const FALLS: (f32, f32) = (0.12, 0.68);
/// He lands, and what follows starts from there.
const LANDS: f32 = 0.75;

/// A tile a cell further from him turns so much later, and takes so long. All
/// have turned over before the first thing on them stands.
const SPREAD: f32 = 0.0048;
const TURNS: f32 = 0.22;
/// So far over, and nothing of the screen shows on it any more.
const GONE: f32 = 0.6;
/// No tile moves any more.
const STILL: f32 = 1.4;

const BLACK: Rgb = [0, 0, 0];
const EDGE: Rgb = [38, 38, 38];
const TRACK: Rgb = [42, 42, 40];
const SESSION: Rgb = [120, 140, 93];
const WEEK: Rgb = [217, 119, 87];

/// The check in its block, from the left and the foot.
const CHECK: [(i32, i32); 5] = [(1, 3), (2, 2), (3, 3), (4, 4), (5, 5)];
const CREAM: Rgb = [250, 246, 236];

/// One instant of it.
#[derive(Debug, Clone, Copy, PartialEq, Default)]
pub struct Moment {
    /// How far it is from off (0) to on (`LONG`, and the block's `TICK`).
    pub at: f32,
    /// Steps for what goes on by itself: the hen and her chick.
    pub beat: u32,
    pub dark: bool,
    /// The pointer is over it.
    pub hover: bool,
}

fn part(at: f32, (from, to): (f32, f32)) -> f32 {
    ((at - from) / (to - from)).clamp(0., 1.)
}

fn smooth(t: f32) -> f32 {
    t * t * (3. - 2. * t)
}

/// To 1 and a little past it before it rests there.
fn spring(t: f32) -> f32 {
    let u = t - 1.;
    1. + u * u * (2.7 * u + 1.7)
}

fn mix(a: f32, b: f32, t: f32) -> f32 {
    a + (b - a) * t
}

fn shade(c: Rgb, by: f32) -> Rgb {
    c.map(|v| (f32::from(v) * by).round().min(255.) as u8)
}

const TOP: f32 = 1.16;
const SIDE: f32 = 0.77;

/// Always the same for the same place.
fn noise(x: i32, y: i32, k: i32) -> f32 {
    let mut n = (x.wrapping_mul(374_761_393) ^ y.wrapping_mul(668_265_263) ^ k.wrapping_mul(1_274_126_177)) as u32;
    n = (n ^ (n >> 13)).wrapping_mul(1_274_126_177);
    ((n ^ (n >> 16)) & 1023) as f32 / 1023.
}

/// A box from one corner to the other, its front, top and both sides.
fn slab(c: &mut Canvas, a: V3, b: V3, color: Rgb) {
    let [(x, y, z), (r, t, n)] = [a, b].map(|p| (p[0], p[1], p[2]));
    c.face([[x, y, n], [r, y, n], [r, t, n], [x, t, n]], color);
    c.face([[x, t, n], [r, t, n], [r, t, z], [x, t, z]], shade(color, TOP));
    c.face([[x, y, z], [x, y, n], [x, t, n], [x, t, z]], shade(color, SIDE));
    c.face([[r, y, n], [r, y, z], [r, t, z], [r, t, n]], shade(color, SIDE));
}

/// A drawing with depth. `to` says where a cell's corner is: across, up from
/// the foot, and how far behind the front.
fn solid(c: &mut Canvas, d: &Drawing, deep: f32, to: impl Fn(f32, f32, f32) -> V3) {
    for y in 0..d.rows.len() as i32 {
        let (low, high) = (y as f32, y as f32 + 1.);
        let mut x = 0;
        while x < d.wide as i32 {
            let Some(color) = d.at(x, y) else {
                x += 1;
                continue;
            };
            let from = x;
            while d.at(x, y) == Some(color) {
                x += 1;
            }
            let (left, right) = (from as f32, x as f32);
            c.quad([to(left, low, 0.), to(right, low, 0.), to(right, high, 0.), to(left, high, 0.)], color);
            if deep <= 0. {
                continue;
            }
            for i in from..x {
                if d.at(i, y + 1).is_none() {
                    let (l, r) = (i as f32, i as f32 + 1.);
                    c.face([to(l, high, 0.), to(r, high, 0.), to(r, high, deep), to(l, high, deep)], shade(color, TOP));
                }
            }
            // Each from its front to its back, as seen from its own side.
            for (at, beside, front, back) in [(left, from - 1, 0., deep), (right, x, deep, 0.)] {
                if d.at(beside, y).is_none() {
                    let side = [to(at, low, front), to(at, high, front), to(at, high, back), to(at, low, back)];
                    c.face(side, shade(color, SIDE));
                }
            }
        }
    }
}

/// Something that stands on the ground, by its foot on the left.
struct Thing {
    what: &'static Drawing,
    x: f32,
    z: f32,
    deep: f32,
    /// When it gets up.
    up: f32,
}

fn things(beat: u32) -> [Thing; 3] {
    let art = art();
    let now = |all: &'static [Drawing]| &all[beat as usize % all.len()];
    [
        Thing { what: now(&art.house), x: -33., z: -31., deep: 13., up: 1.06 },
        Thing { what: now(&art.tree), x: 15., z: -33., deep: 5., up: 1.12 },
        Thing { what: now(&art.yard), x: 15., z: -14., deep: 3., up: 1.19 },
    ]
}

/// How far a tile has turned over: 0 to 1, the sine and cosine of what is left,
/// and how high it is off the ground.
#[derive(Clone, Copy)]
struct Turn {
    done: f32,
    angle: (f32, f32),
    hop: f32,
}

struct World {
    at: f32,
    /// How far the screen has tipped over.
    tip: (f32, f32),
    tiles: Vec<Turn>,
}

impl World {
    fn new(at: f32) -> Self {
        let fall = part(at, FALLS);
        let tip = if fall >= 1. { (1., 0.) } else { (fall * fall * std::f32::consts::FRAC_PI_2).sin_cos() };
        let tiles = (0..TILES.0 * TILES.1).map(|i| {
            let x = ((i % TILES.0) as f32 + 0.5) * TILE - SCREEN.0 / 2.;
            let up = ((i / TILES.0) as f32 + 0.5) * TILE;
            let start = LANDS + x.hypot(up - FEET) * SPREAD;
            let done = part(at, (start, start + TURNS));
            let angle = (std::f32::consts::PI * (smooth(done) - 1.)).sin_cos();
            Turn { done, angle, hop: (std::f32::consts::PI * done).sin() * 2.5 }
        });
        World { at, tip, tiles: tiles.collect() }
    }

    fn tile(&self, tile: (i32, i32)) -> Turn {
        self.tiles[(tile.1 * TILES.0 + tile.0) as usize]
    }

    /// A place on the screen, and how far in front of it.
    fn on(&self, x: f32, up: f32, off: f32) -> V3 {
        let (s, c) = self.tip;
        [x, up * c + off * s, off * c - up * s]
    }

    /// How far a tile has turned over: 0 to 1.
    fn turned(&self, tile: (i32, i32)) -> f32 {
        self.tile(tile).done
    }

    /// A place on a tile as it lies once it has turned over, which it does
    /// about its middle.
    fn on_tile(&self, tile: (i32, i32), [x, up, off]: V3) -> V3 {
        let Turn { done, angle: (s, c), hop } = self.tile(tile);
        if done >= 1. {
            return self.on(x, up, off);
        }
        let (mid, half) = ((tile.1 as f32 + 0.5) * TILE, TILE / 2.);
        let (up, off) = (up - mid, off + half);
        self.on(x, mid + up * c + off * s, off * c - up * s - half + hop)
    }

    fn screen(&self, c: &mut Canvas) {
        for ty in 0..TILES.1 {
            for tx in 0..TILES.0 {
                match self.turned((tx, ty)) {
                    t if t <= 0. => self.glass((tx, ty), c),
                    t => self.earth((tx, ty), t, c),
                }
            }
        }
    }

    /// A tile that still is the screen. It gets as deep as the ground's as it
    /// falls.
    fn glass(&self, tile: (i32, i32), c: &mut Canvas) {
        let deep = TILE * part(self.at, (0.2, FALLS.1));
        for (l, u, w, color) in shown(tile) {
            let at = |dx: f32, dy: f32, off: f32| self.on(l + dx, u + dy, off);
            c.quad([at(0., 0., 0.), at(w, 0., 0.), at(w, w, 0.), at(0., w, 0.)], color);
            if deep > 0. && color == EDGE {
                c.quad([at(0., 0., 0.), at(1., 0., 0.), at(1., 0., -deep), at(0., 0., -deep)], shade(EDGE, 0.8));
                c.quad([at(0., 0., 0.), at(0., 1., 0.), at(0., 1., -deep), at(0., 0., -deep)], shade(EDGE, 0.6));
            }
        }
    }

    /// A tile that turns, or has turned, into ground.
    fn earth(&self, tile: (i32, i32), turned: f32, c: &mut Canvas) {
        let (tx, ty) = tile;
        let (x, up) = (tx as f32 * TILE - SCREEN.0 / 2., ty as f32 * TILE);
        let (r, u) = (x + TILE, up + TILE);
        let green = ground(tx, ty);
        let at = |x: f32, up: f32, off: f32| self.on_tile(tile, [x, up, off]);
        c.face([at(x, up, 0.), at(r, up, 0.), at(r, u, 0.), at(x, u, 0.)], green);
        // Its sides, where the next tile doesn't hide them.
        let open = |x: i32, y: i32| x < 0 || y < 0 || turned < 1. || self.turned((x, y)) < 1.;
        let (before, beside) = (open(tx, ty - 1), open(tx - 1, ty));
        let deep = mix(TILE, EARTH, spring(part(turned, (0.9, 1.)).min(part(self.at, (STILL - 0.2, STILL)))));
        let steps = if deep > TILE { EARTH as i32 } else { TILE as i32 };
        for k in 0..steps {
            let (high, low) = (-(k as f32) / steps as f32 * deep, -(k as f32 + 1.) / steps as f32 * deep);
            let color = if k == 0 { green } else { shade([108, 74, 48], 0.86 + 0.24 * noise(tx * 31 + ty, k, 3)) };
            // From its right to its left, seen from outside.
            let mut side = |a: (f32, f32), b: (f32, f32), by: f32| {
                c.face(
                    [at(a.0, a.1, high), at(b.0, b.1, high), at(b.0, b.1, low), at(a.0, a.1, low)],
                    shade(color, by),
                );
            };
            if before {
                side((r, up), (x, up), 0.92);
            }
            if beside {
                side((x, up), (x, u), 0.7);
            }
            if turned < 1. {
                side((x, u), (r, u), 0.92);
                side((r, u), (r, up), 0.7);
            }
        }
        // What it showed as the screen is under it now.
        if turned < GONE {
            for (l, u, w, color) in shown(tile) {
                // Turned over, its own up is down.
                let (u, d) = (2. * up + TILE - u, -TILE);
                c.face([at(l, u, d), at(l + w, u, d), at(l + w, u - w, d), at(l, u - w, d)], color);
            }
        }
    }

    fn thing(&self, c: &mut Canvas, t: &Thing) {
        let stands = part(self.at, (t.up, t.up + 0.36));
        if stands > 0. {
            let (s, co) = (spring(stands) * std::f32::consts::FRAC_PI_2).sin_cos();
            let deep = t.deep * smooth(stands);
            return solid(c, t.what, deep, |x, y, back| [t.x + x, 0.06 + y * s - back * co, t.z - y * co - back * s]);
        }
        // Flat on the ground, on whatever tiles have turned over.
        for y in 0..t.what.rows.len() as i32 {
            for x in 0..t.what.wide as i32 {
                let Some(color) = t.what.at(x, y) else { continue };
                let (l, u) = (t.x + x as f32, y as f32 - t.z);
                let tile = (((l + SCREEN.0 / 2.) / TILE).floor() as i32, (u / TILE).floor() as i32);
                if self.turned(tile) >= 0.5 {
                    let at = |dx: f32, dy: f32| self.on_tile(tile, [l + dx, u + dy, 0.06]);
                    c.quad([at(0., 0.), at(1., 0.), at(1., 1.), at(0., 1.)], color);
                }
            }
        }
    }

    fn clawd(&self, c: &mut Canvas) {
        let all = &art().clawd;
        // The jump begins with him standing, which he has done already.
        let mut left = self.at * 1000.;
        let mut d = &all[0];
        if left > 0. {
            for f in &all[1..] {
                d = f;
                left -= f.hold as f32;
                if left < 0. {
                    break;
                }
            }
        }
        let foot = self.on(0., FEET, 0.4);
        let deep = DEEP * spring(part(self.at, (0.2, 0.6)));
        let front = foot[2] + deep / 2.;
        solid(c, d, deep, |x, y, back| [x - 12., foot[1] + y, front - back]);
        let under = part(self.at, (LANDS, LANDS + 0.1));
        if under > 0. {
            let dark = [34, 58, 26];
            let y = 0.04;
            let (l, r) = (mix(0., -9., under), mix(0., 9., under));
            let (n, f) = (front + 0.8, front - deep);
            c.quad([[l, y, n], [r, y, n], [r, y, f], [l, y, f]], dark);
        }
    }

    /// The sun comes up from behind the ground.
    fn sky(&self, c: &mut Canvas) {
        // Hardly past its place: there is no more room over it.
        let past = spring(part(self.at, (1.08, 1.62))) - 1.;
        let up = 1. + if past > 0. { past * 0.3 } else { past };
        if self.at <= 1.08 {
            return;
        }
        for y in -6..6i32 {
            for x in -6..6i32 {
                let far = (x as f32 + 0.5).hypot(y as f32 + 0.5);
                if far > 6. {
                    continue;
                }
                let color = if far > 4.7 { [250, 190, 60] } else { [255, 222, 120] };
                let (l, b) = (34. + x as f32, mix(-16., 19., up) + y as f32);
                let z = -SCREEN.1 - 6.;
                c.quad([[l, b, z], [l + 1., b, z], [l + 1., b + 1., z], [l, b + 1., z]], color);
            }
        }
    }
}

/// What a tile of the screen shows: squares by their lower left corner, how wide
/// they are and their colour. One for all of it where it has a single colour.
fn shown(tile: (i32, i32)) -> impl Iterator<Item = (f32, f32, f32, Rgb)> {
    let side = TILE as i32;
    let (x, y) = (tile.0 * side, tile.1 * side);
    let cell = move |i: i32| lit(x + i % side, y + i / side);
    let plain = (1..side * side).all(|i| cell(i) == cell(0));
    let (count, wide) = if plain { (1, TILE) } else { (side * side, 1.) };
    (0..count).filter_map(move |i| {
        cell(i).map(|color| ((x + i % side) as f32 - SCREEN.0 / 2., (y + i / side) as f32, wide, color))
    })
}

/// What a cell of the screen shows: `None` outside its round corners.
fn lit(x: i32, y: i32) -> Option<Rgb> {
    let (w, h) = (SCREEN.0 as i32, SCREEN.1 as i32);
    let (dx, dy) = (x.min(w - 1 - x), y.min(h - 1 - y));
    const ROUND: [i32; 5] = [5, 3, 2, 1, 1];
    let cut = |a: i32, b: i32| ROUND.get(b as usize).is_some_and(|r| a < *r);
    if cut(dx, dy) {
        return None;
    }
    if dx == 0 || dy == 0 || cut(dx - 1, dy) || cut(dx, dy - 1) {
        return Some(EDGE);
    }
    for (foot, used, color) in [(10, 22, SESSION), (5, 35, WEEK)] {
        let along = x - 9;
        if (foot..foot + 3).contains(&y) && (0..w - 18).contains(&along) {
            return Some(if along < used { color } else { TRACK });
        }
    }
    Some(BLACK)
}

/// The ground of a tile: his lane along the front, grass behind it.
fn ground(x: i32, y: i32) -> Rgb {
    let lane = (2..5).contains(&y) || (y == 1 && noise(x, y, 5) > 0.6) || (y == 5 && noise(x, y, 6) > 0.75);
    let path = (5..10).contains(&y) && (4..7).contains(&(x + (y - 5) / 3));
    let color = if path {
        [206, 184, 140]
    } else if lane {
        [128, 88, 58]
    } else {
        [74, 146, 58]
    };
    shade(color, 0.88 + 0.22 * noise(x, y, 1))
}

impl Moment {
    /// The picture, `cell` pixels to a cell: its size, and blue, green, red and
    /// alpha of every pixel.
    pub fn picture(&self, cell: f32) -> (u32, u32, Vec<u8>) {
        let k = smooth(part(self.at, (0.1, 1.0)));
        let camera = Camera {
            at: [mix(0., 1., k), mix(SCREEN.1 / 2., 8.8, k), mix(0., -SCREEN.1 / 2., k)],
            yaw: 0.3 * k,
            pitch: 0.4 * k,
            zoom: mix(1., 0.92, k),
        };
        let w = World::new(self.at);
        raster::picture((WIDE, HIGH), cell, camera, |c| {
            w.screen(c);
            w.sky(c);
            for t in things(self.beat) {
                w.thing(c, &t);
            }
            w.clawd(c);
        })
    }

    /// The box to tick: a hollow stone block a check grows out of.
    pub fn block(&self, cell: f32) -> (u32, u32, Vec<u8>) {
        let camera = Camera { at: [0., 0., 0.], yaw: 0.3, pitch: 0.3, zoom: 1. };
        raster::picture((BLOCK, BLOCK), cell, camera, |c| self.stone(c))
    }

    fn stone(&self, c: &mut Canvas) {
        let stone: Rgb = if self.dark { [112, 112, 110] } else { [176, 176, 172] };
        let stone = shade(stone, if self.hover { 1.15 } else { 1. });
        let hollow = if self.dark { [30, 30, 30] } else { [92, 92, 90] };
        // Seven voxels wide, each of them larger than those of the picture.
        const SIZE: f32 = 1.75;
        let mut voxel = |x: i32, y: i32, back: f32, front: f32, color: Rgb| {
            let (l, b) = (x as f32 - 3.5, y as f32 - 3.5);
            let [a, b] = [[l, b, back], [l + 1., b + 1., front]].map(|p| p.map(|v| v * SIZE));
            slab(c, a, b, color);
        };
        for y in 0..7 {
            for x in 0..7 {
                let rim = x == 0 || y == 0 || x == 6 || y == 6;
                let color = if rim { shade(stone, 0.94 + 0.12 * noise(x, y, 9)) } else { hollow };
                voxel(x, y, -2.5, if rim { 2. } else { 0.8 }, color);
                // It fills up from the left, and the check comes out furthest.
                let start = 0.02 + x as f32 * 0.035 + y as f32 * 0.012;
                let t = part(self.at, (start, start + 0.2));
                if !rim && t > 0. {
                    let check = CHECK.contains(&(x, y));
                    let color = if check { CREAM } else { shade(WEEK, 0.95 + 0.1 * noise(x, y, 4)) };
                    voxel(x, y, 0., mix(0.8, if check { 2.7 } else { 2. }, spring(t)), color);
                }
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn at(at: f32) -> Moment {
        Moment { at, ..Default::default() }
    }

    /// Every sixtieth of a second on the way.
    fn way() -> impl Iterator<Item = f32> {
        (0..=(LONG * 60.) as i32).map(|i| i as f32 / 60.)
    }

    // Off is flat: each cell of the screen and of him is a square of one
    // colour, as a board shows them.
    #[test]
    fn off_is_a_flat_screen() {
        const CELL: usize = 2;
        let (wide, _, pixels) = at(0.).picture(CELL as f32);
        let (left, top) = ((WIDE - SCREEN.0) as usize / 2, (HIGH - SCREEN.1) as usize / 2);
        let him = &art().clawd[0];
        for y in 0..HIGH as usize * CELL {
            for x in 0..WIDE as usize * CELL {
                let cell = ((x / CELL) as i32 - left as i32, SCREEN.1 as i32 - 1 - ((y / CELL) as i32 - top as i32));
                let inside = (0..SCREEN.0 as i32).contains(&cell.0) && (0..SCREEN.1 as i32).contains(&cell.1);
                let screen = if inside { lit(cell.0, cell.1) } else { None };
                let want = him.at(cell.0 - 24, cell.1 - FEET as i32).or(screen);
                let i = (y * wide as usize + x) * 4;
                let is = (pixels[i + 3] > 0).then(|| [pixels[i + 2], pixels[i + 1], pixels[i]]);
                assert_eq!(is, want, "at {x}, {y}");
            }
        }
    }

    // A thing is up a third of its way through, and swings back from there.
    // By then nothing may be left of the black screen, on the way back either.
    #[test]
    fn nothing_stands_on_a_black_screen() {
        for now in way() {
            let w = World::new(now);
            let stands = things(0).iter().any(|t| spring(part(now, (t.up, t.up + 0.36))) > 0.7);
            let sun = now > 1.08 + 0.1;
            let black = (0..TILES.0).any(|x| (0..TILES.1).any(|y| w.turned((x, y)) < GONE));
            assert!(!(black && (stands || sun)), "at {now} s");
        }
    }

    #[test]
    fn no_tile_moves_once_all_is_still() {
        let w = World::new(STILL);
        assert!((0..TILES.0).all(|x| (0..TILES.1).all(|y| w.turned((x, y)) >= 1.)));
        assert_eq!(at(LONG).picture(2.), at(LONG + 9.).picture(2.));
        assert_eq!(at(TICK).block(2.), at(LONG).block(2.));
        assert_ne!(at(TICK).block(2.), at(0.).block(2.));
    }

    // Nothing is cut off at the edge of the picture at any time.
    #[test]
    fn everything_fits() {
        let clear = |(wide, high, pixels): (u32, u32, Vec<u8>), what: &str| {
            assert_eq!(pixels.len(), (wide * high * 4) as usize);
            for (i, p) in pixels.as_chunks::<4>().0.iter().enumerate() {
                let (x, y) = (i as u32 % wide, i as u32 / wide);
                let edge = x == 0 || y == 0 || x == wide - 1 || y == high - 1;
                assert!(!edge || p[3] == 0, "{what}: {x}, {y}");
            }
        };
        for now in way() {
            clear(at(now).picture(1.), &format!("picture at {now} s"));
            clear(at(now).block(2.), &format!("block at {now} s"));
        }
    }
}
