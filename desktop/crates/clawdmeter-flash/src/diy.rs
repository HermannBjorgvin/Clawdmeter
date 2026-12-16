//! Hand-wired four-wire SPI displays on a classic ESP32 WROOM.
//! Keep the wire format in sync with firmware/src/boards/diy_esp32/profile.h.

use crate::FirmwareInfo;

/// One image for every supported combination of panel and wiring.
pub const ENV: &str = "diy_esp32";

/// Available output pins. Exclude flash, UART, BOOT, flash voltage, PSRAM and input-only pins.
pub const PINS: &[u8] = &[2, 4, 5, 13, 14, 15, 18, 19, 21, 22, 23, 25, 26, 27, 32, 33];

/// The panel fixes the driver, address window and offsets for each rotation.
#[allow(non_camel_case_types, missing_docs)]
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
#[repr(u8)]
pub enum Panel {
    St7789_170x320 = 0,
    St7789_240x240 = 1,
    St7789_240x320 = 2,
    Ili9341_240x320 = 3,
}

impl Panel {
    /// Stable protocol order.
    pub const ALL: [Self; 4] =
        [Self::St7789_170x320, Self::St7789_240x240, Self::St7789_240x320, Self::Ili9341_240x320];

    /// Controller printed on the module.
    pub fn name(self) -> &'static str {
        match self {
            Self::Ili9341_240x320 => "ILI9341",
            _ => "ST7789",
        }
    }

    /// Visible area in the upright orientation.
    pub fn size(self) -> (u16, u16) {
        match self {
            Self::St7789_170x320 => (170, 320),
            Self::St7789_240x240 => (240, 240),
            Self::St7789_240x320 | Self::Ili9341_240x320 => (240, 320),
        }
    }
}

/// Installation-specific settings. Reflashing the same profile preserves later device preferences.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Profile {
    /// Controller and panel shape.
    pub panel: Panel,
    /// SCK, MOSI, CS, DC, reset and backlight. 255 means disconnected for the last two only.
    pub pins: [u8; 6],
    /// Issue the display inversion command.
    pub inverted: bool,
    /// Initial clockwise quarter turns.
    pub rotation: u8,
}

impl Default for Profile {
    fn default() -> Self {
        Self { panel: Panel::St7789_170x320, pins: [18, 23, 27, 26, 4, 32], inverted: true, rotation: 0 }
    }
}

impl Profile {
    // Shared wire-format fixture with firmware/test/test_diy_profile.
    #[cfg(test)]
    pub(crate) fn test_wiring() -> Self {
        Self { pins: [18, 23, 15, 2, 4, 32], rotation: 2, ..Self::default() }
    }

    /// Reject invalid combinations before touching flash.
    pub fn validate(&self) -> Result<(), String> {
        if self.rotation > 3 {
            return Err("Choose one of the four orientations.".into());
        }
        let names = ["SCK", "MOSI", "CS", "DC", "RST", "BL"];
        for (i, pin) in self.pins.iter().enumerate() {
            if i >= 4 && *pin == 255 {
                continue;
            }
            if !PINS.contains(pin) {
                return Err(format!("Choose an available GPIO for {}.", names[i]));
            }
            if let Some(j) = self.pins[..i].iter().position(|p| p == pin) {
                return Err(format!(
                    "{} and {} both use GPIO {pin}. Choose a different pin for one.",
                    names[j], names[i]
                ));
            }
        }
        Ok(())
    }

    /// Versioned, fixed-length ASCII for USB, NVS and the hardware revision in info.
    /// The final byte is CRC-8/SMBUS over the eight settings bytes.
    pub fn encode(&self) -> String {
        use std::fmt::Write;
        let mut s = String::from("spi1-");
        let mut crc = 0u8;
        for byte in [self.panel as u8, self.rotation | (u8::from(self.inverted) << 2)].into_iter().chain(self.pins) {
            write!(s, "{byte:02x}").unwrap();
            crc ^= byte;
            for _ in 0..8 {
                crc = if crc & 0x80 != 0 { (crc << 1) ^ 7 } else { crc << 1 };
            }
        }
        format!("{s}{crc:02x}")
    }

    /// Only restore a complete, canonical and valid profile from a DIY device.
    pub fn from_info(info: &FirmwareInfo) -> Option<Self> {
        let s = info.rev.strip_prefix("spi1-")?;
        if info.env != ENV || s.len() != 18 || !s.is_ascii() {
            return None;
        }
        let byte = |i: usize| u8::from_str_radix(&s[i * 2..i * 2 + 2], 16).ok();
        let flags = byte(1)?;
        let profile = Self {
            panel: *Panel::ALL.get(usize::from(byte(0)?))?,
            inverted: flags & 4 != 0,
            rotation: flags & 3,
            pins: [byte(2)?, byte(3)?, byte(4)?, byte(5)?, byte(6)?, byte(7)?],
        };
        (profile.validate().is_ok() && profile.encode() == info.rev).then_some(profile)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn info(profile: Profile) -> FirmwareInfo {
        FirmwareInfo { env: ENV.into(), rev: profile.encode(), ver: "3.0".into(), link: "ble".into() }
    }

    #[test]
    fn profiles_round_trip_and_corruption_never_chooses_wiring() {
        for panel in Panel::ALL {
            for rotation in 0..4 {
                for inverted in [true, false] {
                    let p = Profile { panel, rotation, inverted, ..Profile::default() };
                    assert_eq!(Profile::from_info(&info(p)), Some(p));
                }
            }
        }
        let mut i = info(Profile::test_wiring());
        assert_eq!(i.rev, "spi1-000612170f020420ab");
        i.env = "esp32_2432s028r".into();
        assert_eq!(Profile::from_info(&i), None);
        i.env = ENV.into();
        i.rev.replace_range(9..11, "13");
        assert_eq!(Profile::from_info(&i), None);
        i.rev = "spi1-💡💡💡💡ab".into();
        assert_eq!(Profile::from_info(&i), None);
    }

    #[test]
    fn reject_shared_or_reserved_pins_even_with_valid_checksum() {
        for pin in [0, 1, 3, 6, 11, 12, 16, 17, 18, 34, 39, 255] {
            let p = Profile { pins: [18, 23, 27, pin, 4, 32], ..Profile::default() };
            assert!(p.validate().is_err());
            assert!(Profile::from_info(&info(p)).is_none());
        }
        let p = Profile { pins: [18, 23, 27, 26, 255, 255], ..Profile::default() };
        assert_eq!(Profile::from_info(&info(p)), Some(p));
    }
}
