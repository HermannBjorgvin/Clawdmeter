//! Shared ESP applications. USB additionally provisions a boot layout and board
//! preset. The Bluetooth updater must receive exactly the application's bytes.

use std::collections::{HashMap, HashSet};
use std::path::Path;

use espflash::target::Chip;
use sha2::{Digest, Sha256};

use crate::manifest::{Asset, BoardImage, Manifest};
use crate::release::{self, Release, ReleaseError};

/// Firmware catalog available to this installer.
pub const CATALOG: &str = "manifest-v3.json";
const APP_OFFSET: u32 = 0x10000;
const PROFILE_SIZE: u32 = 4096;

/// A hardware target compiled into both the shared app and the desktop.
#[derive(Clone, Copy, Debug)]
pub struct Preset {
    /// Persistent board identifier on USB and Bluetooth.
    pub env: &'static str,
    /// Chip name as detected over USB.
    pub chip: &'static str,
    /// Family application name suffix: the chip, or a memory variant of it.
    pub family: &'static str,
    /// Minimum flash capacity in MiB.
    pub flash_mb: u32,
    migrate: bool,
}

/// Firmware's preset list, including the three custom controllers.
pub const PRESETS: &[Preset] = include!(concat!(env!("OUT_DIR"), "/presets.rs"));

impl Preset {
    fn slot(self) -> u32 {
        match self.flash_mb {
            4 => 0x300000,
            8 => 0x330000,
            16 => 0x640000,
            32 => 0xc80000,
            _ => unreachable!("unsupported preset layout"),
        }
    }

    fn profile_offset(self) -> u32 {
        APP_OFFSET + self.slot() * if self.flash_mb == 4 { 1 } else { 2 }
    }

    fn matches_header(self, data: &[u8]) -> bool {
        let chip = match self.chip {
            "esp32" => Chip::Esp32,
            "esp32s3" => Chip::Esp32s3,
            "esp32c6" => Chip::Esp32c6,
            _ => return false,
        };
        data.first() == Some(&0xe9) && data.get(12..14) == Some(chip.id().to_le_bytes().as_slice())
    }

    fn valid_prefix(self, data: &[u8]) -> bool {
        let boot = if self.chip == "esp32" { 0x1000 } else { 0 };
        let nvs = crate::device::preserved_ranges(data);
        if !self.matches_header(&data[boot..])
            || u32::from(data[boot + 3] >> 4) != self.flash_mb.ilog2()
            || nvs.len() != 1
            || nvs[0] != (0x9000..0xe000)
        {
            return false;
        }
        let mut table = data[0x8000..0x8c00].as_chunks::<32>().0.iter();
        let mut next = |kind, subtype, offset: u32, size: u32, name: &[u8]| {
            table.next().is_some_and(|e| {
                e[..4] == [0xaa, 0x50, kind, subtype]
                    && e[4..8] == offset.to_le_bytes()
                    && e[8..12] == size.to_le_bytes()
                    && e[12..28].starts_with(name)
            })
        };
        next(1, 2, 0x9000, 0x5000, b"nvs\0")
            && next(1, 0, 0xe000, 0x2000, b"otadata\0")
            && next(0, 0x10, APP_OFFSET, self.slot(), b"app0\0")
            && (self.flash_mb == 4 || next(0, 0x11, APP_OFFSET + self.slot(), self.slot(), b"app1\0"))
            && next(0x40, 0, self.profile_offset(), PROFILE_SIZE, b"cm_profile\0")
    }

    /// Expected CM-PROFILE-1 sector including integrity digest and erased padding.
    pub fn profile(self) -> [u8; 4096] {
        let mut header = format!("CM-PROFILE-1\n{}\n", self.env).into_bytes();
        header.resize(64, 0);
        let mut sector = [0xff; 4096];
        sector[..64].copy_from_slice(&header);
        sector[64..96].copy_from_slice(&Sha256::digest(header));
        sector
    }
}

/// Only the fingerprinted dedicated releases can bootstrap a shared app.
/// Later updates use the saved preset. A reported slot is still required even
/// on two-slot boards (some displays cannot run during Bluetooth updates).
pub fn can_update(env: &str, installed: &str, target: &str, slot: u32, size: usize) -> bool {
    let Some(preset) = PRESETS.iter().find(|p| p.env == env) else { return false };
    let (Ok(old), Ok(new)) = (release::parse_version(installed), release::parse_version(target)) else { return false };
    let known = old.major == 3 || (preset.migrate && matches!(old.to_string().as_str(), "2.9.0" | "2.9.1" | "2.9.2"));
    known
        && new.major == 3
        && new.cmp_precedence(&old).is_ge()
        && preset.flash_mb > 4
        && slot == preset.slot()
        && size > 0
        && size <= slot as usize
}

/// Check the ESP image header and application descriptor, including chip ID.
pub fn matches_app(env: &str, data: &[u8]) -> bool {
    let Some(p) = PRESETS.iter().find(|p| p.env == env) else { return false };
    let marker = format!("CM-SHARED-1:{}\0", p.family);
    let id = format!("{env}\0");
    p.matches_header(data)
        && data.get(32..36) == Some(&[0x32, 0x54, 0xcd, 0xab])
        && data[23] == 1
        && Sha256::digest(&data[..data.len() - 32])[..] == data[data.len() - 32..]
        && data.windows(marker.len()).any(|w| w == marker.as_bytes())
        && data.windows(id.len()).any(|w| w == id.as_bytes())
}

/// Keep serving known boards when a later minor release adds another preset.
/// Unknown rows cannot supply an application or become USB candidates.
pub fn for_installer(mut manifest: Manifest) -> Result<Manifest, ReleaseError> {
    manifest.boards.retain(|b| PRESETS.iter().any(|p| p.env == b.env));
    validate(&manifest)?;
    Ok(manifest)
}

/// Validate the shared catalog before any asset is requested, including for
/// local installs. A given file name must refer to identical bytes in all rows.
fn validate(manifest: &Manifest) -> Result<(), ReleaseError> {
    let version = release::parse_version(&manifest.version)?;
    if version.major != 3 || manifest.schema != Some(2) || manifest.boards.is_empty() {
        return Err(ReleaseError::Manifest("expected a v3 shared application catalog".into()));
    }
    let mut seen = HashSet::new();
    let mut files = HashMap::new();
    for b in &manifest.boards {
        let invalid = || ReleaseError::Manifest(format!("invalid shared image entry for {}", b.env));
        let p = PRESETS.iter().find(|p| p.env == b.env).ok_or_else(invalid)?;
        let [boot, profile] = b.usb.as_ref().ok_or_else(invalid)?;
        if !seen.insert(&b.env)
            || b.chip_id() != p.chip
            || b.flash_mb() != Some(p.flash_mb)
            || b.app.file != format!("shared_{}-v{version}.bin", p.family)
            || boot.file != format!("boot_{}_{}MB-v{version}.bin", p.family, p.flash_mb)
            || profile.file != format!("preset_{}-v{version}.bin", p.env)
            || b.app.offset != Some(APP_OFFSET)
            || !matches!(b.app.size, Some(n) if (68..=p.slot()).contains(&n))
            || boot.offset != Some(0)
            || boot.size != Some(APP_OFFSET)
            || profile.offset != Some(p.profile_offset())
            || profile.size != Some(PROFILE_SIZE)
        {
            return Err(invalid());
        }
        for asset in [&b.app, boot, profile] {
            if asset.sha256.len() != 64
                || !asset.sha256.bytes().all(|b| b.is_ascii_hexdigit())
                || files.insert(&asset.file, asset).is_some_and(|other| other != asset)
            {
                return Err(invalid());
            }
        }
    }
    Ok(())
}

/// Which files to fetch for a board.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Via {
    /// Provision or refresh all three assets.
    Usb,
    /// Send just the shared application.
    Bluetooth,
}

/// Verified installation data, bound to its catalog entry.
#[derive(Clone, Debug)]
pub struct Firmware {
    board: BoardImage,
    app: Vec<u8>,
    usb: Option<[Vec<u8>; 2]>,
}

impl Firmware {
    #[cfg(test)]
    pub(crate) fn for_test(board: BoardImage) -> Self {
        Self { board, app: vec![], usb: None }
    }

    /// Raw application, including the ESP header.
    pub fn app(&self) -> &[u8] {
        &self.app
    }

    /// Read a user-selected release, checking every required file.
    pub fn local(manifest: &Manifest, board: &BoardImage, dir: &Path, via: Via) -> Result<Self, ReleaseError> {
        Self::load(manifest, board, via, |asset| {
            let data = std::fs::read(dir.join(&asset.file)).map_err(|e| {
                if e.kind() == std::io::ErrorKind::NotFound {
                    ReleaseError::MissingAsset(asset.file.clone())
                } else {
                    ReleaseError::Io(e)
                }
            })?;
            release::verify(asset, &data)?;
            Ok(data)
        })
    }

    /// Download and cache just the requested transport's files.
    pub fn download(
        release: &Release,
        board: &BoardImage,
        cache: &Path,
        via: Via,
        mut progress: impl FnMut(u64, u64),
    ) -> Result<Self, ReleaseError> {
        let mut loaded = 0;
        let mut total = u64::from(board.app.size.unwrap_or_default());
        if via == Via::Usb {
            total += u64::from(APP_OFFSET + PROFILE_SIZE);
        }
        Self::load(&release.manifest, board, via, |asset| {
            let data = release::fetch_asset(release, asset, cache, |n, _| progress(loaded + n, total))?;
            loaded += data.len() as u64;
            Ok(data)
        })
    }

    fn load(
        manifest: &Manifest,
        board: &BoardImage,
        via: Via,
        mut read: impl FnMut(&Asset) -> Result<Vec<u8>, ReleaseError>,
    ) -> Result<Self, ReleaseError> {
        validate(manifest)?;
        if manifest.board(&board.env) != Some(board) {
            return Err(ReleaseError::Manifest("board selection changed".into()));
        }
        let app = read(&board.app)?;
        if !matches_app(&board.env, &app) {
            return Err(ReleaseError::Manifest("application does not match the selected chip".into()));
        }
        let usb = if via == Via::Usb {
            let p = PRESETS.iter().find(|p| p.env == board.env).expect("validated preset");
            let [boot, profile] = board.usb.as_ref().expect("validated USB assets");
            let boot = read(boot)?;
            let profile = read(profile)?;
            if !p.valid_prefix(&boot) || profile != p.profile() {
                return Err(ReleaseError::Manifest("incorrect partition layout or board preset".into()));
            }
            Some([boot, profile])
        } else {
            None
        };
        Ok(Self { board: board.clone(), app, usb })
    }

    /// Keep the NVS and spare application slot untouched. Never fill the gaps
    /// with erased bytes: espflash would erase the sectors holding live data.
    pub(crate) fn segments(&self, board: &BoardImage) -> Option<[(u32, &[u8]); 4]> {
        let [boot, profile] = self.usb.as_ref()?;
        let offset = self.board.usb.as_ref()?[1].offset?;
        (board == &self.board).then_some([
            (0, &boot[..0x9000]),
            (0xe000, &boot[0xe000..]),
            (APP_OFFSET, &self.app),
            (offset, profile),
        ])
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn migration_requires_known_release_preset_and_slot() {
        for old in ["v2.9.0", "2.9.1", "v2.9.2"] {
            let eligible: Vec<_> =
                PRESETS.iter().filter(|p| can_update(p.env, old, "3.0.0", p.slot(), p.slot() as usize)).collect();
            assert_eq!(eligible.len(), 25);
        }
        let env = "waveshare_amoled_18";
        for bad in ["dev", "v2.9.0+local", "2.9.1-rc.1", "2.9.2+local", "v2.9.3", "2.8.0", "3.1.0"] {
            assert!(!can_update(env, bad, "3.0.0", 0x640000, 4096));
        }
        assert!(can_update(env, "3.0.0", "v3.1.0", 0x640000, 4096));
        assert!(!can_update(env, "3.0.0", "v2.9.1", 0x640000, 4096));
        assert!(!can_update(env, "2.9.1", "3.0.0", 0x330000, 4096));
        assert!(!can_update(env, "2.9.1", "3.0.0", 0x640000, 0x640001));
        for unsupported in ["unknown", "diy_esp32s3", "waveshare_lcd_4", "esp32_2432s028r_landscape"] {
            assert!(!can_update(unsupported, "2.9.1", "3.0.0", 0x640000, 4096));
        }
    }

    #[test]
    fn quad_psram_boards_take_only_their_own_application() {
        let app = |family: &str| {
            let mut data = vec![0u8; 4096];
            data[0] = 0xe9;
            data[12..14].copy_from_slice(&Chip::Esp32s3.id().to_le_bytes());
            data[23] = 1;
            data[32..36].copy_from_slice(&[0x32, 0x54, 0xcd, 0xab]);
            let ids = format!("CM-SHARED-1:{family}\0m5stack_cores3\0waveshare_amoled_18\0");
            data[100..100 + ids.len()].copy_from_slice(ids.as_bytes());
            let sha = Sha256::digest(&data[..4064]);
            data[4064..].copy_from_slice(&sha);
            data
        };
        let (quad, octal) = (app("esp32s3_quad"), app("esp32s3"));
        assert!(matches_app("m5stack_cores3", &quad) && !matches_app("m5stack_cores3", &octal));
        assert!(matches_app("waveshare_amoled_18", &octal) && !matches_app("waveshare_amoled_18", &quad));
    }

    #[test]
    fn catalog_updates_cannot_move_usb_segments_or_substitute_another_family() {
        let mut catalog = crate::release::shared_manifest();
        let mut unknown = catalog.boards[0].clone();
        unknown.env = "future_board".into();
        catalog.boards.push(unknown);
        let catalog = for_installer(catalog).unwrap();
        assert_eq!(catalog.boards.len(), 1);
        let b = &catalog.boards[0];
        let image = Firmware { board: b.clone(), app: vec![7; 4096], usb: Some([vec![0; 65536], vec![1; 4096]]) };
        let parts = image.segments(b).unwrap().map(|(offset, bytes)| (offset, bytes.len()));
        assert_eq!(parts, [(0, 0x9000), (0xe000, 0x2000), (0x10000, 4096), (0xc90000, 4096)]);
        let reject = |change: fn(&mut BoardImage)| {
            let mut bad = catalog.clone();
            change(&mut bad.boards[0]);
            assert!(image.segments(&bad.boards[0]).is_none());
            assert!(validate(&bad).is_err());
        };
        reject(|b| b.app.offset = Some(0));
        reject(|b| b.app.size = Some(0x640001));
        reject(|b| b.app.file = "shared_esp32c6-v3.0.0.bin".into());
        reject(|b| b.app.file = "shared_esp32s3_quad-v3.0.0.bin".into());
        reject(|b| b.usb.as_mut().unwrap()[1].offset = Some(0x9000));
        reject(|b| b.usb.as_mut().unwrap()[1].file = "preset_waveshare_amoled_216-v3.0.0.bin".into());
        reject(|b| b.usb = None);
    }
}
