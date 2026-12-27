//! Solid shapes into pixels: flat-coloured quads with a depth for every pixel,
//! seen by a camera that can turn. No GPUI in here.

pub type V3 = [f32; 3];
pub type Rgb = [u8; 3];

/// From this many pixels to a cell on, their steps are too small to see. Below
/// it, pixels are drawn twice as fine, each way, and averaged.
const CRISP: f32 = 8.;
/// A large picture is drawn in up to so many bands at once, each at least this
/// many pixels high.
const BANDS: usize = 4;
const BAND: usize = 40;
/// How far away the camera is, in cells: far, so things keep their size.
const FAR: f32 = 260.;

/// Where the picture is seen from. With no turn at all, a cell at z 0 is
/// exactly `cell` pixels.
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct Camera {
    /// What is in the middle of the picture.
    pub at: V3,
    /// Turned to his left side, and up over him (radians).
    pub yaw: f32,
    pub pitch: f32,
    /// How large everything is.
    pub zoom: f32,
}

/// What `draw` draws, `size` cells large and `cell` pixels to a cell: its size
/// in pixels, and blue, green, red and alpha of each.
pub fn picture(size: (f32, f32), cell: f32, camera: Camera, draw: impl Fn(&mut Canvas) + Sync) -> (u32, u32, Vec<u8>) {
    let (wide, high) = ((size.0 * cell).round() as usize, (size.1 * cell).round() as usize);
    let bands = (high / BAND).clamp(1, BANDS);
    let band = |i: usize| {
        let mut canvas = Canvas::new((wide, high), (high * i / bands, high * (i + 1) / bands), cell, camera);
        draw(&mut canvas);
        canvas.pixels()
    };
    let pixels = std::thread::scope(|s| {
        let band = &band;
        let others: Vec<_> = (1..bands).map(|i| s.spawn(move || band(i))).collect();
        let mut all = band(0);
        for other in others {
            all.extend(other.join().unwrap_or_default());
        }
        all
    });
    (wide as u32, high as u32, pixels)
}

pub struct Canvas {
    /// So many times as fine as the finished picture.
    fine: usize,
    wide: usize,
    high: usize,
    /// The middle of the picture, from the top left of this band.
    middle: (f32, f32),
    cell: f32,
    turn: [f32; 4],
    at: V3,
    /// How near each pixel is, 0 where there is nothing.
    near: Vec<f32>,
    /// From the highest byte: alpha, red, green, blue.
    color: Vec<u32>,
}

impl Canvas {
    /// The rows `from` to `to` of a picture `wide` by `high` pixels.
    fn new((wide, high): (usize, usize), (from, to): (usize, usize), cell: f32, camera: Camera) -> Self {
        let fine = if cell < CRISP { 2 } else { 1 };
        let ((ys, yc), (ps, pc)) = (camera.yaw.sin_cos(), camera.pitch.sin_cos());
        let (wide, high, from, to) = (wide * fine, high * fine, from * fine, to * fine);
        Canvas {
            fine,
            wide,
            high: to - from,
            middle: (wide as f32 / 2., high as f32 / 2. - from as f32),
            cell: cell * fine as f32 * camera.zoom,
            turn: [ys, yc, ps, pc],
            at: camera.at,
            near: vec![0.; wide * (to - from)],
            color: vec![0; wide * (to - from)],
        }
    }

    /// Across, down, and how near.
    fn place(&self, p: V3) -> V3 {
        let [ys, yc, ps, pc] = self.turn;
        let [x, y, z] = [p[0] - self.at[0], p[1] - self.at[1], p[2] - self.at[2]];
        let (x, z) = (x * yc + z * ys, z * yc - x * ys);
        let (y, z) = (y * pc - z * ps, z * pc + y * ps);
        let size = FAR / (FAR - z);
        [self.middle.0 + x * size * self.cell, self.middle.1 - y * size * self.cell, size]
    }

    /// A flat shape with four corners, in order round it.
    pub fn quad(&mut self, corners: [V3; 4], color: Rgb) {
        let corners = corners.map(|p| self.place(p));
        self.fill(corners, turn(corners), color);
    }

    /// The same, seen from one side only: where its corners go round against
    /// the clock.
    pub fn face(&mut self, corners: [V3; 4], color: Rgb) {
        let corners = corners.map(|p| self.place(p));
        let area = turn(corners);
        if area < 0. {
            self.fill(corners, area, color);
        }
    }

    fn fill(&mut self, corners: [V3; 4], area: f32, color: Rgb) {
        if area.abs() < 1e-3 {
            return;
        }
        // How near it is, by the pixel: so much more to the right, and down.
        let [a, b, c, _] = corners;
        let (ab, ac) = ([b[0] - a[0], b[1] - a[1], b[2] - a[2]], [c[0] - a[0], c[1] - a[1], c[2] - a[2]]);
        let right = (ab[2] * ac[1] - ac[2] * ab[1]) / area;
        let down = (ac[2] * ab[0] - ab[2] * ac[0]) / area;
        // Each edge ends the rows on its side. A hair more than it does, so
        // that no gap shows between two shapes.
        const HAIR: f32 = 0.01;
        let mut sides = [(true, 0., 0.); 4];
        let mut count = 0;
        for i in 0..4 {
            let (p, q) = (corners[i], corners[(i + 1) % 4]);
            let high = q[1] - p[1];
            if high.abs() > 1e-3 {
                let slope = (q[0] - p[0]) / high;
                let starts = (high > 0.) == (area < 0.);
                let hair = HAIR * (1. + slope.abs());
                sides[count] = (starts, p[0] - p[1] * slope + if starts { -hair } else { hair }, slope);
                count += 1;
            }
        }
        let ends = |k: usize, most: usize| {
            let low = corners.iter().fold(f32::MAX, |v, p| v.min(p[k])) - HAIR;
            let high = corners.iter().fold(f32::MIN, |v, p| v.max(p[k])) + HAIR;
            ((low - 0.5).ceil().max(0.), (high - 0.5).floor().min(most as f32 - 1.))
        };
        let ((left, last), (top, foot)) = (ends(0, self.wide), ends(1, self.high));
        if last < left || foot < top {
            return;
        }
        let color = u32::from_be_bytes([255, color[0], color[1], color[2]]);
        for row in top as usize..=foot as usize {
            let y = row as f32 + 0.5;
            let (mut from, mut to) = (left + 0.5, last + 0.5);
            for (starts, x, slope) in &sides[..count] {
                let x = x + slope * y;
                if *starts {
                    from = from.max(x);
                } else {
                    to = to.min(x);
                }
            }
            if to < from {
                continue;
            }
            let (from, to) = ((from - 0.5).ceil() as usize, (to + 0.5).floor() as usize);
            let row = row * self.wide;
            let Some(depths) = self.near.get_mut(row + from..row + to) else { continue };
            let colors = &mut self.color[row + from..row + to];
            let mut here = a[2] + (from as f32 + 0.5 - a[0]) * right + (y - a[1]) * down;
            for (depth, seen) in depths.iter_mut().zip(colors) {
                if here > *depth {
                    (*depth, *seen) = (here, color);
                }
                here += right;
            }
        }
    }

    /// The finished pixels: blue, green, red and alpha of each.
    fn pixels(&self) -> Vec<u8> {
        if self.fine == 1 {
            return self.color.iter().flat_map(|c| c.to_le_bytes()).collect();
        }
        let mut out = Vec::with_capacity(self.color.len());
        for rows in self.color.chunks_exact(self.wide * 2) {
            let (upper, lower) = rows.split_at(self.wide);
            for (a, b) in upper.as_chunks::<2>().0.iter().zip(lower.as_chunks::<2>().0) {
                let four = [a[0], a[1], b[0], b[1]];
                if four == [four[0]; 4] {
                    out.extend_from_slice(&four[0].to_le_bytes());
                    continue;
                }
                // Only what is there counts for the colour: nothing isn't black.
                let sum = |shift: u32| four.iter().map(|c| c >> shift & 255).sum::<u32>();
                let there = sum(24) / 255;
                out.extend([sum(0) / there, sum(8) / there, sum(16) / there, sum(24) / 4].map(|v| v as u8));
            }
        }
        out
    }
}

/// Which way round the corners go, and how large the shape is: below zero is
/// against the clock.
fn turn([a, b, c, _]: [V3; 4]) -> f32 {
    (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
}

#[cfg(test)]
mod tests {
    use super::*;

    // Drawn in bands, a picture is the same as in one piece, to the pixel.
    #[test]
    fn bands_leave_no_seam() {
        let camera = Camera { at: [1., 2., 3.], yaw: 0.3, pitch: 0.4, zoom: 0.9 };
        let draw = |c: &mut Canvas| {
            for i in 0..20 {
                let (x, y) = (i as f32 * 1.7 - 17., i as f32 * 1.9 - 19.);
                c.quad([[x, y, 0.], [x + 9., y, 1.], [x + 9., y + 7., 2.], [x, y + 7., 1.]], [i * 9, 40, 200 - i * 9]);
            }
        };
        for cell in [4., CRISP] {
            let (wide, high, pixels) = picture((40., 45.), cell, camera, draw);
            let size = (wide as usize, high as usize);
            let mut whole = Canvas::new(size, (0, size.1), cell, camera);
            draw(&mut whole);
            assert!(whole.pixels() == pixels, "{cell} pixels to a cell");
        }
    }

    #[test]
    fn the_nearer_one_is_seen_and_a_face_only_from_its_side() {
        let camera = Camera { at: [0.; 3], yaw: 0., pitch: 0., zoom: 1. };
        let square = |z: f32| [[-2., -2., z], [2., -2., z], [2., 2., z], [-2., 2., z]];
        let middle = |draw: &(dyn Fn(&mut Canvas) + Sync)| {
            let (wide, _, pixels) = picture((8., 8.), 2., camera, draw);
            let i = (wide as usize * 8 + 8) * 4;
            [pixels[i + 2], pixels[i + 1], pixels[i], pixels[i + 3]]
        };
        let (near, far) = ([200, 0, 0], [0, 0, 200]);
        assert_eq!(middle(&|c| (c.quad(square(1.), near), c.quad(square(0.), far)).0), [200, 0, 0, 255]);
        assert_eq!(middle(&|c| (c.quad(square(0.), far), c.quad(square(1.), near)).0), [200, 0, 0, 255]);
        assert_eq!(middle(&|c| c.face(square(0.), near)), [200, 0, 0, 255]);
        let mut back = square(0.);
        back.reverse();
        assert_eq!(middle(&|c| c.face(back, near)), [0, 0, 0, 0]);
        assert_eq!(middle(&|c| c.quad(back, near)), [200, 0, 0, 255]);
    }
}
