//! `clawdmeter screenshot [out.png]`: the board's screen as a PNG, over
//! Bluetooth, for checking UI on hardware without a USB cable. It's the
//! picture the serial `screenshot` command dumps. The running tray app holds
//! the board's link, so this asks it (`AppCommand::Screenshot`), waits for
//! the outcome in its status file, and moves the PNG it saved in the state
//! dir (`ipc::shot_file`) to `out.png`.

use std::path::Path;
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};

use clawdmeter_core::{unix_now, Paths};

use crate::ipc::{self, AppCommand, ShotSnapshot};

/// The whole wait: the app's own limit (`clawdmeter_ble::SHOT_BUDGET`, and
/// 10 s past it if a Bluetooth call hangs), plus time for it to pick the
/// request up and save the picture.
const TIMEOUT: Duration = Duration::from_secs(90);
/// No word of the request in the status this long: nobody took it.
const PICKUP: Duration = Duration::from_secs(15);
/// A saved screenshot nobody came for (its command gave up) goes after this.
const LEFTOVER: Duration = Duration::from_secs(600);

/// Run it; the process exit code.
pub fn run(paths: &Paths, out: Option<&str>) -> i32 {
    let out = Path::new(out.unwrap_or("screenshot.png"));
    match take(paths, out) {
        Ok((width, height)) => {
            println!("saved {} ({width}x{height})", out.display());
            0
        }
        Err(e) => {
            eprintln!("{e}");
            1
        }
    }
}

fn take(paths: &Paths, out: &Path) -> Result<(u16, u16), String> {
    if !ipc::read_status(paths).is_some_and(|s| s.alive(unix_now())) {
        return Err("Clawdmeter isn't running. Start the app (`clawdmeter --daemon` takes no commands).".into());
    }
    remove_leftovers(&paths.state_dir);
    let id = SystemTime::now().duration_since(UNIX_EPOCH).map(|d| d.as_millis() as u64).unwrap_or(0);
    ipc::send_command(paths, &AppCommand::Screenshot { id })
        .map_err(|e| format!("Couldn't ask the app. {}", crate::errors::io_message(&e)))?;
    let start = Instant::now();
    let size = loop {
        std::thread::sleep(Duration::from_millis(200));
        let shot = ipc::read_status(paths).and_then(|s| s.screenshots.into_iter().find(|x| x.id == id));
        if let Some(r) = outcome(shot.as_ref(), start.elapsed()) {
            break r?;
        }
    };
    let saved = ipc::shot_file(paths, id);
    move_file(&saved, out).map_err(|e| {
        format!("Couldn't save {}. {} It's in {}.", out.display(), crate::errors::io_message(&e), saved.display())
    })?;
    Ok(size)
}

/// Rename, or copy and remove where a rename can't cross the disks.
fn move_file(from: &Path, to: &Path) -> std::io::Result<()> {
    if std::fs::rename(from, to).is_ok() {
        return Ok(());
    }
    std::fs::copy(from, to)?;
    let _ = std::fs::remove_file(from);
    Ok(())
}

/// Screenshots in the state dir older than [`LEFTOVER`]: their command gave
/// up before the app saved them.
fn remove_leftovers(state_dir: &Path) {
    let Ok(entries) = std::fs::read_dir(state_dir) else { return };
    for e in entries.flatten() {
        let name = e.file_name();
        let name = name.to_string_lossy();
        let ours = (name.starts_with("screenshot-") || name.starts_with(".screenshot-"))
            && (name.ends_with(".png") || name.ends_with(".png.part"));
        let old = e.metadata().and_then(|m| m.modified()).ok().and_then(|t| t.elapsed().ok()) > Some(LEFTOVER);
        if ours && old {
            let _ = std::fs::remove_file(e.path());
        }
    }
}

/// What a request's entry in the status (or its absence, `waited` after
/// asking) means: `None` while it's still on its way.
fn outcome(shot: Option<&ShotSnapshot>, waited: Duration) -> Option<Result<(u16, u16), String>> {
    match shot {
        Some(s) if s.state == "done" => Some(Ok((s.width, s.height))),
        Some(s) if s.state == "failed" => Some(Err(s.error.clone().unwrap_or_else(|| "The screenshot failed.".into()))),
        None if waited > PICKUP => Some(Err("The running Clawdmeter didn't pick the request up. It may predate \
                                             screenshots over Bluetooth (update it), or be busy: try again."
            .into())),
        _ if waited > TIMEOUT => Some(Err(format!("No screenshot came within {} s.", TIMEOUT.as_secs()))),
        _ => None,
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn snap(state: &str) -> ShotSnapshot {
        ShotSnapshot { id: 1, state: state.into(), width: 480, height: 480, error: None }
    }

    #[test]
    fn reads_the_outcome() {
        let s = Duration::from_secs;
        assert_eq!(outcome(Some(&snap("done")), s(1)), Some(Ok((480, 480))));
        let failed = ShotSnapshot { error: Some("The board isn't connected over Bluetooth.".into()), ..snap("failed") };
        assert_eq!(outcome(Some(&failed), s(1)), Some(Err("The board isn't connected over Bluetooth.".into())));
        assert_eq!(outcome(Some(&snap("taking")), s(30)), None);
        assert_eq!(outcome(Some(&snap("taking")), s(85)), None);
        assert!(matches!(outcome(Some(&snap("taking")), s(91)), Some(Err(_))));
        assert_eq!(outcome(None, s(14)), None);
        assert!(matches!(outcome(None, s(16)), Some(Err(_))));
    }

    #[test]
    fn removes_only_old_leftovers() {
        let dir = std::env::temp_dir().join(format!("clawdmeter-shot-leftovers-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let old = std::time::SystemTime::now() - LEFTOVER - Duration::from_secs(60);
        let touch = |name: &str, at: Option<std::time::SystemTime>| {
            let f = std::fs::File::create(dir.join(name)).unwrap();
            if let Some(at) = at {
                f.set_modified(at).unwrap();
            }
        };
        touch("screenshot-1.png", Some(old));
        touch(".screenshot-2.png.part", Some(old));
        touch("screenshot-3.png", None);
        touch("config", Some(old));
        remove_leftovers(&dir);
        let mut left: Vec<_> =
            std::fs::read_dir(&dir).unwrap().map(|e| e.unwrap().file_name().into_string().unwrap()).collect();
        left.sort();
        assert_eq!(left, ["config", "screenshot-3.png"]);
        std::fs::remove_dir_all(&dir).unwrap();
    }
}
