//! When Claude Code was prompted, for the days before the app counted
//! ([`crate::town`]).
//!
//! Claude Code appends every prompt to `<config dir>/history.jsonl`, with the
//! text and a `timestamp` in milliseconds. Only that number is taken: the rest
//! of a line is skipped as it is parsed, and nothing of it is kept, logged or
//! sent. Transcripts (`projects/`, many gigabytes) are never opened.

use std::collections::{BTreeMap, BTreeSet};
use std::fs::File;
use std::io::{self, BufRead, BufReader, Read, Seek, SeekFrom};
use std::path::{Path, PathBuf};

use serde::Deserialize;

use crate::town::LocalTime;

/// No more than this from the end of each file: thousands of prompts.
pub const TAIL_BYTES: u64 = 8 * 1024 * 1024;

/// All we want of a line.
#[derive(Deserialize)]
struct Line {
    timestamp: f64,
}

/// How many prompts each local day had, over all of `config_dirs`. A file that
/// is missing or can't be read has none, and a line that isn't a prompt with a
/// time in the past isn't counted.
pub fn prompts_by_day(config_dirs: &[PathBuf], at: LocalTime) -> BTreeMap<i64, u32> {
    let mut days = BTreeMap::new();
    let mut seen = BTreeSet::new();
    for dir in config_dirs {
        let path = dir.join("history.jsonl");
        // Two folders can share one file by a link.
        let Ok(path) = path.canonicalize() else { continue };
        if !seen.insert(path.clone()) {
            continue;
        }
        let read = each_prompt(&path, TAIL_BYTES, |ts| {
            if ts > 0 && ts <= at.now {
                *days.entry(at.day_of(ts)).or_insert(0) += 1;
            }
        });
        if let Err(e) = read {
            log::info!("{}: {e}", path.display());
        }
    }
    days
}

/// The unix time of each prompt in the last `tail` bytes of `path`.
fn each_prompt(path: &Path, tail: u64, mut f: impl FnMut(i64)) -> io::Result<()> {
    if !path.metadata()?.is_file() {
        return Err(io::Error::other("not a file"));
    }
    let mut file = File::open(path)?;
    let len = file.metadata()?.len();
    let from = len.saturating_sub(tail);
    file.seek(SeekFrom::Start(from))?;
    let mut lines = BufReader::new(file.take(tail));
    let mut line = Vec::new();
    let mut partial = from > 0;
    loop {
        line.clear();
        if lines.read_until(b'\n', &mut line)? == 0 {
            return Ok(());
        }
        if std::mem::take(&mut partial) {
            continue;
        }
        if let Ok(l) = serde_json::from_slice::<Line>(&line) {
            f((l.timestamp / 1000.0) as i64);
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    const NOW: i64 = 1_760_000_000;
    const AT: LocalTime = LocalTime { now: NOW, utc_offset_secs: 0 };

    fn folder(name: &str) -> PathBuf {
        let dir = std::env::temp_dir().join(format!("cm-history-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(&dir).unwrap();
        dir
    }

    fn line(ts: i64, text: &str) -> String {
        let v = serde_json::json!({"display": text, "pastedContents": {"1": {"content": text}},
            "timestamp": ts * 1000 + 683, "project": "/p", "sessionId": "s"});
        format!("{v}\n")
    }

    #[test]
    fn counts_prompts_by_local_day() {
        let dir = folder("days");
        let (a, b, none) = (dir.join("a"), dir.join("b"), dir.join("none"));
        std::fs::create_dir_all(&a).unwrap();
        std::fs::create_dir_all(&b).unwrap();
        let day = AT.day_of(NOW);
        let midnight = day * 86_400;
        let mut text = line(midnight - 1, "yesterday") + &line(midnight, "today");
        text += "not json\n{\"display\":\"no time\"}\n{\"timestamp\":\"soon\"}\n[1]\n\n";
        text += &line(NOW + 60, "tomorrow");
        text += &line(NOW, "\"timestamp\":1000000000000, and a \u{e9}");
        text += "{\"display\":\"still being writ";
        std::fs::write(a.join("history.jsonl"), text).unwrap();
        std::fs::write(b.join("history.jsonl"), line(midnight - 5, "x")).unwrap();
        let dirs = [a, b, none];
        assert_eq!(prompts_by_day(&dirs, AT), BTreeMap::from([(day - 1, 2), (day, 2)]));
        // An hour east the last two of yesterday were today.
        let east = LocalTime { utc_offset_secs: 3600, ..AT };
        assert_eq!(prompts_by_day(&dirs, east), BTreeMap::from([(day, 4)]));
        let _ = std::fs::remove_dir_all(&dir);
    }

    #[test]
    fn reads_only_the_end_of_a_long_file() {
        let dir = folder("tail");
        let path = dir.join("history.jsonl");
        let lines: Vec<String> = (0..100).map(|i| line(NOW - 100 + i, &"x".repeat(50))).collect();
        std::fs::write(&path, lines.concat()).unwrap();
        let tail = lines[97..].concat().len() as u64 + 10;
        let mut got = Vec::new();
        each_prompt(&path, tail, |t| got.push(t)).unwrap();
        assert_eq!(got, [NOW - 3, NOW - 2, NOW - 1], "without the line it began in");
        let _ = std::fs::remove_dir_all(&dir);
    }

    #[cfg(unix)]
    #[test]
    fn a_file_two_folders_share_counts_once() {
        let dir = folder("link");
        let (a, b) = (dir.join("a"), dir.join("b"));
        std::fs::create_dir_all(&a).unwrap();
        std::fs::write(a.join("history.jsonl"), line(NOW, "x")).unwrap();
        std::os::unix::fs::symlink(&a, &b).unwrap();
        assert_eq!(prompts_by_day(&[a, b], AT).values().sum::<u32>(), 1);
        let _ = std::fs::remove_dir_all(&dir);
    }
}
