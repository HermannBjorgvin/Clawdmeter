//! Firmware delivery: the release manifest, download + sha256, board
//! detection over USB, and writing sparse segments with espflash.
//! Nobody needs PlatformIO or Python installed.
//!
//! Typical flow (blocking; run it off the UI thread):
//!
//! ```no_run
//! use clawdmeter_flash::{device, release, delivery::{Firmware, Via}};
//! let rel = release::release_for_app("HermannBjorgvin/Clawdmeter", release::installer_version())?;
//! let port = &device::list_ports()[0].path;
//! let env = match device::identify(port, &rel.manifest)? {
//!     device::Identification::Firmware(info) => info.env,
//!     device::Identification::Unique(env) => env,
//!     device::Identification::Choose(envs) => envs[0].clone(), // ask the user
//!     device::Identification::Unsupported(_) => panic!("unsupported board"),
//! };
//! let board = rel.manifest.board(&env).unwrap();
//! let image = Firmware::download(&rel, board, std::path::Path::new("/tmp/cache"), Via::Usb, |_, _| {})?;
//! device::flash_and_confirm(port, &image, board, |_| {})?;
//! # Ok::<(), Box<dyn std::error::Error>>(())
//! ```

#![warn(missing_docs)]

pub mod delivery;
pub mod device;
pub mod diy;
pub mod manifest;
pub mod release;

pub use device::{FirmwareInfo, Identification};
pub use manifest::{BoardImage, Manifest};
pub use release::{Release, UpdateCheck};

/// Default release repository.
pub use clawdmeter_core::config::DEFAULT_RELEASE_REPO;
