//! The drawings in `art.txt`, which tools/voxel/switch_art.py takes from the
//! Voxel World renderer: Clawd's official jump and a few things from round his
//! home. One cell is one of Clawd's pixels.

use std::sync::OnceLock;

use super::raster::Rgb;

#[derive(Debug, Default)]
pub struct Drawing {
    pub wide: usize,
    /// How long this one is up, in a series of them (ms).
    pub hold: u32,
    /// From the top.
    pub rows: Vec<Vec<Option<Rgb>>>,
}

impl Drawing {
    /// The colour of a cell, counted from the left and from the foot.
    pub fn at(&self, x: i32, y: i32) -> Option<Rgb> {
        let row = usize::try_from(self.rows.len() as i32 - 1 - y).ok()?;
        self.rows.get(row)?.get(usize::try_from(x).ok()?).copied().flatten()
    }

    fn mirrored(mut self) -> Self {
        for row in &mut self.rows {
            row.resize(self.wide, None);
            row.reverse();
        }
        self
    }
}

#[derive(Debug, Default)]
pub struct Art {
    /// The jump, frame by frame. The first is him standing.
    pub clawd: Vec<Drawing>,
    /// His first home, its door on the left.
    pub house: Vec<Drawing>,
    /// The hen in the yard and her chick.
    pub yard: Vec<Drawing>,
    pub tree: Vec<Drawing>,
}

pub fn art() -> &'static Art {
    static ART: OnceLock<Art> = OnceLock::new();
    ART.get_or_init(|| read(include_str!("art.txt")))
}

fn read(text: &str) -> Art {
    let mut colors = [None; 128];
    let mut art = Art::default();
    let mut blocks = text.split("\n# ");
    for line in blocks.next().unwrap_or_default().lines().skip(1) {
        let (letter, hex) = (line.as_bytes()[0], u32::from_str_radix(&line[2..], 16).unwrap_or_default());
        colors[usize::from(letter & 127)] = Some([(hex >> 16) as u8, (hex >> 8) as u8, hex as u8]);
    }
    for block in blocks {
        let (head, rows) = block.split_once('\n').unwrap_or_default();
        let (name, hold) = head.split_once(' ').unwrap_or((head, ""));
        let rows: Vec<Vec<_>> =
            rows.lines().map(|r| r.bytes().map(|c| colors[usize::from(c & 127)]).collect()).collect();
        let wide = rows.iter().map(Vec::len).max().unwrap_or_default();
        let d = Drawing { wide, hold: hold.parse().unwrap_or_default(), rows };
        match name {
            "clawd" => art.clawd.push(d),
            "house" => art.house.push(d.mirrored()),
            "yard" => art.yard.push(d),
            _ => art.tree.push(d),
        }
    }
    art
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_drawings_are_all_there() {
        let art = art();
        assert_eq!(art.clawd.len(), 14);
        for d in &art.clawd {
            assert!(d.hold > 0 && (20..=24).contains(&d.wide) && d.rows.len() == 30, "{} x {}", d.wide, d.rows.len());
        }
        assert!(art.clawd[0].rows == art.clawd[13].rows, "he lands as he stood");
        for d in [&art.house, &art.yard, &art.tree].into_iter().flatten() {
            assert!(d.rows.iter().flatten().any(Option::is_some));
        }
        // Mirrored: the door is on the left, and the roof goes down to the right.
        assert!(art.house[0].at(0, 0).is_none() || art.house[0].at(45, 0).is_some());
        assert_eq!(art.house[0].at(-1, 0), None);
        assert_eq!(art.house[0].at(0, 99), None);
    }
}
