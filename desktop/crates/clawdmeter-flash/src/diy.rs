//! Hand-wired displays. Wire IDs, pins and display capabilities come from the firmware catalog.

use crate::FirmwareInfo;

struct ControllerSpec {
    env: &'static str,
    chip: &'static str,
    pins: &'static [u8],
    defaults: [u8; 7],
    qspi: bool,
}

struct PanelSpec {
    driver: &'static str,
    size: (u16, u16),
    qspi: bool,
    round: bool,
    turns: u8,
}

include!(concat!(env!("OUT_DIR"), "/catalog.rs"));

/// Original classic ESP32 profile.
pub const ENV: &str = Controller::Esp32.env();

/// Custom images are never stock board candidates.
pub fn is_custom(env: &str) -> bool {
    Controller::from_env(env).is_some()
}

impl Controller {
    /// Controller matching the firmware environment.
    pub fn from_env(env: &str) -> Option<Self> {
        Self::ALL.into_iter().find(|c| c.env() == env)
    }
    /// Controller matching the chip detected by the ROM.
    pub fn from_chip(chip: &str) -> Option<Self> {
        Self::ALL.into_iter().find(|c| c.chip() == chip)
    }
    /// Unique image name for this family.
    pub const fn env(self) -> &'static str {
        self.spec().env
    }
    /// Canonical chip identifier.
    pub const fn chip(self) -> &'static str {
        self.spec().chip
    }
    /// Name for the wiring editor.
    pub const fn name(self) -> &'static str {
        match self {
            Self::Esp32 => "ESP32",
            Self::S3 => "ESP32-S3",
            Self::C6 => "ESP32-C6",
        }
    }
    /// Outputs available for the display.
    pub fn pins(self) -> &'static [u8] {
        self.spec().pins
    }
    /// Whether this image has a driver for the display bus.
    pub fn supports(self, panel: Panel) -> bool {
        !panel.qspi() || self.spec().qspi
    }
    /// Compatible screens in catalog order.
    pub fn panels(self) -> impl Iterator<Item = Panel> {
        Panel::ALL.into_iter().filter(move |panel| self.supports(*panel))
    }
}

impl Panel {
    /// Display driver.
    pub fn name(self) -> &'static str {
        self.spec().driver
    }
    /// Distinguish modules with the same driver and geometry but different offsets.
    pub fn variant(self) -> Option<&'static str> {
        match self {
            Self::Co5300_466x466 => Some("1.32″/1.75″"),
            Self::Co5300_466x466_143 => Some("1.43″"),
            _ => None,
        }
    }
    /// Upright resolution.
    pub fn size(self) -> (u16, u16) {
        self.spec().size
    }
    /// Quad data lines instead of a DC pin.
    pub fn qspi(self) -> bool {
        self.spec().qspi
    }
    /// Circular visible area.
    pub fn round(self) -> bool {
        self.spec().round
    }
    /// Valid installation orientation in quarter turns.
    pub fn supports_rotation(self, turn: u8) -> bool {
        turn < 4 && self.spec().turns & (1 << turn) != 0
    }
    /// Available live orientations. A zero mask hides the selector.
    pub fn turns(self) -> u8 {
        if self.spec().turns == 1 {
            0
        } else {
            self.spec().turns
        }
    }
    /// GPIO order on the wire.
    pub fn signals(self) -> &'static [&'static str] {
        if self.qspi() {
            &["SCK", "D0", "CS", "D1", "RST", "D2", "D3"]
        } else {
            &["SCK", "MOSI", "CS", "DC", "RST", "BL"]
        }
    }
    /// SPI reset and backlight can be hardwired.
    pub fn optional(self, i: usize) -> bool {
        !self.qspi() && matches!(i, 4 | 5)
    }
}

/// Installation-specific settings. Reflashing the same profile preserves later device preferences.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Profile {
    /// Firmware family detected over USB.
    pub controller: Controller,
    /// Driver and panel shape.
    pub panel: Panel,
    /// GPIOs in signal order. 255 means unused.
    pub pins: [u8; 7],
    /// Issue the display inversion command.
    pub inverted: bool,
    /// Initial clockwise quarter turns.
    pub rotation: u8,
}

impl Default for Profile {
    fn default() -> Self {
        Self::new(Controller::Esp32)
    }
}

impl Profile {
    /// Start with controller-specific defaults.
    pub fn new(controller: Controller) -> Self {
        let mut pins = controller.spec().defaults;
        pins[6] = 255;
        Self { controller, panel: Panel::St7789_170x320, pins, inverted: true, rotation: 0 }
    }

    /// Preserve wiring when the new panel has the same bus.
    pub fn with_panel(mut self, panel: Panel) -> Self {
        if self.panel.qspi() != panel.qspi() {
            self.pins = self.controller.spec().defaults;
            if !panel.qspi() {
                self.pins[6] = 255;
            }
        }
        if !panel.supports_rotation(self.rotation) {
            self.rotation = 0;
        }
        if self.panel != panel {
            self.inverted = !panel.qspi() && panel != Panel::Ili9341_240x320;
        }
        self.panel = panel;
        self
    }

    // Shared wire-format fixture with firmware/test/test_diy_profile.
    #[cfg(test)]
    pub(crate) fn test_wiring() -> Self {
        Self { pins: [18, 23, 15, 2, 4, 32, 255], rotation: 2, ..Self::default() }
    }

    /// Reject invalid combinations before touching flash.
    pub fn validate(&self) -> Result<(), String> {
        if !self.controller.supports(self.panel) || !self.panel.supports_rotation(self.rotation) {
            return Err("Choose a supported screen and orientation.".into());
        }
        if (self.panel.qspi() && self.inverted) || (!self.panel.qspi() && self.pins[6] != 255) {
            return Err("Check the settings for this display bus.".into());
        }
        let names = self.panel.signals();
        for (i, pin) in self.pins[..names.len()].iter().enumerate() {
            if self.panel.optional(i) && *pin == 255 {
                continue;
            }
            if !self.controller.pins().contains(pin) {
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
    /// The final byte is CRC-8/SMBUS over the settings bytes.
    pub fn encode(&self) -> String {
        use std::fmt::Write;
        let mut s = String::from(if self.panel.qspi() { "qspi1-" } else { "spi1-" });
        let mut crc = 0u8;
        for byte in [self.panel as u8, self.rotation | (u8::from(self.inverted) << 2)]
            .into_iter()
            .chain(self.pins.into_iter().take(self.panel.signals().len()))
        {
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
        if info.link == "setup" {
            return None;
        }
        Self::from_revision(&info.env, &info.rev)
    }

    /// Decode a custom board's revision from USB or Bluetooth.
    pub fn from_revision(env: &str, rev: &str) -> Option<Self> {
        let controller = Controller::from_env(env)?;
        let (bus, s) = rev.split_once('-')?;
        let qspi = bus == "qspi1";
        if s.len() != (if qspi { 20 } else { 18 }) || !s.is_ascii() {
            return None;
        }
        let byte = |i: usize| u8::from_str_radix(&s[i * 2..i * 2 + 2], 16).ok();
        let flags = byte(1)?;
        let profile = Self {
            controller,
            panel: *Panel::ALL.get(usize::from(byte(0)?))?,
            inverted: flags & 4 != 0,
            rotation: flags & 3,
            pins: [byte(2)?, byte(3)?, byte(4)?, byte(5)?, byte(6)?, byte(7)?, if qspi { byte(8)? } else { 255 }],
        };
        (profile.validate().is_ok() && profile.encode() == rev).then_some(profile)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn info(profile: Profile) -> FirmwareInfo {
        FirmwareInfo {
            env: profile.controller.env().into(),
            rev: profile.encode(),
            ver: "3.0".into(),
            link: "ble".into(),
        }
    }

    #[test]
    fn profiles_round_trip_and_corruption_never_chooses_wiring() {
        for controller in Controller::ALL {
            for panel in controller.panels() {
                for rotation in 0..4 {
                    for inverted in [true, false] {
                        let p = Profile { rotation, inverted, ..Profile::new(controller).with_panel(panel) };
                        let valid = panel.supports_rotation(rotation) && !(inverted && panel.qspi());
                        assert_eq!(Profile::from_info(&info(p)), valid.then_some(p), "{p:?}");
                    }
                }
            }
        }
        let mut i = info(Profile::test_wiring());
        assert_eq!(i.rev, "spi1-000612170f020420ab");
        i.link = "setup".into();
        assert_eq!(Profile::from_info(&i), None);
        i.link = "ble".into();
        i.env = "esp32_2432s028r".into();
        assert_eq!(Profile::from_info(&i), None);
        i.env = ENV.into();
        i.rev.replace_range(9..11, "13");
        assert_eq!(Profile::from_info(&i), None);
        i.rev = "spi1-💡💡💡💡ab".into();
        assert_eq!(Profile::from_info(&i), None);
    }

    #[test]
    fn qspi_matches_firmware_and_bus_changes_reset_wiring() {
        for (c, panel, wire) in [
            (Controller::S3, Panel::Sh8601_368x448, "qspi1-08000c0b0a0908070639"),
            (Controller::C6, Panel::Co5300_466x466, "qspi1-0900070612131415168b"),
            (Controller::Esp32, Panel::Co5300_368x448, "qspi1-0b0012171b1a042021f5"),
        ] {
            let base = Profile::new(c);
            let p = base.with_panel(panel);
            assert_eq!(p.encode(), wire);
            assert_eq!(Profile::from_revision(c.env(), wire), Some(p));
            assert_eq!(p.with_panel(base.panel), base);
            assert!(Profile::from_revision(c.env(), &wire[1..]).is_none());
            for i in 0..7 {
                let mut bad = p;
                bad.pins[i] = 255;
                assert!(bad.validate().is_err());
            }
        }
    }

    #[test]
    fn reject_shared_or_reserved_pins_even_with_valid_checksum() {
        for pin in [0, 1, 3, 6, 11, 12, 16, 17, 18, 34, 39, 255] {
            let p = Profile { pins: [18, 23, 27, pin, 4, 32, 255], ..Profile::default() };
            assert!(p.validate().is_err());
            assert!(Profile::from_info(&info(p)).is_none());
        }
        let p = Profile { pins: [18, 23, 27, 26, 255, 255, 255], ..Profile::default() };
        assert_eq!(Profile::from_info(&info(p)), Some(p));
    }
}
