//! What the app knows about each supported board: names, a short summary,
//! where to buy one, and its illustration (`assets/boards/<env>.svg`, drawn
//! for the app; bundled into the binary by [`crate::ui::Assets`]).

use clawdmeter_core::buttons::Button;
use clawdmeter_core::config::Rotation;

/// One supported board.
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct BoardInfo {
    /// PlatformIO env.
    pub env: &'static str,
    /// Short name.
    pub name: &'static str,
    /// Full product name.
    pub product: &'static str,
    /// Panel width, px.
    pub width: u32,
    /// Panel height, px.
    pub height: u32,
    /// Where to buy one.
    pub buy_url: &'static str,
    /// One-line summary.
    pub summary: &'static str,
    /// SoC.
    pub chip: &'static str,
    /// Has a PWR button the firmware reads (`BoardCaps::has_pwr_button`):
    /// a short press runs its action (`k3`, default brightness); hold 3 s
    /// and release to clear the pairing. The LCD-4's KEY/PWR is a hardware
    /// reset; it clears the pairing with a 5 s hold on the screen while the
    /// pairing hint shows.
    pub pwr_button: bool,
    /// The buttons the app can remap, in the order they sit on the board (left
    /// to right, or top to bottom), each with the name the Device page gives
    /// it: the one on its case or silkscreen, or where it is. The primary and
    /// secondary buttons match the firmware's `BoardCaps::button_count`, PWR
    /// [`Self::pwr_button`].
    pub buttons: &'static [(Button, &'static str)],
    /// The orientations its firmware can show (`BoardCaps::orient_turns` /
    /// `orient_auto`): the Device page offers exactly these (`ro`), and
    /// nothing on a board that never turns.
    pub orientation: Orientation,
}

/// What turns a board's picture on Auto (`ro` -1): `BoardCaps::orient_auto`.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum AutoSource {
    /// No Auto: fixed orientations only.
    None,
    /// The accelerometer follows the board.
    MotionSensor,
    /// A button turns it a quarter turn per press (no sensor).
    Button,
}

/// The orientations a board's firmware supports, mirrored from its
/// `board.h` (`BOARD_ORIENT_TURNS`, `BOARD_ORIENT_AUTO`; a test checks).
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Orientation {
    /// Bit n: it can show the picture n clockwise quarter turns from upright.
    pub turns: u8,
    /// What drives Auto.
    pub auto: AutoSource,
}

impl Orientation {
    /// Never turns: no Display orientation field.
    pub const NONE: Self = Self { turns: 0, auto: AutoSource::None };
    /// A motion sensor and all four turns.
    pub const MOTION_ALL: Self = Self { turns: 0b1111, auto: AutoSource::MotionSensor };
    /// A turn button and all four turns.
    pub const BUTTON_ALL: Self = Self { turns: 0b1111, auto: AutoSource::Button };

    /// Fixed orientations only, bit n = turn n.
    pub const fn fixed(turns: u8) -> Self {
        Self { turns, auto: AutoSource::None }
    }

    /// Whether it turns at all.
    pub fn any(self) -> bool {
        self.turns != 0
    }

    /// The fixed turns it can show, in order.
    pub fn turns_cw(self) -> impl Iterator<Item = u8> {
        (0..4u8).filter(move |t| self.turns & (1 << t) != 0)
    }

    /// Can it show `r`? The firmware ignores anything else (`orientation.h`).
    pub fn supports(self, r: Rotation) -> bool {
        match r {
            Rotation::Auto => self.auto != AutoSource::None,
            Rotation::Fixed(t) => t < 4 && self.turns & (1 << t) != 0,
        }
    }

    /// What it shows with no saved choice: Auto where there is a source,
    /// else its first turn (`orient_default` in the firmware).
    pub fn default_rotation(self) -> Option<Rotation> {
        if self.auto != AutoSource::None {
            return Some(Rotation::Auto);
        }
        self.turns_cw().next().map(Rotation::Fixed)
    }

    /// The next supported fixed turn clockwise after `t` (the turn arrow).
    pub fn next_turn(self, t: u8) -> u8 {
        (1..=4u8).map(|i| (t + i) & 3).find(|n| self.turns & (1 << n) != 0).unwrap_or(t)
    }
}

/// A user-wired board has no fixed size or shop entry. The panel is
/// described by its on-device profile. Device settings use angles here.
const CUSTOM_BASE: BoardInfo = BoardInfo {
    env: clawdmeter_flash::diy::ENV,
    name: "Custom ESP32",
    product: "ESP32 with a custom display",
    width: 0,
    height: 0,
    buy_url: "https://www.espressif.com/en/products/devkits",
    summary: "SPI or QSPI display · BOOT button",
    chip: "ESP32",
    pwr_button: true,
    orientation: Orientation::fixed(0b1111),
    buttons: &[(Button::Pwr, "BOOT")],
};

const CUSTOM: [BoardInfo; 3] = [
    CUSTOM_BASE,
    BoardInfo {
        env: clawdmeter_flash::diy::Controller::S3.env(),
        name: "Custom ESP32-S3",
        product: "ESP32-S3 with a custom display",
        chip: "ESP32-S3",
        ..CUSTOM_BASE
    },
    BoardInfo {
        env: clawdmeter_flash::diy::Controller::C6.env(),
        name: "Custom ESP32-C6",
        product: "ESP32-C6 with a custom display",
        chip: "ESP32-C6",
        ..CUSTOM_BASE
    },
];

/// The ready-made boards shown in the shop.
pub const BOARDS: [BoardInfo; 33] = [
    BoardInfo {
        env: "waveshare_amoled_216",
        name: "AMOLED 2.16",
        product: "Waveshare ESP32-S3-Touch-AMOLED-2.16",
        width: 480,
        height: 480,
        buy_url: "https://www.waveshare.com/esp32-s3-touch-amoled-2.16.htm?&aff_id=149786",
        summary: "480×480 · 3 buttons",
        chip: "ESP32-S3",
        pwr_button: true,
        orientation: Orientation::MOTION_ALL,
        buttons: &[(Button::Primary, "Left"), (Button::Pwr, "PWR"), (Button::Secondary, "Right")],
    },
    BoardInfo {
        env: "waveshare_amoled_18",
        name: "AMOLED 1.8",
        product: "Waveshare ESP32-S3-Touch-AMOLED-1.8",
        width: 368,
        height: 448,
        buy_url: "https://www.waveshare.com/esp32-s3-touch-amoled-1.8.htm?&aff_id=149786",
        summary: "368×448 · 2 buttons",
        chip: "ESP32-S3",
        pwr_button: true,
        orientation: Orientation::NONE,
        buttons: &[(Button::Primary, "BOOT"), (Button::Pwr, "PWR")],
    },
    BoardInfo {
        env: "waveshare_amoled_206",
        name: "AMOLED 2.06",
        product: "Waveshare ESP32-S3-Touch-AMOLED-2.06",
        width: 410,
        height: 502,
        buy_url: "https://www.waveshare.com/esp32-s3-touch-amoled-2.06.htm?&aff_id=149786",
        summary: "410×502 · watch",
        chip: "ESP32-S3",
        pwr_button: true,
        orientation: Orientation::NONE,
        buttons: &[(Button::Primary, "BOOT"), (Button::Pwr, "PWR")],
    },
    BoardInfo {
        env: "waveshare_lcd_154",
        name: "LCD 1.54",
        product: "Waveshare ESP32-S3-Touch-LCD-1.54",
        width: 240,
        height: 240,
        buy_url: "https://www.waveshare.com/esp32-s3-lcd-1.54.htm?sku=33869&aff_id=149786",
        summary: "240×240 · SPI TFT",
        chip: "ESP32-S3",
        pwr_button: true,
        orientation: Orientation::MOTION_ALL,
        buttons: &[(Button::Primary, "BOOT"), (Button::Secondary, "Button 2"), (Button::Pwr, "PWR")],
    },
    BoardInfo {
        env: "waveshare_lcd_4",
        name: "LCD 4\"",
        product: "Waveshare ESP32-S3-Touch-LCD-4",
        width: 480,
        height: 480,
        buy_url: "https://www.waveshare.com/esp32-s3-touch-lcd-4.htm?&aff_id=149786",
        summary: "480×480 · RGB TFT",
        chip: "ESP32-S3",
        pwr_button: false,
        orientation: Orientation::NONE,
        buttons: &[(Button::Primary, "BOOT")],
    },
    BoardInfo {
        env: "waveshare_lcd_21",
        name: "LCD 2.1\"",
        product: "Waveshare ESP32-S3-Touch-LCD-2.1",
        width: 480,
        height: 480,
        buy_url: "https://www.waveshare.com/esp32-s3-touch-lcd-2.1.htm?&aff_id=149786",
        summary: "480×480 · round",
        chip: "ESP32-S3",
        pwr_button: false,
        orientation: Orientation::NONE,
        buttons: &[(Button::Primary, "BOOT")],
    },
    BoardInfo {
        env: "waveshare_lcd_28c",
        name: "LCD 2.8C",
        product: "Waveshare ESP32-S3-Touch-LCD-2.8C",
        width: 480,
        height: 480,
        buy_url: "https://www.waveshare.com/esp32-s3-touch-lcd-2.8c.htm?&aff_id=149786",
        summary: "480×480 · round",
        chip: "ESP32-S3",
        pwr_button: false,
        orientation: Orientation::NONE,
        buttons: &[(Button::Primary, "BOOT")],
    },
    BoardInfo {
        env: "waveshare_amoled_216_c6",
        name: "AMOLED 2.16 (C6)",
        product: "Waveshare ESP32-C6-Touch-AMOLED-2.16",
        width: 480,
        height: 480,
        buy_url: "https://www.waveshare.com/esp32-c6-touch-amoled-2.16.htm?&aff_id=149786",
        summary: "480×480 · ESP32-C6",
        chip: "ESP32-C6",
        pwr_button: true,
        orientation: Orientation::MOTION_ALL,
        buttons: &[(Button::Primary, "Left"), (Button::Pwr, "PWR"), (Button::Secondary, "Right")],
    },
    BoardInfo {
        env: "waveshare_amoled_18_c6",
        name: "AMOLED 1.8 (C6)",
        product: "Waveshare ESP32-C6-Touch-AMOLED-1.8",
        width: 368,
        height: 448,
        buy_url: "https://www.waveshare.com/esp32-c6-touch-amoled-1.8.htm?&aff_id=149786",
        summary: "368×448 · ESP32-C6",
        chip: "ESP32-C6",
        pwr_button: true,
        orientation: Orientation::NONE,
        buttons: &[(Button::Primary, "BOOT"), (Button::Pwr, "PWR")],
    },
    BoardInfo {
        env: "waveshare_lcd_147",
        name: "LCD 1.47",
        product: "Waveshare ESP32-S3-Touch-LCD-1.47",
        width: 320,
        height: 172,
        buy_url: "https://www.waveshare.com/esp32-s3-touch-lcd-1.47.htm?&aff_id=149786",
        summary: "320×172 · landscape",
        chip: "ESP32-S3",
        pwr_button: true,
        orientation: Orientation::NONE,
        buttons: &[(Button::Pwr, "BOOT")],
    },
    BoardInfo {
        env: "waveshare_lcd_147_c6",
        name: "LCD 1.47 (C6)",
        product: "Waveshare ESP32-C6-Touch-LCD-1.47",
        width: 320,
        height: 172,
        buy_url: "https://www.waveshare.com/esp32-c6-touch-lcd-1.47.htm?&aff_id=149786",
        summary: "320×172 · ESP32-C6",
        chip: "ESP32-C6",
        pwr_button: true,
        orientation: Orientation::NONE,
        buttons: &[(Button::Pwr, "BOOT")],
    },
    BoardInfo {
        env: "waveshare_lcd_147_c6_nontouch",
        name: "LCD 1.47 (C6, non-touch)",
        product: "Waveshare ESP32-C6-LCD-1.47",
        width: 320,
        height: 172,
        buy_url: "https://www.waveshare.com/esp32-c6-lcd-1.47.htm?aff_id=149786",
        summary: "320×172 · C6 · no touch",
        chip: "ESP32-C6",
        pwr_button: true,
        orientation: Orientation::NONE,
        buttons: &[(Button::Pwr, "BOOT")],
    },
    BoardInfo {
        env: "lilygo_t4s3",
        name: "T4-S3",
        product: "LILYGO T4-S3",
        width: 450,
        height: 600,
        buy_url: "https://lilygo.cc/products/t4-s3",
        summary: "450×600 · AMOLED",
        chip: "ESP32-S3",
        pwr_button: false,
        orientation: Orientation::NONE,
        buttons: &[(Button::Primary, "BOOT")],
    },
    BoardInfo {
        env: "waveshare_lcd_183",
        name: "LCD 1.83",
        product: "Waveshare ESP32-S3-Touch-LCD-1.83",
        width: 240,
        height: 284,
        buy_url: "https://www.waveshare.com/esp32-s3-touch-lcd-1.83.htm?&aff_id=149786",
        summary: "240×284 · SPI TFT",
        chip: "ESP32-S3",
        pwr_button: true,
        orientation: Orientation::NONE,
        buttons: &[(Button::Primary, "BOOT"), (Button::Pwr, "PWR")],
    },
    BoardInfo {
        env: "waveshare_lcd_35_c",
        name: "LCD 3.5-C",
        product: "Waveshare ESP32-S3-Touch-LCD-3.5-C",
        width: 320,
        height: 480,
        buy_url: "https://www.waveshare.com/esp32-s3-touch-lcd-3.5.htm?&aff_id=149786",
        summary: "320×480 · SPI TFT · audio",
        chip: "ESP32-S3",
        pwr_button: true,
        orientation: Orientation::MOTION_ALL,
        buttons: &[(Button::Primary, "BOOT"), (Button::Pwr, "PWR")],
    },
    BoardInfo {
        env: "esp32_s3_4848s040",
        name: "4848S040",
        product: "Guition ESP32-S3-4848S040 (4-inch 480×480)",
        width: 480,
        height: 480,
        buy_url: "https://www.aliexpress.com/item/3256806115962222.html",
        summary: "480×480 · RGB panel",
        chip: "ESP32-S3",
        pwr_button: false,
        orientation: Orientation::NONE,
        buttons: &[],
    },
    BoardInfo {
        env: "spotpear_s3_154",
        name: "SpotPear 1.54 MUMA",
        product: "SpotPear ESP32-S3-LCD-1.54 MUMA (touch)",
        width: 240,
        height: 240,
        buy_url: "https://spotpear.com/shop/ESP32-S3-AI-1.54-inch-LCD-Display-TouchScreen-N16R8-muma-DeepSeek.html",
        summary: "240×240 · SPI LCD",
        chip: "ESP32-S3",
        pwr_button: false,
        orientation: Orientation::NONE,
        buttons: &[(Button::Primary, "BOOT")],
    },
    BoardInfo {
        env: "sensecap_indicator_d1l",
        name: "SenseCAP Indicator D1L",
        product: "Seeed Studio SenseCAP Indicator D1L",
        width: 480,
        height: 480,
        buy_url: "https://www.seeedstudio.com/SenseCAP-Indicator-D1L-p-5646.html",
        summary: "480×480 · RGB TFT",
        chip: "ESP32-S3",
        pwr_button: true,
        orientation: Orientation::NONE,
        buttons: &[(Button::Pwr, "Button")],
    },
    BoardInfo {
        env: "freenove_s3_display_nontouch",
        name: "S3 Display (no touch)",
        product: "Freenove ESP32-S3 Display 2.8 inch (non-touch, FNK0104A)",
        width: 240,
        height: 320,
        buy_url: "https://store.freenove.com/products/fnk0104",
        summary: "240×320 · SPI TFT",
        chip: "ESP32-S3",
        pwr_button: true,
        orientation: Orientation::NONE,
        buttons: &[(Button::Pwr, "BOOT")],
    },
    BoardInfo {
        env: "xingzhi_cube_183",
        name: "Xingzhi Cube 1.83",
        product: "Xingzhi Cube 1.83 inch TFT WiFi (2-mic)",
        width: 284,
        height: 240,
        buy_url: "https://www.aliexpress.com/item/1005010442374066.html",
        summary: "284×240 · SPI TFT",
        chip: "ESP32-S3",
        pwr_button: true,
        orientation: Orientation::NONE,
        buttons: &[(Button::Primary, "BOOT"), (Button::Pwr, "MID"), (Button::Secondary, "VOL")],
    },
    BoardInfo {
        env: "waveshare_epaper_154",
        name: "ePaper 1.54",
        product: "Waveshare ESP32-S3-ePaper-1.54",
        width: 200,
        height: 200,
        buy_url: "https://www.waveshare.com/esp32-s3-epaper-1.54.htm?&aff_id=149786",
        summary: "200×200 · e-paper",
        chip: "ESP32-S3",
        pwr_button: true,
        orientation: Orientation::NONE,
        buttons: &[(Button::Primary, "BOOT"), (Button::Pwr, "PWR")],
    },
    BoardInfo {
        env: "waveshare_epaper_154_c6",
        name: "ePaper 1.54 (C6)",
        product: "Waveshare ESP32-C6-ePaper-1.54",
        width: 200,
        height: 200,
        buy_url: "https://www.waveshare.com/esp32-c6-epaper-1.54.htm?&aff_id=149786",
        summary: "200×200 · e-paper · ESP32-C6",
        chip: "ESP32-C6",
        pwr_button: true,
        orientation: Orientation::NONE,
        buttons: &[(Button::Primary, "BOOT"), (Button::Pwr, "PWR")],
    },
    BoardInfo {
        env: "lilygo_t_display_s3",
        name: "T-Display S3",
        product: "LILYGO T-Display S3",
        width: 170,
        height: 320,
        buy_url: "https://lilygo.cc/products/t-display-s3",
        summary: "170×320 · 2 buttons",
        chip: "ESP32-S3",
        pwr_button: true,
        orientation: Orientation::NONE,
        buttons: &[(Button::Primary, "BOOT"), (Button::Pwr, "Button 2")],
    },
    BoardInfo {
        env: "waveshare_lcd_2",
        name: "LCD 2",
        product: "Waveshare ESP32-S3-Touch-LCD-2",
        width: 240,
        height: 320,
        buy_url: "https://www.waveshare.com/esp32-s3-touch-lcd-2.htm?&aff_id=149786",
        summary: "240×320 · touch only",
        chip: "ESP32-S3",
        pwr_button: false,
        orientation: Orientation::NONE,
        buttons: &[],
    },
    BoardInfo {
        env: "m5stack_fire",
        name: "M5Stack FIRE",
        product: "M5Stack FIRE IoT Development Kit (PSRAM) V2.7",
        width: 320,
        height: 240,
        buy_url: "https://shop.m5stack.com/products/m5stack-fire-iot-development-kit-psram-v2-7",
        summary: "320×240 · 3 buttons · no touch",
        chip: "ESP32",
        pwr_button: true,
        orientation: Orientation::NONE,
        buttons: &[(Button::Primary, "A"), (Button::Pwr, "B"), (Button::Secondary, "C")],
    },
    BoardInfo {
        env: "m5stack_core2",
        name: "M5Stack Core2",
        product: "M5Stack Core2 ESP32 IoT Development Kit",
        width: 320,
        height: 240,
        buy_url: "https://shop.m5stack.com/products/m5stack-core2-esp32-iot-development-kit-v1-1",
        summary: "320×240 · touch · 3 touch buttons",
        chip: "ESP32",
        pwr_button: true,
        orientation: Orientation::NONE,
        buttons: &[(Button::Primary, "A"), (Button::Pwr, "B"), (Button::Secondary, "C")],
    },
    BoardInfo {
        env: "m5sticks3",
        name: "M5StickS3",
        product: "M5Stack M5StickS3",
        width: 135,
        height: 240,
        buy_url: "https://shop.m5stack.com/products/m5sticks3-esp32s3-mini-iot-dev-kit",
        summary: "135×240 · no touch",
        chip: "ESP32-S3",
        pwr_button: true,
        orientation: Orientation::NONE,
        buttons: &[(Button::Primary, "A"), (Button::Pwr, "B")],
    },
    BoardInfo {
        env: "esp32_2432s028r",
        name: "CYD 2.8",
        product: "ESP32-2432S028R Cheap Yellow Display",
        width: 240,
        height: 320,
        buy_url: "https://www.amazon.com/dp/B0BVFXR313",
        summary: "240×320 · resistive touch · 1 button",
        chip: "ESP32",
        pwr_button: true,
        orientation: Orientation::fixed(0b0011),
        buttons: &[(Button::Pwr, "BOOT")],
    },
    BoardInfo {
        env: "esp32_2432s024c",
        name: "CYD 2.4",
        product: "ESP32-2432S024C Cheap Yellow Display",
        width: 240,
        height: 320,
        buy_url: "https://www.amazon.com/dp/B0CLGD2DG6",
        summary: "240×320 · capacitive touch · 1 button",
        chip: "ESP32",
        pwr_button: true,
        orientation: Orientation::fixed(0b0011),
        buttons: &[(Button::Pwr, "BOOT")],
    },
    BoardInfo {
        env: "waveshare_amoled_132",
        name: "AMOLED 1.32",
        product: "Waveshare ESP32-S3-Touch-AMOLED-1.32",
        width: 466,
        height: 466,
        buy_url: "https://www.waveshare.com/esp32-s3-touch-amoled-1.32.htm?&aff_id=149786",
        summary: "466×466 · round",
        chip: "ESP32-S3",
        pwr_button: true,
        orientation: Orientation::BUTTON_ALL,
        buttons: &[(Button::Pwr, "PWR")],
    },
    BoardInfo {
        env: "waveshare_amoled_143",
        name: "AMOLED 1.43",
        product: "Waveshare ESP32-S3-Touch-AMOLED-1.43",
        width: 466,
        height: 466,
        buy_url: "https://www.waveshare.com/esp32-s3-touch-amoled-1.43.htm?&aff_id=149786",
        summary: "466×466 · round",
        chip: "ESP32-S3",
        pwr_button: false,
        orientation: Orientation::NONE,
        buttons: &[(Button::Primary, "BOOT")],
    },
    BoardInfo {
        env: "waveshare_amoled_175c",
        name: "AMOLED 1.75C",
        product: "Waveshare ESP32-S3-Touch-AMOLED-1.75C",
        width: 466,
        height: 466,
        buy_url: "https://www.waveshare.com/esp32-s3-touch-amoled-1.75c.htm?aff_id=149786",
        summary: "466×466 · round",
        chip: "ESP32-S3",
        pwr_button: true,
        orientation: Orientation::NONE,
        buttons: &[(Button::Primary, "BOOT"), (Button::Pwr, "PWR")],
    },
    BoardInfo {
        env: "waveshare_amoled_175",
        name: "AMOLED 1.75",
        product: "Waveshare ESP32-S3-Touch-AMOLED-1.75",
        width: 466,
        height: 466,
        buy_url: "https://www.waveshare.com/esp32-s3-touch-amoled-1.75.htm?aff_id=149786",
        summary: "466×466 · round",
        chip: "ESP32-S3",
        pwr_button: true,
        orientation: Orientation::MOTION_ALL,
        buttons: &[(Button::Primary, "BOOT"), (Button::Pwr, "PWR")],
    },
];

/// Look up a board by env.
/// A retired env (a CYD `_landscape` image) finds its board.
pub fn board(env: &str) -> Option<&'static BoardInfo> {
    let env = clawdmeter_flash::manifest::current_env(env);
    BOARDS.iter().chain(&CUSTOM).find(|b| b.env == env)
}

/// The firmware board folder an env builds from. Variant envs share their
/// base board's folder (`<env>_landscape`, and the LCD-2.8C built from the
/// LCD-2.1's folder with `BOARD_LCD28C`), so envs with the same folder are
/// the same hardware family: the Flash page offers them side by side, since
/// a board running the wrong one reports that one's env.
pub fn firmware_folder(env: &str) -> &str {
    match env {
        env if clawdmeter_flash::diy::is_custom(env) => "diy_esp32",
        "waveshare_lcd_28c" => "waveshare_lcd_21",
        env => env.trim_end_matches("_landscape"),
    }
}

impl BoardInfo {
    /// The illustration's asset path (see [`crate::ui::Assets`]).
    pub fn illustration(&self) -> String {
        if clawdmeter_flash::diy::is_custom(self.env) {
            return "boards/diy_esp32.svg".into();
        }
        format!("boards/{}.svg", self.env)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn all_boards() -> impl Iterator<Item = BoardInfo> {
        BOARDS.into_iter().chain(CUSTOM)
    }

    /// `firmware_folder` agrees with the folder each env's `build_src_filter`
    /// includes in platformio.ini (following `extends`), so a new variant
    /// can't be missed or a family split by accident.
    #[test]
    fn firmware_folders_match_platformio() {
        let ini = include_str!("../../../../firmware/platformio.ini");
        let mut folder = std::collections::HashMap::new();
        let mut extends = std::collections::HashMap::new();
        let mut env = None;
        for line in ini.lines() {
            let line = line.trim();
            if line.starts_with('[') {
                env = line.strip_prefix("[env:").and_then(|l| l.strip_suffix(']'));
            } else if let Some(e) = env {
                if let Some(parent) = line.strip_prefix("extends").and_then(|r| r.trim_start().strip_prefix('=')) {
                    extends.insert(e, parent.trim().trim_start_matches("env:"));
                } else if let Some(f) = line.strip_prefix("+<boards/").and_then(|r| r.strip_suffix("/>")) {
                    folder.insert(e, f);
                }
            }
        }
        for b in all_boards() {
            let mut e = b.env;
            while !folder.contains_key(e) {
                e = extends.get(e).unwrap_or_else(|| panic!("{}: no board folder in platformio.ini", b.env));
            }
            assert_eq!(firmware_folder(b.env), folder[e], "{}", b.env);
        }
    }

    #[test]
    fn every_firmware_env_is_listed() {
        let ini = include_str!("../../../../firmware/platformio.ini");
        for line in ini.lines() {
            if let Some(env) = line.strip_prefix("[env:").and_then(|l| l.strip_suffix(']')) {
                if env == "sim" || env == "native" {
                    continue;
                }
                assert!(board(env).is_some(), "{env} missing from BOARDS");
            }
        }
    }

    /// The primary and secondary buttons in `buttons` match the board's
    /// `button_count` in its `caps.cpp` (`1 + BOARD_HAS_SECONDARY_BUTTON`
    /// read from its `board.h`).
    #[test]
    fn button_counts_match_the_firmware() {
        let boards = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../../firmware/src/boards");
        let define = |text: &str, name: &str| -> Option<u8> {
            text.lines().find_map(|l| {
                l.trim().strip_prefix("#define ")?.strip_prefix(name)?.split_whitespace().next()?.parse().ok()
            })
        };
        for b in all_boards() {
            let dir = boards.join(firmware_folder(b.env));
            let caps = std::fs::read_to_string(dir.join("caps.cpp")).unwrap();
            let value = caps.split(".button_count").nth(1).and_then(|r| r.split(',').next()).unwrap();
            let firmware = if value.contains("BOARD_HAS_SECONDARY_BUTTON") {
                let board_h = std::fs::read_to_string(dir.join("board.h")).unwrap();
                1 + define(&board_h, "BOARD_HAS_SECONDARY_BUTTON").unwrap()
            } else {
                value.trim_start_matches([' ', '=']).trim().parse().unwrap()
            };
            let remappable = b.buttons.iter().filter(|(k, _)| *k != Button::Pwr).count();
            assert_eq!(remappable, usize::from(firmware), "{}", b.env);
            // A board whose input HAL never reports a button held has none to remap.
            let input = std::fs::read_to_string(dir.join("input.cpp")).unwrap();
            let squashed: String = input.split_whitespace().collect();
            if squashed.contains("input_hal_is_held(InputButtonbtn){(void)btn;returnfalse;}") {
                assert_eq!(firmware, 0, "{}: button_count counts a button input_hal never reports", b.env);
            }
        }
    }

    /// `pwr_button` matches `has_pwr_button` in the board's `caps.cpp`: the
    /// Device page offers a PWR field (`k3`) only where the firmware reads one.
    #[test]
    fn pwr_buttons_match_the_firmware() {
        let boards = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../../firmware/src/boards");
        for b in all_boards() {
            let caps = std::fs::read_to_string(boards.join(firmware_folder(b.env)).join("caps.cpp")).unwrap();
            let value = caps.split(".has_pwr_button").nth(1).and_then(|r| r.split(',').next()).unwrap();
            let firmware = match value.trim_start_matches([' ', '=']).trim() {
                "true" => true,
                "false" => false,
                other => panic!("{}: has_pwr_button = {other:?}", b.env),
            };
            assert_eq!(b.pwr_button, firmware, "{}", b.env);
        }
    }

    /// `orientation` matches the board's firmware: `caps.cpp` takes
    /// `BOARD_ORIENT_TURNS` / `BOARD_ORIENT_AUTO` from `board.h` on boards
    /// that turn, and leaves both out (0) on the rest.
    #[test]
    fn orientation_matches_the_firmware() {
        let boards = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../../firmware/src/boards");
        let define = |text: &str, name: &str| -> Option<String> {
            text.lines().find_map(|l| {
                let rest = l.trim().strip_prefix("#define ")?.strip_prefix(name)?;
                rest.starts_with(char::is_whitespace).then(|| rest.trim().to_owned())
            })
        };
        for b in all_boards() {
            let dir = boards.join(firmware_folder(b.env));
            let caps = std::fs::read_to_string(dir.join("caps.cpp")).unwrap();
            let board_h = std::fs::read_to_string(dir.join("board.h")).unwrap_or_default();
            if let Some(controller) = clawdmeter_flash::diy::Controller::from_env(b.env) {
                assert!(caps.contains("panel.turns"));
                assert!(caps.contains(".orient_auto  = ORIENT_AUTO_NONE"));
                let supported = controller.panels().fold(0, |mask, panel| mask | panel.turns());
                assert_eq!(b.orientation, Orientation::fixed(supported));
                continue;
            }
            let uses = caps.contains(".orient_turns = BOARD_ORIENT_TURNS");
            assert_eq!(uses, caps.contains(".orient_auto  = BOARD_ORIENT_AUTO"), "{}: caps.cpp sets one field", b.env);
            if !uses {
                assert!(!caps.contains(".orient_turns"), "{}: caps.cpp sets orient_turns some other way", b.env);
                assert_eq!(b.orientation, Orientation::NONE, "{}: the firmware never turns", b.env);
                continue;
            }
            // The LCD-1.54's are conditional on LCD_AUTO_ROTATE (default 1).
            let auto_rotate = define(&board_h, "LCD_AUTO_ROTATE").map(|v| v != "0").unwrap_or(true);
            let turns = define(&board_h, "BOARD_ORIENT_TURNS").expect("BOARD_ORIENT_TURNS");
            let turns = match turns.as_str() {
                "(LCD_AUTO_ROTATE ? 0x0F : 0)" => {
                    if auto_rotate {
                        0x0F
                    } else {
                        0
                    }
                }
                v => u8::from_str_radix(v.trim_start_matches("0x"), 16).unwrap_or_else(|_| panic!("{}: {v}", b.env)),
            };
            let auto = match define(&board_h, "BOARD_ORIENT_AUTO").expect("BOARD_ORIENT_AUTO").as_str() {
                "ORIENT_AUTO_IMU" => AutoSource::MotionSensor,
                "ORIENT_AUTO_BUTTON" => AutoSource::Button,
                "ORIENT_AUTO_NONE" => AutoSource::None,
                "(LCD_AUTO_ROTATE ? ORIENT_AUTO_IMU : ORIENT_AUTO_NONE)" => {
                    if auto_rotate {
                        AutoSource::MotionSensor
                    } else {
                        AutoSource::None
                    }
                }
                v => panic!("{}: BOARD_ORIENT_AUTO {v}", b.env),
            };
            assert_eq!(b.orientation, Orientation { turns, auto }, "{}", b.env);
            // Auto needs a motion sensor where it says so: the board reports one.
            if auto == AutoSource::MotionSensor {
                assert!(caps.contains(".has_imu = true") || caps.contains("BOARD_HAS_IMU"), "{}: no IMU", b.env);
            }
        }
    }

    #[test]
    fn orientation_rules() {
        let fixed = Orientation::fixed(0b1001);
        assert!(!fixed.supports(Rotation::Auto), "no sensor: no Auto");
        assert!(fixed.supports(Rotation::Fixed(3)) && !fixed.supports(Rotation::Fixed(1)));
        assert_eq!(fixed.default_rotation(), Some(Rotation::Fixed(0)));
        assert_eq!(fixed.next_turn(0), 3);
        assert_eq!(fixed.next_turn(3), 0);
        assert_eq!(Orientation::MOTION_ALL.default_rotation(), Some(Rotation::Auto));
        assert_eq!(Orientation::MOTION_ALL.next_turn(3), 0);
        assert_eq!(Orientation::NONE.default_rotation(), None);
        assert!(!Orientation::NONE.any());
    }

    /// One image per physical board: no orientation-only envs, and the
    /// retired ones still find their board.
    #[test]
    fn no_orientation_envs() {
        for b in all_boards() {
            assert!(!b.env.ends_with("_landscape"), "{}", b.env);
        }
        assert_eq!(board("esp32_2432s028r_landscape").map(|b| b.env), Some("esp32_2432s028r"));
        assert_eq!(board("esp32_2432s024c_landscape").map(|b| b.env), Some("esp32_2432s024c"));
    }

    /// Each button once, named, PWR listed exactly where the firmware reads
    /// one, and a secondary only beside a primary (`k2` is the second of
    /// `button_count`).
    #[test]
    fn button_layouts_are_consistent() {
        for b in all_boards() {
            let has = |k: Button| b.buttons.iter().filter(|(x, _)| *x == k).count();
            for k in Button::ALL {
                assert!(has(k) <= 1, "{}: {k:?} listed twice", b.env);
            }
            assert_eq!(has(Button::Pwr) == 1, b.pwr_button, "{}", b.env);
            assert!(has(Button::Secondary) <= has(Button::Primary), "{}", b.env);
            assert!(b.buttons.iter().all(|(_, name)| !name.is_empty()), "{}", b.env);
        }
    }

    #[test]
    fn every_board_has_art_and_a_shop() {
        for b in all_boards() {
            assert!(crate::ui::Assets::get(&b.illustration()).is_some(), "{} has no illustration", b.env);
            assert!(b.buy_url.starts_with("https://"), "{}", b.env);
        }
    }
}
