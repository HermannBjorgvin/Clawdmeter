//! Talking to a board over USB: find ports, ask running firmware `info`,
//! probe the chip in ROM download mode, and write verified firmware segments.
//!
//! Automatic discovery uses Espressif's native USB-Serial-JTAG
//! (`303A:1001`), which tells us only "an ESP32 is here". Detection is three
//! probes, cheapest first: the firmware's `info` serial command, then chip +
//! flash size from the ROM, then the user picks among what's left.

use std::io::{Read, Write};
use std::ops::Range;
use std::time::{Duration, Instant};

use espflash::connection::{Connection, ResetAfterOperation, ResetBeforeOperation};
use espflash::flasher::{FlashSize, Flasher};
use espflash::image_format::Segment;
use espflash::target::{Chip, ProgressCallbacks};
use serde::Deserialize;
use serialport::{SerialPortType, UsbPortInfo};

use crate::delivery::Firmware;
use crate::manifest::{BoardImage, Manifest};

/// Espressif USB vendor id.
pub const ESPRESSIF_VID: u16 = 0x303A;
/// Native USB-Serial-JTAG product id.
pub const USB_JTAG_PID: u16 = 0x1001;
/// Device-side errors. `Display` is written for people: what happened and
/// what to do about it.
#[derive(Debug)]
pub enum DeviceError {
    /// The OS refused access to the port.
    PermissionDenied {
        /// The port.
        port: String,
    },
    /// Another program has the port open.
    Busy {
        /// The port.
        port: String,
    },
    /// The board went away (unplugged, or reset onto another port).
    Disconnected,
    /// The board didn't answer the ROM bootloader handshake.
    NoBootloader(String),
    /// The board's chip doesn't match the image.
    WrongChip {
        /// What the board has, e.g. `esp32c6`.
        found: String,
        /// What the image is built for.
        expected: String,
    },
    /// A wired board could not be configured or did not confirm its saved settings.
    Profile(String),
    /// Some other serial failure.
    Serial(String),
    /// espflash failed while writing.
    Flash(String),
    /// The port isn't a USB port we can describe to espflash.
    NotUsb(String),
    /// The image was written, but after the restart the board didn't come
    /// back answering `info` as the expected firmware.
    NotConfirmed {
        /// The env that was flashed.
        expected: String,
        /// What answered instead (`None`: nothing did).
        found: Option<FirmwareInfo>,
    },
}

impl std::fmt::Display for DeviceError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            DeviceError::PermissionDenied { port } if cfg!(target_os = "linux") => write!(
                f,
                "No permission to open {port}. Add yourself to the dialout group (uucp on Arch): \
                 sudo usermod -aG dialout $USER, then log out and back in."
            ),
            DeviceError::PermissionDenied { port } => write!(f, "Permission denied for {port}."),
            DeviceError::Busy { port } => {
                write!(f, "{port} is in use. Close the serial monitor or other app using it, then retry.")
            }
            DeviceError::Disconnected => write!(f, "The board disconnected. Reconnect USB and retry."),
            DeviceError::NoBootloader(_) => {
                write!(f, "The board didn't respond. Unplug it, hold BOOT while you plug it back in, then try again.")
            }
            DeviceError::WrongChip { found, expected } => write!(
                f,
                "This board has an {}, but that firmware is for an {}. Go back and pick your board again.",
                pretty_chip(found),
                pretty_chip(expected)
            ),
            DeviceError::Profile(e) => f.write_str(e),
            DeviceError::Serial(e) => write!(f, "Couldn't talk to the board ({e})."),
            DeviceError::Flash(e) => write!(f, "Flashing stopped ({e}). Unplug the board, plug it back in and retry."),
            DeviceError::NotUsb(p) => write!(f, "{p} isn't a USB serial port."),
            DeviceError::NotConfirmed { found: None, .. } => write!(
                f,
                "The firmware was written, but the board didn't answer. Unplugging it and plugging it back in should \
                 start it; if not, flash it again."
            ),
            DeviceError::NotConfirmed { expected, found: Some(info) } => write!(
                f,
                "The board restarted, but it reports {} firmware instead of {expected}. Flash it again.",
                info.env
            ),
        }
    }
}

/// `esp32s3` → `ESP32-S3`.
pub fn pretty_chip(id: &str) -> String {
    let up = id.to_ascii_uppercase();
    match up.strip_prefix("ESP32") {
        Some(rest) if !rest.is_empty() && !rest.starts_with('-') => format!("ESP32-{rest}"),
        _ => up,
    }
}

impl DeviceError {
    /// Classify a failure to open `port`.
    pub fn from_open(port: &str, e: serialport::Error) -> Self {
        use serialport::ErrorKind as K;
        match e.kind() {
            K::Io(std::io::ErrorKind::PermissionDenied) => DeviceError::PermissionDenied { port: port.to_owned() },
            K::Io(std::io::ErrorKind::NotFound) => DeviceError::Disconnected,
            // EBUSY / TIOCEXCL on POSIX, ACCESS_DENIED on Windows (another
            // handle holds it), or a vanished device.
            K::NoDevice if list_ports().iter().any(|p| p.path == port) => DeviceError::Busy { port: port.to_owned() },
            K::NoDevice => DeviceError::Disconnected,
            _ => DeviceError::Serial(e.to_string()),
        }
    }

    fn from_io(e: std::io::Error) -> Self {
        match e.kind() {
            std::io::ErrorKind::BrokenPipe | std::io::ErrorKind::NotFound | std::io::ErrorKind::NotConnected => {
                DeviceError::Disconnected
            }
            _ => DeviceError::Serial(e.to_string()),
        }
    }
}

impl std::error::Error for DeviceError {}

/// An ESP32 USB port.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct EspPort {
    /// OS path (`/dev/ttyACM0`, `COM5`, `/dev/cu.usbmodem101`).
    pub path: String,
    /// USB details.
    pub vid: u16,
    /// Product id.
    pub pid: u16,
    /// USB serial number (the chip MAC on USB-Serial-JTAG).
    pub serial_number: Option<String>,
}

/// Espressif USB ports currently attached.
pub fn list_ports() -> Vec<EspPort> {
    ports(false)
}

/// USB serial bridges are not unique to ESP32 boards. Only present these
/// ports in the explicit custom-board chooser. Never auto-probe them.
pub fn diy_ports() -> Vec<EspPort> {
    ports(true)
}

fn bridge(vid: u16, pid: u16) -> bool {
    matches!(
        (vid, pid),
        (0x1a86, 0x7523 | 0x5523 | 0x55d4) | (0x10c4, 0xea60 | 0xea70) | (0x0403, 0x6001 | 0x6010 | 0x6015)
    )
}

fn ports(include_bridges: bool) -> Vec<EspPort> {
    let ports = serialport::available_ports().unwrap_or_default();
    let mut out: Vec<EspPort> = ports
        .into_iter()
        .filter_map(|p| match p.port_type {
            SerialPortType::UsbPort(u) if u.vid == ESPRESSIF_VID || (include_bridges && bridge(u.vid, u.pid)) => {
                Some(EspPort { path: p.port_name, vid: u.vid, pid: u.pid, serial_number: u.serial_number })
            }
            _ => None,
        })
        // macOS lists each device as /dev/tty.* and /dev/cu.*; use cu.
        .filter(|p| !p.path.starts_with("/dev/tty.usb"))
        .collect();
    out.sort_by(|a, b| a.path.cmp(&b.path));
    out
}

/// What running Clawdmeter firmware says about itself (`info` command).
#[derive(Debug, Clone, PartialEq, Eq, Deserialize)]
pub struct FirmwareInfo {
    /// Stable board preset ID reported as `env`.
    pub env: String,
    /// Firmware version.
    pub ver: String,
    /// Panel / board revision (may be empty).
    #[serde(default, deserialize_with = "string_or_number")]
    pub rev: String,
    /// Link mode, e.g. `ble`.
    #[serde(default)]
    pub link: String,
}

fn string_or_number<'de, D: serde::Deserializer<'de>>(d: D) -> Result<String, D::Error> {
    let v = serde_json::Value::deserialize(d)?;
    Ok(match v {
        serde_json::Value::String(s) => s,
        serde_json::Value::Null => String::new(),
        other => other.to_string(),
    })
}

/// Find the `info` reply among serial output lines (boot logs, `{"ready":true}`
/// and other chatter are skipped).
pub fn parse_info_output(text: &str) -> Option<FirmwareInfo> {
    text.lines()
        .filter_map(|l| {
            let l = l.trim();
            let start = l.find('{')?;
            serde_json::from_str::<FirmwareInfo>(&l[start..]).ok()
        })
        .find(|i| !i.env.is_empty())
        .map(|mut i| {
            i.env = crate::manifest::current_env(&i.env).to_owned();
            i
        })
}

/// Probe 1: send `info\n` to running firmware and wait for the JSON reply.
/// Opening the port doesn't reset the S3/C6 USB-Serial-JTAG (DTR/RTS are
/// left as the OS sets them, like the serial scripts in the
/// `flashing-and-probing-boards` skill).
pub fn probe_info(port: &str, timeout: Duration) -> Result<Option<FirmwareInfo>, DeviceError> {
    // On a USB-UART bridge DTR can reset the ESP32 on open. Query again on
    // this same handle while it boots. Native USB keeps its single probe.
    let retry = usb_info(port).is_ok_and(|u| bridge(u.vid, u.pid));
    let timeout = if retry { timeout.max(Duration::from_secs(4)) } else { timeout };
    let mut sp = serialport::new(port, 115_200)
        .timeout(Duration::from_millis(100))
        .open()
        .map_err(|e| DeviceError::from_open(port, e))?;
    let _ = sp.clear(serialport::ClearBuffer::Input);
    let start = Instant::now();
    let mut probe_at = Some(start);
    let mut acc = String::new();
    let mut buf = [0u8; 512];
    while start.elapsed() < timeout {
        if probe_at.is_some_and(|at| Instant::now() >= at) {
            sp.write_all(b"\ninfo\n").map_err(DeviceError::from_io)?;
            let _ = sp.flush();
            probe_at = retry.then(|| Instant::now() + Duration::from_millis(600));
        }
        match sp.read(&mut buf) {
            Ok(n) if n > 0 => {
                acc.push_str(&String::from_utf8_lossy(&buf[..n]));
                if let Some(info) = parse_info_output(&acc) {
                    return Ok(Some(info));
                }
            }
            Ok(_) => {}
            Err(e) if e.kind() == std::io::ErrorKind::TimedOut => {}
            Err(e) => return Err(DeviceError::from_io(e)),
        }
    }
    Ok(None)
}

/// Send one firmware serial command (`unpair`, …) and return
/// the first JSON reply line that has `key`. Like [`probe_info`], opening the
/// port doesn't reset the board.
pub fn query_json(
    port: &str,
    command: &str,
    key: &str,
    timeout: Duration,
) -> Result<Option<serde_json::Value>, DeviceError> {
    let mut sp = serialport::new(port, 115_200)
        .timeout(Duration::from_millis(100))
        .open()
        .map_err(|e| DeviceError::from_open(port, e))?;
    let _ = sp.clear(serialport::ClearBuffer::Input);
    sp.write_all(format!("\n{command}\n").as_bytes()).map_err(DeviceError::from_io)?;
    let _ = sp.flush();
    let start = Instant::now();
    let mut acc = String::new();
    let mut buf = [0u8; 512];
    while start.elapsed() < timeout {
        match sp.read(&mut buf) {
            Ok(n) if n > 0 => {
                acc.push_str(&String::from_utf8_lossy(&buf[..n]));
                if let Some(v) = find_json_with(&acc, key) {
                    return Ok(Some(v));
                }
            }
            Ok(_) => {}
            Err(e) if e.kind() == std::io::ErrorKind::TimedOut => {}
            Err(e) => return Err(DeviceError::from_io(e)),
        }
    }
    Ok(None)
}

/// The first complete line of `text` that parses as a JSON object with `key`.
pub fn find_json_with(text: &str, key: &str) -> Option<serde_json::Value> {
    text.split_inclusive('\n').filter(|l| l.ends_with('\n')).find_map(|l| {
        let l = l.trim();
        let v: serde_json::Value = serde_json::from_str(&l[l.find('{')?..]).ok()?;
        v.get(key).is_some().then_some(v)
    })
}

/// Probe 2 result: what the ROM reports.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ChipInfo {
    /// Normalized chip id, e.g. `esp32s3`.
    pub chip: String,
    /// Flash size in MB.
    pub flash_mb: Option<u32>,
    /// Factory MAC.
    pub mac: Option<String>,
    /// Embedded PSRAM etc., as espflash words them.
    pub features: Vec<String>,
}

fn chip_id(c: Chip) -> String {
    crate::manifest::normalize_chip(&c.to_string())
}

fn flash_size_mb(f: FlashSize) -> Option<u32> {
    Some(match f {
        FlashSize::_1Mb => 1,
        FlashSize::_2Mb => 2,
        FlashSize::_4Mb => 4,
        FlashSize::_8Mb => 8,
        FlashSize::_16Mb => 16,
        FlashSize::_32Mb => 32,
        FlashSize::_64Mb => 64,
        FlashSize::_128Mb => 128,
        FlashSize::_256Mb => 256,
        _ => return None,
    })
}

fn usb_info(port: &str) -> Result<UsbPortInfo, DeviceError> {
    serialport::available_ports()
        .map_err(|e| DeviceError::Serial(e.to_string()))?
        .into_iter()
        .find(|p| p.port_name == port)
        .and_then(|p| match p.port_type {
            SerialPortType::UsbPort(u) => Some(u),
            _ => None,
        })
        .ok_or_else(|| DeviceError::NotUsb(port.to_owned()))
}

fn connect(port: &str, after: ResetAfterOperation) -> Result<Flasher, DeviceError> {
    let info = usb_info(port)?;
    let serial = serialport::new(port, 115_200).open_native().map_err(|e| DeviceError::from_open(port, e))?;
    let conn = Connection::new(serial, info, after, ResetBeforeOperation::DefaultReset, 115_200);
    Flasher::connect(conn, true, true, false, None, None).map_err(|e| DeviceError::NoBootloader(e.to_string()))
}

/// Probe 2: enter the ROM bootloader, read chip and flash size, reset back
/// into the app.
pub fn probe_chip(port: &str) -> Result<ChipInfo, DeviceError> {
    let mut f = connect(port, ResetAfterOperation::HardReset)?;
    let di = f.device_info().map_err(|e| DeviceError::NoBootloader(e.to_string()))?;
    let out = ChipInfo {
        chip: chip_id(di.chip),
        flash_mb: flash_size_mb(di.flash_size),
        mac: di.mac_address,
        features: di.features,
    };
    let _ = f.connection().reset();
    Ok(out)
}

/// Outcome of board detection.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Identification {
    /// Probe 1 named the env (re-flash of a Clawdmeter).
    Firmware(FirmwareInfo),
    /// Probe 2 narrowed it to exactly one board.
    Unique(String),
    /// The user must pick among these envs (shown at true aspect ratio).
    Choose(Vec<String>),
    /// Nothing in the manifest fits this chip.
    Unsupported(ChipInfo),
}

/// Narrow the manifest with a chip probe (see [`Manifest::candidates`]: an
/// image fits when it needs no more flash than the board has). For a 32 MB
/// S3, prefer exact-size images when available and require confirmation even
/// for a single match: older manifests may not include every 32 MB board.
pub fn identify_from_chip(manifest: &Manifest, chip: &ChipInfo) -> Identification {
    let candidates = manifest.candidates(&chip.chip, chip.flash_mb);
    if crate::manifest::normalize_chip(&chip.chip) == "esp32s3" && chip.flash_mb == Some(32) {
        let exact: Vec<_> = candidates.iter().copied().filter(|b| b.flash_mb() == Some(32)).collect();
        if !exact.is_empty() {
            return Identification::Choose(exact.into_iter().map(|b| b.env.clone()).collect());
        }
    }
    let c: Vec<String> = candidates.into_iter().map(|b| b.env.clone()).collect();
    match c.len() {
        0 => Identification::Unsupported(chip.clone()),
        1 => Identification::Unique(c.into_iter().next().expect("one")),
        _ => Identification::Choose(c),
    }
}

/// Run probes 1 and 2 on `port`.
pub fn identify(port: &str, manifest: &Manifest) -> Result<Identification, DeviceError> {
    if let Ok(Some(info)) = probe_info(port, Duration::from_millis(1500)) {
        if manifest.board(&info.env).is_some() {
            return Ok(Identification::Firmware(info));
        }
    }
    let chip = probe_chip(port)?;
    Ok(identify_from_chip(manifest, &chip))
}

/// Flash progress.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum FlashProgress {
    /// Started writing `total` bytes.
    Start {
        /// Bytes to write.
        total: usize,
    },
    /// `done` bytes written so far.
    Write {
        /// Bytes written.
        done: usize,
    },
    /// Checking the written data.
    Verify,
    /// Finished.
    Done,
}

/// Reports espflash's per-segment progress as bytes of the whole image, so a
/// write split around NVS still reads as a single 0..total run.
struct Progress<'a, F: FnMut(FlashProgress)> {
    report: &'a mut F,
    /// `(flash address, image bytes before it, length)` per segment.
    segments: Vec<(u32, usize, usize)>,
    /// The segment being written, as `(bytes before it, length)`.
    current: (usize, usize),
    /// espflash's unit count for the current segment, from `init`.
    units: usize,
}

impl<F: FnMut(FlashProgress)> ProgressCallbacks for Progress<'_, F> {
    fn init(&mut self, addr: u32, total: usize) {
        self.units = total.max(1);
        if let Some(&(_, base, len)) = self.segments.iter().find(|s| s.0 == addr) {
            self.current = (base, len);
        }
    }
    fn update(&mut self, current: usize) {
        let (base, len) = self.current;
        let done = base + current.min(self.units) * len / self.units;
        (self.report)(FlashProgress::Write { done });
    }
    fn verifying(&mut self) {
        (self.report)(FlashProgress::Verify);
    }
    fn finish(&mut self, _skipped: bool) {}
}

/// Partition table offset in every supported layout.
const PARTITION_TABLE: usize = 0x8000;

/// Ranges of a merged image that must not be written: NVS (`data/nvs`) and
/// NVS keys (`data/nvs_keys`). They hold the BLE bonds and the device's
/// settings; a merged image only covers them with 0xFF padding, and writing
/// that would unpair the board from every host.
pub fn preserved_ranges(image: &[u8]) -> Vec<Range<usize>> {
    let table = image.get(PARTITION_TABLE..PARTITION_TABLE + 0xC00).unwrap_or(&[]);
    let mut out = Vec::new();
    for e in table.as_chunks::<32>().0 {
        if e[..2] != [0xAA, 0x50] {
            break;
        }
        let (kind, subtype) = (e[2], e[3]);
        let off = u32::from_le_bytes([e[4], e[5], e[6], e[7]]) as usize;
        let size = u32::from_le_bytes([e[8], e[9], e[10], e[11]]) as usize;
        if kind == 0x01 && (subtype == 0x02 || subtype == 0x04) {
            out.push(off..off.saturating_add(size));
        }
    }
    out.sort_by_key(|r| r.start);
    out
}

/// First byte of an ESP application image (`esp_image_header_t.magic`).
const APP_IMAGE_MAGIC: u8 = 0xE9;

/// The application image inside a merged image: everything from the first
/// app partition in its partition table on, which is what an update over
/// Bluetooth writes into the board's spare app slot. `None` for an image
/// with no partition table, no app partition, or no app image there.
pub fn app_image(image: &[u8]) -> Option<&[u8]> {
    let table = image.get(PARTITION_TABLE..PARTITION_TABLE + 0xC00)?;
    let off = table
        .as_chunks::<32>()
        .0
        .iter()
        .take_while(|e| e[..2] == [0xAA, 0x50])
        .find_map(|e| (e[2] == 0x00).then(|| u32::from_le_bytes([e[4], e[5], e[6], e[7]]) as usize))?;
    let app = image.get(off..)?;
    (app.first() == Some(&APP_IMAGE_MAGIC)).then_some(app)
}

/// The parts of `0..len` outside `preserved` (sorted), as write segments.
pub fn write_segments(len: usize, preserved: &[Range<usize>]) -> Vec<Range<usize>> {
    let mut out = Vec::new();
    let mut at = 0;
    for r in preserved {
        if r.start >= len {
            break;
        }
        if r.start > at {
            out.push(at..r.start);
        }
        at = at.max(r.end);
    }
    if at < len {
        out.push(at..len);
    }
    out
}

/// How long the new firmware gets to boot and answer `info` after the reset.
pub const BOOT_CONFIRM_TIMEOUT: Duration = Duration::from_secs(20);

/// Write verified USB segments without touching NVS or the spare OTA slot,
/// restart once and confirm the board identifier over serial.
pub fn flash_and_confirm(
    port: &str,
    image: &Firmware,
    board: &BoardImage,
    progress: impl FnMut(FlashProgress),
) -> Result<FirmwareInfo, DeviceError> {
    if crate::diy::is_custom(&board.env) {
        return Err(DeviceError::Profile("Choose your display and wiring in custom setup first.".into()));
    }
    write_and_confirm(port, image, board, None, None, progress)
}

/// Flash a board selected through the adapter chooser. The ROM MAC binds
/// this write to the chosen chip even if another adapter reuses its path.
/// Custom wiring is provisioned after restart and confirmed by readback.
pub fn flash_selected(
    port: &str,
    image: &Firmware,
    board: &BoardImage,
    expected_mac: &str,
    profile: Option<crate::diy::Profile>,
    progress: impl FnMut(FlashProgress),
) -> Result<FirmwareInfo, DeviceError> {
    if let Some(p) = profile {
        if board.env != p.controller.env() || board.chip_id() != p.controller.chip() || board.flash_mb() != Some(4) {
            return Err(DeviceError::Profile("Select the custom firmware for the connected controller.".into()));
        }
        p.validate().map_err(DeviceError::Profile)?;
    } else if crate::diy::is_custom(&board.env) {
        return Err(DeviceError::Profile("Choose your display and wiring in custom setup first.".into()));
    }
    write_and_confirm(port, image, board, Some(expected_mac), profile, progress)
}

fn check_identity(expected: &str, actual: Option<&str>) -> Result<(), DeviceError> {
    if expected.is_empty() || actual != Some(expected) {
        return Err(DeviceError::Profile("The board on this USB port changed. Select the board again.".into()));
    }
    Ok(())
}

fn write_and_confirm(
    port: &str,
    image: &Firmware,
    board: &BoardImage,
    expected_mac: Option<&str>,
    profile: Option<crate::diy::Profile>,
    mut progress: impl FnMut(FlashProgress),
) -> Result<FirmwareInfo, DeviceError> {
    let parts = image
        .segments(board)
        .ok_or_else(|| DeviceError::Profile("Firmware does not match the selected board.".into()))?;
    let usb = usb_info(port)?;
    let native = profile.is_some_and(|p| p.controller != crate::diy::Controller::Esp32);
    if native
        && ((usb.vid, usb.pid) != (ESPRESSIF_VID, USB_JTAG_PID)
            || usb.serial_number.as_deref().is_none_or(str::is_empty))
    {
        return Err(DeviceError::Profile(
            "Use the controller’s native USB port so Flash can recognize it after restart.".into(),
        ));
    }
    // NoResetNoStub: espflash's own end-of-write reset is skipped, so the
    // chip is reset exactly once, by `restart_into_app`.
    let mut f = connect(port, ResetAfterOperation::NoResetNoStub)?;
    let chip = f.chip();
    let got = chip_id(chip);
    if got != board.chip_id() {
        let _ = f.connection().reset();
        return Err(DeviceError::WrongChip { found: got, expected: board.chip_id() });
    }
    let di = f.device_info().map_err(|e| DeviceError::NoBootloader(e.to_string()))?;
    if flash_size_mb(di.flash_size).zip(board.flash_mb()).is_none_or(|(have, need)| have < need) {
        let _ = f.connection().reset();
        return Err(DeviceError::Profile(format!("This firmware requires {} of flash.", board.flash_size)));
    }
    if let Some(mac) = expected_mac {
        if let Err(err) = check_identity(mac, di.mac_address.as_deref()) {
            let _ = f.connection().reset();
            return Err(err);
        }
    }
    // One write session for every segment: the chip is reset when it ends,
    // so a second session would find no bootloader.
    let mut total = 0;
    let mut table = Vec::new();
    let mut segments = Vec::new();
    for (addr, bytes) in parts {
        table.push((addr, total, bytes.len()));
        total += bytes.len();
        let mut data = bytes.to_vec();
        data.resize(data.len().next_multiple_of(4), 0xFF);
        segments.push(Segment { addr, data: data.into() });
    }
    progress(FlashProgress::Start { total });
    let mut cb = Progress { report: &mut progress, segments: table, current: (0, 0), units: 1 };
    f.write_bins_to_flash(&segments, &mut cb).map_err(|e| DeviceError::Flash(e.to_string()))?;
    progress(FlashProgress::Done);
    restart_into_app(f.connection(), chip)?;
    // Close the port so the restarted board's USB device is free to
    // re-enumerate (and nothing holds the old node open).
    drop(f);
    if native {
        return confirm_native(&usb, &board.env, profile);
    }
    if profile.is_some() || bridge(usb.vid, usb.pid) {
        // A WROOM uses a USB-UART bridge. It stays on this path across a chip reset.
        // Keep the port open while querying and configuring to avoid DTR resets.
        std::thread::sleep(Duration::from_millis(500));
        let current = usb_info(port)?;
        if (current.vid, current.pid, current.serial_number) != (usb.vid, usb.pid, usb.serial_number) {
            return Err(DeviceError::Disconnected);
        }
        let mut sp = serialport::new(port, 115_200)
            .timeout(Duration::from_millis(150))
            .open()
            .map_err(|e| DeviceError::from_open(port, e))?;
        let _ = sp.clear(serialport::ClearBuffer::Input);
        return confirm_serial(&mut sp, &board.env, profile, BOOT_CONFIRM_TIMEOUT);
    }
    let info = wait_for_firmware(port, usb.serial_number.as_deref(), BOOT_CONFIRM_TIMEOUT);
    match info {
        Some(i) if i.env == board.env => Ok(i),
        found => Err(DeviceError::NotConfirmed { expected: board.env.clone(), found }),
    }
}

/// `RTC_CNTL_OPTION1_REG` on the ESP32-S3 and its `FORCE_DOWNLOAD_BOOT` bit.
const S3_RTC_CNTL_OPTION1: u32 = 0x6000_812C;
const S3_FORCE_DOWNLOAD_BOOT: u32 = 0x1;

/// Leave the flasher stub and boot the new app, with a single reset.
///
/// On the C6 that is the USB-Serial-JTAG hard reset: an RTS pulse with DTR
/// low, which the chip's USB-Serial-JTAG controller turns into a core reset
/// (reset reason `USB_UART_CHIP_RESET`), esptool's default
/// `--after hard-reset`. It reinitializes the whole digital system, the
/// Bluetooth controller and modem included; the app redoes PHY/RF
/// calibration on boot. A USB-UART bridge pulses EN instead.
///
/// A core reset doesn't read the strapping pins again, so a board plugged in
/// with BOOT held would restart into download mode. The S3 on this port gets
/// the RTC watchdog's system reset instead (`--after watchdog-reset`), which
/// does read them. `can_rtc_wdt_reset` asks `GPIO_STRAP` whether GPIO0 was
/// low, but entering download mode over USB clears that bit too, so in
/// practice every S3 install over native USB restarts this way.
///
/// Not on the C6: esptool turned the watchdog reset off there because it can
/// make the USB-Serial-JTAG port disappear. After BOOT was held, a C6 needs
/// unplugging.
///
/// Exactly once matters: `Flasher::write_bins_to_flash` with the default
/// `ResetAfterOperation::HardReset` already pulses RTS when the write ends;
/// a second `reset_after` right after it lands a reset ~200 ms into the new
/// firmware's first boot.
///
/// On the S3, `FORCE_DOWNLOAD_BOOT` is cleared first, as esptool's
/// `ESP32S3ROM.hard_reset` does, so the reset can't fall back into the ROM
/// downloader (espressif/arduino-esp32#6762).
fn restart_into_app(conn: &mut Connection, chip: Chip) -> Result<(), DeviceError> {
    if chip == Chip::Esp32s3 {
        if let Err(e) = conn.write_reg(S3_RTC_CNTL_OPTION1, 0, Some(S3_FORCE_DOWNLOAD_BOOT)) {
            log::debug!("could not clear FORCE_DOWNLOAD_BOOT: {e}");
        }
        if conn.usb_pid() == USB_JTAG_PID && chip.can_rtc_wdt_reset(conn).unwrap_or(false) {
            // No USB reset after an error here: the watchdog may be running,
            // and a second reset would land in the first boot. Waiting for
            // the firmware tells whether it restarted.
            if let Err(e) = chip.rtc_wdt_reset(conn) {
                log::debug!("watchdog reset: {e}");
            }
            return Ok(());
        }
    }
    conn.reset().map_err(|e| DeviceError::Flash(e.to_string()))
}

// Native USB may disappear twice, once after flashing and once after the
// wiring is saved. Only follow the same chip, even if its port path changes.
fn native_port(ports: &[EspPort], serial: &str) -> Option<String> {
    ports
        .iter()
        .find(|p| {
            (p.vid, p.pid) == (ESPRESSIF_VID, USB_JTAG_PID)
                && !serial.is_empty()
                && p.serial_number.as_deref() == Some(serial)
        })
        .map(|p| p.path.clone())
}

fn confirm_native(
    usb: &UsbPortInfo,
    expected: &str,
    profile: Option<crate::diy::Profile>,
) -> Result<FirmwareInfo, DeviceError> {
    let serial = usb.serial_number.as_deref().ok_or(DeviceError::Disconnected)?;
    let end = Instant::now() + BOOT_CONFIRM_TIMEOUT;
    while Instant::now() < end {
        std::thread::sleep(Duration::from_millis(300));
        let Some(path) = native_port(&list_ports(), serial) else { continue };
        let Ok(mut port) = serialport::new(&path, 115_200).timeout(Duration::from_millis(150)).open() else { continue };
        let _ = port.clear(serialport::ClearBuffer::Input);
        match confirm_serial(&mut port, expected, profile, end.saturating_duration_since(Instant::now())) {
            Err(DeviceError::Disconnected | DeviceError::Serial(_)) => continue,
            result => return result,
        }
    }
    Err(DeviceError::NotConfirmed { expected: expected.into(), found: None })
}

fn confirm_serial(
    port: &mut (impl Read + Write),
    expected: &str,
    profile: Option<crate::diy::Profile>,
    timeout: Duration,
) -> Result<FirmwareInfo, DeviceError> {
    let end = Instant::now() + timeout;
    let mut next_probe = Instant::now();
    let mut sent = false;
    let mut buf = [0; 512];
    let mut line = Vec::new();
    while Instant::now() < end {
        if Instant::now() >= next_probe {
            port.write_all(b"\ninfo\n").map_err(DeviceError::from_io)?;
            next_probe = Instant::now() + Duration::from_millis(600);
        }
        let n = match port.read(&mut buf) {
            Ok(0) => return Err(DeviceError::Disconnected),
            Ok(n) => n,
            Err(e) if e.kind() == std::io::ErrorKind::TimedOut => continue,
            Err(e) => return Err(DeviceError::from_io(e)),
        };
        for &ch in &buf[..n] {
            if ch != b'\n' {
                if line.len() < 512 {
                    line.push(ch);
                }
                continue;
            }
            line.push(ch);
            let text = String::from_utf8_lossy(&line);
            if let Some(info) = parse_info_output(&text) {
                if info.env != expected {
                    return Err(DeviceError::NotConfirmed { expected: expected.into(), found: Some(info) });
                }
                let Some(profile) = profile else { return Ok(info) };
                if crate::diy::Profile::from_info(&info) == Some(profile) {
                    return Ok(info);
                }
                if !sent {
                    writeln!(port, "profile {}", profile.encode()).map_err(DeviceError::from_io)?;
                    sent = true;
                }
            } else if sent && find_json_with(&text, "profile").is_some_and(|v| v["profile"] == false) {
                return Err(DeviceError::Profile(
                    "The board couldn't save its wiring. Check the pins and try again.".into(),
                ));
            }
            line.clear();
        }
    }
    if profile.is_none() {
        return Err(DeviceError::NotConfirmed { expected: expected.into(), found: None });
    }
    Err(DeviceError::Profile(
        "The board didn't confirm its display setup. Reconnect USB and retry custom setup.".into(),
    ))
}

/// Where the board is now: the port with its USB serial number (the chip
/// MAC on USB-Serial-JTAG) if it re-enumerated elsewhere, else the old path
/// if it's back.
pub fn locate_port(ports: &[EspPort], path: &str, serial_number: Option<&str>) -> Option<String> {
    serial_number
        .and_then(|sn| ports.iter().find(|p| p.serial_number.as_deref() == Some(sn)))
        .or_else(|| ports.iter().find(|p| p.path == path))
        .map(|p| p.path.clone())
}

/// Wait for a board that was just reset to show up again and answer `info`.
/// `None` if it doesn't within `timeout`.
pub fn wait_for_firmware(path: &str, serial_number: Option<&str>, timeout: Duration) -> Option<FirmwareInfo> {
    let deadline = Instant::now() + timeout;
    // Give the reset and the USB re-enumeration a head start.
    std::thread::sleep(Duration::from_millis(500));
    while Instant::now() < deadline {
        match locate_port(&list_ports(), path, serial_number) {
            Some(p) => match probe_info(&p, Duration::from_millis(1500)) {
                Ok(Some(info)) => return Some(info),
                Ok(None) => log::debug!("waiting for {p}: no `info` answer yet"),
                // Still enumerating, or briefly held by ModemManager & co.
                Err(e) => log::debug!("waiting for {p}: {e}"),
            },
            None => log::debug!("waiting for {path}: not enumerated yet"),
        }
        std::thread::sleep(Duration::from_millis(400));
    }
    None
}

#[cfg(test)]
mod tests {
    use super::*;

    fn entry(kind: u8, subtype: u8, off: u32, size: u32) -> Vec<u8> {
        let mut e = vec![0xAA, 0x50, kind, subtype];
        e.extend(off.to_le_bytes());
        e.extend(size.to_le_bytes());
        e.resize(32, 0);
        e
    }

    #[test]
    #[allow(clippy::single_range_in_vec_init)]
    fn nvs_is_left_out_of_the_write() {
        // Default 8 MB layout: nvs 0x9000+0x5000, otadata, app0.
        let mut image = vec![0xFF; 0x20000];
        let table =
            [entry(1, 2, 0x9000, 0x5000), entry(1, 0, 0xE000, 0x2000), entry(0, 0x10, 0x10000, 0x330000)].concat();
        image[PARTITION_TABLE..PARTITION_TABLE + table.len()].copy_from_slice(&table);
        let keep = preserved_ranges(&image);
        assert_eq!(keep, vec![0x9000..0xE000]);
        assert_eq!(write_segments(image.len(), &keep), vec![0..0x9000, 0xE000..0x20000]);
    }

    #[test]
    fn the_app_image_starts_at_the_first_app_partition() {
        let mut image = vec![0xFF; 0x10000];
        let table =
            [entry(1, 2, 0x9000, 0x5000), entry(1, 0, 0xE000, 0x2000), entry(0, 0x10, 0x10000, 0x330000)].concat();
        image[PARTITION_TABLE..PARTITION_TABLE + table.len()].copy_from_slice(&table);
        assert_eq!(app_image(&image), None, "nothing past the table yet");
        image.extend([APP_IMAGE_MAGIC, 7, 2, 0x20]);
        assert_eq!(app_image(&image), Some(&[APP_IMAGE_MAGIC, 7, 2, 0x20][..]));
        image[0x10000] = 0xFF;
        assert_eq!(app_image(&image), None, "not an app image there");
        assert_eq!(app_image(&[0xFF; 0x9000]), None, "no partition table");
        assert_eq!(app_image(&[]), None);
    }

    #[test]
    fn an_image_without_a_partition_table_is_written_whole() {
        let image = vec![0xFF; 0x10000];
        assert!(preserved_ranges(&image).is_empty());
        assert_eq!(write_segments(image.len(), &[]), vec![0..0x10000]);
    }

    #[test]
    #[allow(clippy::single_range_in_vec_init)]
    fn a_short_image_stops_before_nvs() {
        assert_eq!(write_segments(0x9000, &[0x9000..0xE000]), vec![0..0x9000]);
        assert_eq!(write_segments(0xA000, &[0x9000..0xE000]), vec![0..0x9000]);
    }

    #[test]
    fn finds_the_reply_among_chatter() {
        let out = "boot...\n{\"ready\":true}\nunpair\nBLE: bonds cleared\n{\"unpair\":true}\n";
        let v = find_json_with(out, "unpair").unwrap();
        assert_eq!(v["unpair"], true);
        assert!(find_json_with("{\"unpair\":tr", "unpair").is_none(), "partial line ignored");
    }

    #[test]
    fn a_retired_landscape_env_reads_as_its_board() {
        let i = parse_info_output(r#"{"env":"esp32_2432s024c_landscape","ver":"1.9.0"}"#).unwrap();
        assert_eq!(i.env, "esp32_2432s024c");
    }

    #[test]
    fn info_parsing() {
        let out = "ESP-ROM:esp32s3\n{\"ready\":true}\nBLE: init complete\n{\"env\":\"waveshare_amoled_18\",\"ver\":\"1.9.0\",\"rev\":\"co5300\",\"link\":\"ble\"}\r\n";
        let i = parse_info_output(out).unwrap();
        assert_eq!(
            i,
            FirmwareInfo {
                env: "waveshare_amoled_18".into(),
                ver: "1.9.0".into(),
                rev: "co5300".into(),
                link: "ble".into()
            }
        );
        assert!(parse_info_output("{\"ready\":true}\n").is_none());
        assert!(parse_info_output("garbage {\"env\":").is_none());
        assert_eq!(parse_info_output("x {\"env\":\"a\",\"ver\":\"1\",\"rev\":2}").unwrap().rev, "2");
    }

    #[test]
    fn port_found_again_after_reset() {
        let port = |path: &str, sn: &str| EspPort {
            path: path.into(),
            vid: ESPRESSIF_VID,
            pid: USB_JTAG_PID,
            serial_number: Some(sn.into()),
        };
        let ports = [port("/dev/ttyACM0", "AA:AA"), port("/dev/ttyACM1", "BB:BB")];
        assert_eq!(locate_port(&ports, "/dev/ttyACM0", Some("BB:BB")).as_deref(), Some("/dev/ttyACM1"));
        assert_eq!(locate_port(&ports, "/dev/ttyACM0", None).as_deref(), Some("/dev/ttyACM0"));
        assert_eq!(locate_port(&ports, "/dev/ttyACM0", Some("CC:CC")).as_deref(), Some("/dev/ttyACM0"));
        assert_eq!(locate_port(&ports[1..], "/dev/ttyACM0", Some("CC:CC")), None);
        assert_eq!(locate_port(&[], "/dev/ttyACM0", Some("AA:AA")), None);
    }

    #[test]
    fn unconfirmed_flash_copy() {
        let e = DeviceError::NotConfirmed { expected: "waveshare_amoled_216".into(), found: None };
        assert!(e.to_string().starts_with("The firmware was written, but the board didn't answer"));
        assert!(e.to_string().contains("plugging it back in should start it"));
        let info = FirmwareInfo {
            env: "waveshare_amoled_18".into(),
            ver: "1.0".into(),
            rev: String::new(),
            link: String::new(),
        };
        let e = DeviceError::NotConfirmed { expected: "waveshare_amoled_216".into(), found: Some(info) };
        assert!(e.to_string().contains("waveshare_amoled_18 firmware instead of waveshare_amoled_216"));
    }

    #[test]
    fn chip_names() {
        assert_eq!(chip_id(Chip::Esp32s3), "esp32s3");
        assert_eq!(chip_id(Chip::Esp32c6), "esp32c6");
        assert_eq!(flash_size_mb(FlashSize::_32Mb), Some(32));
        assert_eq!(flash_size_mb(FlashSize::_256Kb), None);
    }

    fn manifest() -> Manifest {
        let b = |env: &str, chip: &str, fs: &str| BoardImage {
            env: env.into(),
            chip: chip.into(),
            flash_size: fs.into(),
            display_name: env.into(),
            app: crate::manifest::Asset { file: format!("{env}.bin"), sha256: String::new(), offset: None, size: None },
            usb: None,
        };
        Manifest {
            schema: None,
            version: "1.9.0".into(),
            boards: vec![
                b("waveshare_amoled_216", "esp32s3", "16MB"),
                b("waveshare_amoled_18", "esp32s3", "16MB"),
                b("waveshare_amoled_206", "esp32s3", "32MB"),
                b("waveshare_amoled_216_c6", "esp32c6", "16MB"),
                b("waveshare_amoled_18_c6", "esp32c6", "16MB"),
            ],
        }
    }

    struct Transcript {
        input: std::io::Cursor<Vec<u8>>,
        output: Vec<u8>,
    }

    impl Read for Transcript {
        fn read(&mut self, buf: &mut [u8]) -> std::io::Result<usize> {
            // Fragment every line like a slow USB bridge.
            let n = buf.len().min(7);
            self.input.read(&mut buf[..n])
        }
    }

    impl Write for Transcript {
        fn write(&mut self, buf: &[u8]) -> std::io::Result<usize> {
            self.output.write(buf)
        }
        fn flush(&mut self) -> std::io::Result<()> {
            Ok(())
        }
    }

    fn exchange(input: &str) -> (Result<FirmwareInfo, DeviceError>, String) {
        let mut port = Transcript { input: std::io::Cursor::new(input.as_bytes().to_vec()), output: vec![] };
        let result = confirm_serial(
            &mut port,
            crate::diy::ENV,
            Some(crate::diy::Profile::test_wiring()),
            Duration::from_millis(100),
        );
        (result, String::from_utf8(port.output).unwrap())
    }

    const SETUP: &str = "{\"env\":\"diy_esp32\",\"ver\":\"dev\",\"rev\":\"\",\"link\":\"setup\"}\n";
    const WIRED: &str = "{\"env\":\"diy_esp32\",\"ver\":\"dev\",\"rev\":\"spi1-000612170f020420ab\"}\r\n";

    #[test]
    fn setup_requires_a_matching_readback_and_reinstall_leaves_settings_alone() {
        let (result, output) = exchange(&format!("boot\n{SETUP}{SETUP}{{\"profile\":true}}\nrestart\n{WIRED}"));
        assert_eq!(result.unwrap().rev, crate::diy::Profile::test_wiring().encode());
        assert_eq!(output, "\ninfo\nprofile spi1-000612170f020420ab\n");
        let (result, output) = exchange(WIRED);
        assert!(result.is_ok());
        assert_eq!(output, "\ninfo\n");
        // The acknowledgement alone is insufficient. Native USB can drop
        // here, in which case the caller must reconnect and read the profile.
        let (result, _) = exchange(&format!("{SETUP}{{\"profile\":true}}\n"));
        assert!(matches!(result, Err(DeviceError::Disconnected)));
    }

    #[test]
    fn a_stock_board_on_a_selected_usb_bridge_only_needs_identification() {
        let mut port = Transcript {
            input: std::io::Cursor::new(b"{\"env\":\"esp32_2432s028r\",\"ver\":\"dev\"}\n".to_vec()),
            output: vec![],
        };
        let result = confirm_serial(&mut port, "esp32_2432s028r", None, Duration::from_millis(100));
        assert_eq!(result.unwrap().env, "esp32_2432s028r");
        assert_eq!(port.output, b"\ninfo\n");
    }

    #[test]
    fn setup_reports_rejection_and_never_configures_another_target() {
        let (result, _) = exchange(&format!("{SETUP}{{\"profile\": false}}\n"));
        assert!(matches!(result, Err(DeviceError::Profile(s)) if s.contains("save")));
        let (result, output) = exchange("{\"env\":\"esp32_2432s028r\",\"ver\":\"dev\"}\n");
        assert!(matches!(result, Err(DeviceError::NotConfirmed { .. })));
        assert_eq!(output, "\ninfo\n");
    }

    #[test]
    fn native_setup_tracks_the_same_chip_across_port_changes() {
        let ports = ["other", "same"].map(|s| EspPort {
            path: format!("/dev/{s}"),
            serial_number: Some(s.into()),
            vid: ESPRESSIF_VID,
            pid: USB_JTAG_PID,
        });
        assert_eq!(native_port(&ports, "same").as_deref(), Some("/dev/same"));
        assert!(native_port(&ports[..1], "same").is_none());
        assert!(native_port(&ports, "").is_none());
    }

    /// Restart a `chip` on USB product `pid` whose `GPIO_STRAP` reads
    /// `strap`. Its loader answers over a pseudo-terminal. Returns the
    /// register writes, and whether the USB reset was used: a pseudo-terminal
    /// has no RTS line, so that one fails.
    #[cfg(unix)]
    fn restart(chip: Chip, pid: u16, strap: u32) -> (Vec<(u32, u32)>, bool) {
        use serialport::SerialPort as _;
        const GPIO_STRAP: u32 = 0x6000_4038;
        let (mut board, host) = serialport::TTYPort::pair().unwrap();
        board.set_timeout(Duration::from_secs(5)).unwrap();
        let loader = std::thread::spawn(move || {
            let (mut writes, mut packet) = (Vec::new(), Vec::new());
            let mut byte = [0];
            while board.read_exact(&mut byte).is_ok() {
                if byte[0] != 0xC0 {
                    packet.push(byte[0]);
                    continue;
                }
                // One SLIP frame. No register or value here needs an escape.
                let frame = std::mem::take(&mut packet);
                let word = |at: usize| u32::from_le_bytes(frame[at..at + 4].try_into().unwrap());
                let value = match frame.get(1) {
                    // READ_REG
                    Some(0x0A) if word(8) == GPIO_STRAP => strap,
                    Some(0x0A) => 0,
                    // WRITE_REG
                    Some(0x09) => {
                        writes.push((word(8), word(12)));
                        0
                    }
                    _ => continue,
                };
                let mut reply = vec![0xC0, 1, frame[1], 2, 0];
                reply.extend(value.to_le_bytes());
                reply.extend([0, 0, 0xC0]);
                board.write_all(&reply).unwrap();
            }
            writes
        });
        let usb = UsbPortInfo { vid: ESPRESSIF_VID, pid, serial_number: None, manufacturer: None, product: None };
        let after = ResetAfterOperation::NoResetNoStub;
        let mut conn = Connection::new(host, usb, after, ResetBeforeOperation::DefaultReset, 115_200);
        let usb_reset = restart_into_app(&mut conn, chip).is_err();
        drop(conn);
        (loader.join().unwrap(), usb_reset)
    }

    #[test]
    #[cfg(unix)]
    fn an_s3_in_download_mode_restarts_with_its_watchdog() {
        // GPIO0 was low when the strapping pins were last read. An RTS reset
        // doesn't read them again, so it would land in download mode again.
        let (writes, usb_reset) = restart(Chip::Esp32s3, USB_JTAG_PID, 0);
        assert!(!usb_reset, "the USB reset leaves the board in download mode");
        let registers: Vec<u32> = writes.iter().map(|w| w.0).collect();
        // The forced download boot is cleared, then the watchdog is unlocked,
        // timed, started and locked again.
        assert_eq!(registers, [S3_RTC_CNTL_OPTION1, 0x6000_80B0, 0x6000_809C, 0x6000_8098, 0x6000_80B0]);
        // Enabled, with the chip reset that reads the strapping pins again.
        assert_eq!(writes[3].1 & (1 << 31 | 1 << 8), 1 << 31 | 1 << 8);
    }

    #[test]
    #[cfg(unix)]
    fn other_boards_keep_the_usb_reset() {
        let cleared = vec![(S3_RTC_CNTL_OPTION1, 0)];
        // BOOT read as released: the USB reset starts the app.
        assert_eq!(restart(Chip::Esp32s3, USB_JTAG_PID, 1 << 3), (cleared.clone(), true));
        // A USB-UART bridge resets through EN, which reads the pins again.
        assert_eq!(restart(Chip::Esp32s3, 0x7523, 0), (cleared, true));
        // The watchdog can take the C6's USB port down.
        assert_eq!(restart(Chip::Esp32c6, USB_JTAG_PID, 0), (vec![], true));
    }

    #[test]
    fn replacing_a_board_on_the_same_adapter_stops_the_write() {
        assert!(check_identity("aa", Some("aa")).is_ok());
        assert!(check_identity("aa", Some("bb")).is_err());
        assert!(check_identity("aa", None).is_err());
        assert!(check_identity("", Some("")).is_err());
    }

    #[test]
    fn custom_firmware_cannot_be_selected_or_written_as_a_stock_board() {
        let mut m = manifest();
        let mut image = m.boards[0].clone();
        image.env = crate::diy::ENV.into();
        image.chip = "esp32".into();
        image.flash_size = "4MB".into();
        m.boards.push(image.clone());
        assert!(m.candidates("esp32", Some(4)).is_empty());
        let fw = Firmware::for_test(image.clone());
        assert!(matches!(flash_and_confirm("", &fw, &image, |_| {}), Err(DeviceError::Profile(_))));
        let mut p = crate::diy::Profile::default();
        assert!(matches!(flash_selected("", &fw, &m.boards[0], "mac", Some(p), |_| {}), Err(DeviceError::Profile(_))));
        p.pins[0] = 12;
        assert!(matches!(flash_selected("", &fw, &image, "mac", Some(p), |_| {}), Err(DeviceError::Profile(_))));
    }

    #[test]
    fn identification() {
        let m = manifest();
        let chip = |c: &str, mb: Option<u32>| ChipInfo { chip: c.into(), flash_mb: mb, mac: None, features: vec![] };
        assert_eq!(
            identify_from_chip(&m, &chip("esp32s3", Some(32))),
            Identification::Choose(vec!["waveshare_amoled_206".into()])
        );
        assert_eq!(
            identify_from_chip(&m, &chip("esp32s3", Some(16))),
            Identification::Choose(vec!["waveshare_amoled_216".into(), "waveshare_amoled_18".into()])
        );
        assert_eq!(
            identify_from_chip(&m, &chip("esp32c6", Some(16))),
            Identification::Choose(vec!["waveshare_amoled_216_c6".into(), "waveshare_amoled_18_c6".into()])
        );
        assert!(matches!(identify_from_chip(&m, &chip("esp32c3", Some(4))), Identification::Unsupported(_)));
        assert!(matches!(identify_from_chip(&m, &chip("esp32s3", Some(4))), Identification::Unsupported(_)));
    }

    #[test]
    fn thirty_two_mb_s3_boards_require_a_choice() {
        let mut m = manifest();
        let mut board = m.board("waveshare_amoled_206").unwrap().clone();
        board.env = "waveshare_amoled_175c".into();
        m.boards.push(board);
        let chip = ChipInfo { chip: "esp32s3".into(), flash_mb: Some(32), mac: None, features: vec![] };
        assert_eq!(
            identify_from_chip(&m, &chip),
            Identification::Choose(vec!["waveshare_amoled_206".into(), "waveshare_amoled_175c".into(),])
        );
    }

    #[test]
    fn thirty_two_mb_s3_falls_back_when_no_exact_image_exists() {
        let mut m = manifest();
        m.boards.retain(|b| b.env != "waveshare_amoled_206");
        let chip = ChipInfo { chip: "ESP32-S3".into(), flash_mb: Some(32), mac: None, features: vec![] };
        assert_eq!(
            identify_from_chip(&m, &chip),
            Identification::Choose(vec!["waveshare_amoled_216".into(), "waveshare_amoled_18".into()])
        );
    }

    #[test]
    fn sixteen_mb_original_216_is_offered_its_8mb_image() {
        let mut m = manifest();
        m.boards[0].flash_size = "8MB".into();
        let chip = ChipInfo { chip: "esp32s3".into(), flash_mb: Some(16), mac: None, features: vec![] };
        assert_eq!(
            identify_from_chip(&m, &chip),
            Identification::Choose(vec!["waveshare_amoled_18".into(), "waveshare_amoled_216".into()])
        );
        let eight = ChipInfo { flash_mb: Some(8), ..chip };
        assert_eq!(identify_from_chip(&m, &eight), Identification::Unique("waveshare_amoled_216".into()));
    }

    #[test]
    fn error_copy() {
        assert_eq!(pretty_chip("esp32s3"), "ESP32-S3");
        assert_eq!(pretty_chip("esp32"), "ESP32");
        let e = DeviceError::WrongChip { found: "esp32c6".into(), expected: "esp32s3".into() };
        assert_eq!(
            e.to_string(),
            "This board has an ESP32-C6, but that firmware is for an ESP32-S3. Go back and pick your board again."
        );
        let p = DeviceError::PermissionDenied { port: "/dev/ttyACM0".into() }.to_string();
        // Only Linux has a group to join; elsewhere the message names the port.
        if cfg!(target_os = "linux") {
            assert!(p.starts_with("No permission to open /dev/ttyACM0."));
            assert!(p.contains("dialout"));
        } else {
            assert_eq!(p, "Permission denied for /dev/ttyACM0.");
        }
    }
}
