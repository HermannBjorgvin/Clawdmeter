//! `clawdmeter screenshot [out.png]`: the board's screen as a PNG, over
//! Bluetooth, for checking UI on hardware without a USB cable. It's the
//! picture the serial `screenshot` command dumps. The running tray app holds
//! the board's link, so this asks it (`AppCommand::Screenshot`) and waits for
//! the outcome in its status file.

use std::path::{Path, PathBuf};
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};

use clawdmeter_core::{unix_now, Paths};

use crate::ipc::{self, AppCommand, ShotSnapshot};

/// The whole wait. The board takes a second or two, and the app asks again
/// when one arrives damaged.
const TIMEOUT: Duration = Duration::from_secs(60);
/// No word of the request in the status this long: nobody took it.
const PICKUP: Duration = Duration::from_secs(10);

/// Run it; the process exit code.
pub fn run(paths: &Paths, out: Option<&str>) -> i32 {
    match take(paths, Path::new(out.unwrap_or("screenshot.png"))) {
        Ok((path, width, height)) => {
            println!("saved {} ({width}x{height})", path.display());
            0
        }
        Err(e) => {
            eprintln!("{e}");
            1
        }
    }
}

fn take(paths: &Paths, out: &Path) -> Result<(PathBuf, u16, u16), String> {
    // The tray runs elsewhere: it needs the whole path.
    let path = std::path::absolute(out).map_err(|e| format!("{}: {e}", out.display()))?;
    if path.to_string_lossy().contains(['\n', '\r']) {
        return Err("The path can't contain a line break.".into());
    }
    if !ipc::read_status(paths).is_some_and(|s| s.alive(unix_now())) {
        return Err("Clawdmeter isn't running. Start the app (`clawdmeter --daemon` takes no commands).".into());
    }
    let id = SystemTime::now().duration_since(UNIX_EPOCH).map(|d| d.as_millis() as u64).unwrap_or(0);
    ipc::send_command(paths, &AppCommand::Screenshot { id, path: path.clone() })
        .map_err(|e| format!("Couldn't ask the app. {}", crate::errors::io_message(&e)))?;
    let start = Instant::now();
    loop {
        std::thread::sleep(Duration::from_millis(200));
        let shot = ipc::read_status(paths).and_then(|s| s.screenshots.into_iter().find(|x| x.id == id));
        if let Some(r) = outcome(shot.as_ref(), start.elapsed()) {
            return r.map(|(w, h)| (path, w, h));
        }
    }
}

/// What a request's entry in the status (or its absence, `waited` after
/// asking) means: `None` while it's still on its way.
fn outcome(shot: Option<&ShotSnapshot>, waited: Duration) -> Option<Result<(u16, u16), String>> {
    match shot {
        Some(s) if s.state == "done" => Some(Ok((s.width, s.height))),
        Some(s) if s.state == "failed" => Some(Err(s.error.clone().unwrap_or_else(|| "The screenshot failed.".into()))),
        None if waited > PICKUP => Some(Err("The running Clawdmeter didn't take the request: it's older than \
                                             screenshots over Bluetooth."
            .into())),
        _ if waited > TIMEOUT => Some(Err("No screenshot came within a minute.".into())),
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
        assert!(matches!(outcome(Some(&snap("taking")), s(61)), Some(Err(_))));
        assert_eq!(outcome(None, s(5)), None);
        assert!(matches!(outcome(None, s(11)), Some(Err(_))));
    }
}
