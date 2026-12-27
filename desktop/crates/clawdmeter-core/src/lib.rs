//! Pure logic for the Clawdmeter desktop daemon.
//!
//! Nothing in here talks to Bluetooth or draws a window. The modules:
//!
//! * [`paths`], [`config`]: the shared state dir (`~/.config/clawdmeter`) and its files.
//! * [`usage`]: run and parse `claude --output-format json -p /usage`.
//! * [`oauth`]: usage from Claude's usage endpoint with Claude Code's stored sign-in.
//! * [`codex`]: OpenAI Codex usage (a trial), an account like a Claude config dir.
//! * [`probe`]: usage from one message's rate-limit headers, and when that is allowed.
//! * [`events`]: the hook events log (fast clock) and the activity tracker.
//! * [`attention`]: the attention hook's alert / clear files (written by
//!   `clawdmeter hook`; the installer lives in the app crate).
//! * [`cadence`]: when to poll, when to heartbeat.
//! * [`backoff`]: how long an account waits after a failed poll.
//! * [`selector`]: which account to show.
//! * [`payload`]: the JSON the firmware parses; [`buttons`]: what its buttons do.
//! * [`themes`]: the device's colour presets.
//! * [`rate`]: the slow-clock mood.
//! * [`town`]: how far the town of Voxel World has grown; [`history`]: when
//!   Claude Code was prompted, for the days before the app counted.
//! * [`engine`]: all of the above as one I/O-free state machine.
//! * [`autostart`], [`launch`], [`platform`]: start-at-login, the path to
//!   launch the app by, and host queries.
//! * [`keep_awake`]: when the app keeps the computer awake with the lid
//!   closed, and what it puts back.

#![warn(missing_docs)]

pub mod attention;
pub mod autostart;
pub mod backoff;
pub mod buttons;
pub mod cadence;
pub mod codex;
pub mod config;
pub mod engine;
pub mod events;
pub mod history;
pub mod keep_awake;
pub mod launch;
pub mod oauth;
pub mod paths;
pub mod payload;
pub mod platform;
pub mod probe;
pub mod rate;
pub mod selector;
pub mod themes;
pub mod town;
pub mod usage;

pub use config::{ConfigFile, Settings};
pub use engine::{AccountError, Engine, EngineStatus, HostClock, PollPlan, Write, WriteKind};
pub use paths::Paths;
pub use payload::Payload;
pub use usage::{UsageError, UsageReading, Window};

/// The device's advertised name.
pub const DEVICE_NAME: &str = "Clawdmeter";

/// Unix seconds now.
pub fn unix_now() -> i64 {
    std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_secs() as i64).unwrap_or(0)
}
