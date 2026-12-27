//! Screenshots over Bluetooth: the request the app writes, the replies the
//! board notifies, and turning what arrives into a picture. The board's half
//! is `firmware/src/shot_proto.h`; the exchange is described in
//! `docs/protocol.md` ("Screenshots").
//!
//! The app writes SHOT to the OTA characteristic (the owner's, encrypted).
//! The board takes the same snapshot as its serial `screenshot` command,
//! run-length encodes it, and notifies INFO (its size and the encoding's
//! length and CRC-32), then the encoded bytes in DATA frames, in order, on TX.
//! A frame that goes missing (INFO, one in the middle or the last) or a CRC
//! that doesn't match means asking again.

/// The screenshot frames this app speaks (`SHOT_PROTO_VERSION`; INFO's `shot`).
pub const PROTO_VERSION: u32 = 1;

/// SHOT: take a screenshot and send it.
pub const SHOT_FRAME: [u8; 1] = [0x10];

/// A board's reply, notified on TX.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Reply {
    /// The screenshot is taken: `size` encoded bytes follow, whose CRC-32 is
    /// `crc`.
    Info {
        /// Width in pixels.
        width: u16,
        /// Height in pixels.
        height: u16,
        /// Encoded bytes to come.
        size: u32,
        /// CRC-32 of them.
        crc: u32,
    },
    /// Encoded bytes at `offset`.
    Data {
        /// Where they go.
        offset: u32,
        /// The bytes.
        bytes: Vec<u8>,
    },
    /// Refused (a `ShotErr` code, see [`error_message`]).
    Error(u8),
}

/// Whether a TX notification is a screenshot reply (0x90–0x9F), rather than
/// an update reply or a JSON ack.
pub fn is_reply(value: &[u8]) -> bool {
    matches!(value.first(), Some(0x90..=0x9F))
}

impl Reply {
    /// Read one notification.
    pub fn parse(v: &[u8]) -> Option<Reply> {
        let u16_at = |i: usize| v.get(i..i + 2).map(|b| u16::from_le_bytes([b[0], b[1]]));
        let u32_at = |i: usize| v.get(i..i + 4).map(|b| u32::from_le_bytes([b[0], b[1], b[2], b[3]]));
        match *v.first()? {
            0x90 => Some(Reply::Info { width: u16_at(1)?, height: u16_at(3)?, size: u32_at(5)?, crc: u32_at(9)? }),
            0x91 => Some(Reply::Data { offset: u32_at(1)?, bytes: v.get(5..)?.to_vec() }),
            0x92 => Some(Reply::Error(*v.get(1)?)),
            _ => None,
        }
    }
}

/// What an ERROR code means.
pub fn error_message(code: u8) -> &'static str {
    match code {
        1 => "This board can't take screenshots (no PSRAM for one: the C6 boards and the Sunton CYDs).",
        2 => "The board ran out of memory for the screenshot.",
        3 => "The board is installing a firmware update.",
        4 => "The board couldn't draw the screenshot.",
        _ => "The board refused the screenshot.",
    }
}

/// CRC-32 (IEEE 802.3, zlib's).
pub fn crc32(data: &[u8]) -> u32 {
    let mut crc = 0xFFFF_FFFFu32;
    for &b in data {
        crc ^= u32::from(b);
        for _ in 0..8 {
            crc = (crc >> 1) ^ (0xEDB8_8320 & (crc & 1).wrapping_neg());
        }
    }
    !crc
}

/// The most bytes `pixels` pixels can encode to (`shot_rle_bound`): every
/// one as it is, plus a control byte for each 128.
pub fn rle_bound(pixels: usize) -> usize {
    pixels * 2 + pixels.div_ceil(128)
}

/// The largest side a screenshot may have, well past any panel; INFO
/// announcing more is damage, not something to allocate for.
pub const MAX_SIDE: u16 = 2048;

/// Decode `pixels` RGB565 pixels from the board's runs: a control byte below
/// 0x80 is that many plus one pixels as they are, one from 0x80 the next
/// pixel repeated `c - 0x80 + 2` times. `None` if it's cut short, runs past
/// `pixels` or leaves some unfilled.
pub fn decode(encoded: &[u8], pixels: usize) -> Option<Vec<u16>> {
    let mut out = Vec::with_capacity(pixels);
    let mut i = 0;
    let px = |i: usize| encoded.get(i..i + 2).map(|b| u16::from_le_bytes([b[0], b[1]]));
    while i < encoded.len() {
        let c = encoded[i];
        i += 1;
        if c < 0x80 {
            for _ in 0..=c {
                out.push(px(i)?);
                i += 2;
            }
        } else {
            let v = px(i)?;
            i += 2;
            out.extend(std::iter::repeat_n(v, usize::from(c - 0x80) + 2));
        }
        if out.len() > pixels {
            return None;
        }
    }
    (out.len() == pixels).then_some(out)
}

/// A screenshot as the board drew it.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Screenshot {
    /// Width in pixels.
    pub width: u16,
    /// Height in pixels.
    pub height: u16,
    /// RGB565, rows top to bottom.
    pub pixels: Vec<u16>,
}

impl Screenshot {
    /// 8-bit RGB, three bytes a pixel. The 5- and 6-bit channels are widened
    /// by repeating their high bits, as the serial capture
    /// (`.claude/skills/capturing-device-screenshots/scripts/screenshot.py`)
    /// does, so both give the same picture.
    pub fn to_rgb8(&self) -> Vec<u8> {
        let mut out = Vec::with_capacity(self.pixels.len() * 3);
        for &v in &self.pixels {
            let (r, g, b) = ((v >> 11) as u8, ((v >> 5) & 63) as u8, (v & 31) as u8);
            out.extend([(r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)]);
        }
        out
    }

    /// The picture as a PNG file's bytes.
    pub fn to_png(&self) -> Result<Vec<u8>, png::EncodingError> {
        let mut out = Vec::new();
        let mut enc = png::Encoder::new(&mut out, u32::from(self.width), u32::from(self.height));
        enc.set_color(png::ColorType::Rgb);
        enc.set_depth(png::BitDepth::Eight);
        enc.write_header()?.write_image_data(&self.to_rgb8())?;
        Ok(out)
    }
}

/// Collects one screenshot's DATA frames, from its INFO on.
#[derive(Debug)]
pub struct Receiver {
    width: u16,
    height: u16,
    size: u32,
    crc: u32,
    bytes: Vec<u8>,
}

/// Why what arrived isn't a picture.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Damage {
    /// INFO went missing: the bytes came without it.
    NoInfo,
    /// INFO announced a size no screenshot has.
    BadInfo,
    /// A frame went missing: the bytes from here on didn't come.
    Gap(u32),
    /// The CRC doesn't match the bytes.
    Checksum,
    /// The bytes don't decode to the picture INFO announced.
    Undecodable,
}

impl Receiver {
    /// For the screenshot INFO announced, if it's one a board could send.
    pub fn new(width: u16, height: u16, size: u32, crc: u32) -> Result<Self, Damage> {
        let sides = 1..=MAX_SIDE;
        let pixels = usize::from(width) * usize::from(height);
        if !sides.contains(&width) || !sides.contains(&height) || size as usize > rle_bound(pixels) {
            return Err(Damage::BadInfo);
        }
        Ok(Receiver { width, height, size, crc, bytes: Vec::with_capacity(size as usize) })
    }

    /// The bytes so far.
    pub fn have(&self) -> u32 {
        self.bytes.len() as u32
    }

    /// Take a DATA frame. Frames come in order; one that starts past the
    /// bytes so far means one went missing. One that only repeats bytes
    /// already here changes nothing.
    pub fn take(&mut self, offset: u32, bytes: &[u8]) -> Result<(), Damage> {
        let have = self.bytes.len();
        let at = offset as usize;
        if at > have {
            return Err(Damage::Gap(have as u32));
        }
        let room = (self.size as usize).saturating_sub(have);
        let new = bytes.get(have - at..).unwrap_or(&[]);
        self.bytes.extend_from_slice(&new[..new.len().min(room)]);
        Ok(())
    }

    /// Every byte INFO announced is here.
    pub fn complete(&self) -> bool {
        self.bytes.len() >= self.size as usize
    }

    /// Check and decode the whole screenshot.
    pub fn finish(self) -> Result<Screenshot, Damage> {
        if !self.complete() {
            return Err(Damage::Gap(self.bytes.len() as u32));
        }
        if crc32(&self.bytes) != self.crc {
            return Err(Damage::Checksum);
        }
        let pixels = usize::from(self.width) * usize::from(self.height);
        let pixels = decode(&self.bytes, pixels).ok_or(Damage::Undecodable)?;
        Ok(Screenshot { width: self.width, height: self.height, pixels })
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// `firmware/test/test_shot`'s golden vector: the board encodes these
    /// pixels to exactly these bytes.
    const GOLDEN_PIXELS: [u16; 8] = [0x1234, 0x1234, 0x1234, 0xABCD, 0x0001, 0x0001, 0xFFFF, 0x0F0F];
    const GOLDEN: [u8; 14] = [0x81, 0x34, 0x12, 0x00, 0xCD, 0xAB, 0x80, 0x01, 0x00, 0x01, 0xFF, 0xFF, 0x0F, 0x0F];
    const GOLDEN_CRC: u32 = 0xBC02_8E35;

    #[test]
    fn decodes_the_boards_golden_vector() {
        assert_eq!(decode(&GOLDEN, 8).unwrap(), GOLDEN_PIXELS);
        assert_eq!(crc32(&GOLDEN), GOLDEN_CRC);
        assert_eq!(crc32(b"123456789"), 0xCBF4_3926);
    }

    #[test]
    fn decode_refuses_damage() {
        assert_eq!(decode(&[0xFF, 0x00, 0x0F], 129).unwrap(), vec![0x0F00; 129]);
        assert!(decode(&GOLDEN, 7).is_none(), "runs past the end");
        assert!(decode(&GOLDEN, 9).is_none(), "leaves a pixel unfilled");
        assert!(decode(&GOLDEN[..13], 8).is_none(), "cut short in literals");
        assert!(decode(&GOLDEN[..2], 3).is_none(), "cut short in a repeat");
    }

    #[test]
    fn parses_replies() {
        let info = [0x90, 0xE0, 0x01, 0x70, 0x01, 0x45, 0x23, 0x01, 0x00, 0x26, 0x39, 0xF4, 0xCB];
        assert_eq!(Reply::parse(&info), Some(Reply::Info { width: 480, height: 368, size: 0x12345, crc: 0xCBF4_3926 }));
        assert_eq!(
            Reply::parse(&[0x91, 0x01, 0x02, 0, 0, 7, 8]),
            Some(Reply::Data { offset: 0x201, bytes: vec![7, 8] })
        );
        assert_eq!(Reply::parse(&[0x92, 3]), Some(Reply::Error(3)));
        assert_eq!(Reply::parse(&info[..12]), None);
        assert_eq!(Reply::parse(&[0x92]), None);
        assert!(is_reply(&[0x91]) && !is_reply(&[0x85, 4]) && !is_reply(b"{\"ack\":true}"));
        // The update parser leaves them alone, so an older app ignores them.
        assert_eq!(crate::ota::Reply::parse(&info), None);
    }

    fn golden_receiver() -> Receiver {
        Receiver::new(8, 1, GOLDEN.len() as u32, GOLDEN_CRC).unwrap()
    }

    #[test]
    fn receiver_refuses_an_impossible_info() {
        assert_eq!(rle_bound(480 * 480), 462_600);
        assert!(Receiver::new(480, 480, 462_600, 0).is_ok());
        assert_eq!(Receiver::new(480, 480, 462_601, 0).unwrap_err(), Damage::BadInfo);
        assert_eq!(Receiver::new(0, 480, 10, 0).unwrap_err(), Damage::BadInfo);
        assert_eq!(Receiver::new(u16::MAX, u16::MAX, u32::MAX, 0).unwrap_err(), Damage::BadInfo);
    }

    #[test]
    fn receiver_assembles_frames() {
        let mut r = golden_receiver();
        r.take(0, &GOLDEN[..5]).unwrap();
        r.take(2, &GOLDEN[2..9]).unwrap(); // a repeat that overlaps
        assert!(!r.complete());
        r.take(9, &GOLDEN[9..]).unwrap();
        assert!(r.complete());
        let shot = r.finish().unwrap();
        assert_eq!((shot.width, shot.height), (8, 1));
        assert_eq!(shot.pixels, GOLDEN_PIXELS);
    }

    #[test]
    fn receiver_reports_a_gap_and_damage() {
        let mut r = golden_receiver();
        r.take(0, &GOLDEN[..5]).unwrap();
        assert_eq!(r.take(9, &GOLDEN[9..]), Err(Damage::Gap(5)));
        assert_eq!(r.finish().unwrap_err(), Damage::Gap(5));

        let mut bad = GOLDEN;
        bad[4] ^= 1;
        let mut r = golden_receiver();
        r.take(0, &bad).unwrap();
        assert_eq!(r.finish().unwrap_err(), Damage::Checksum);

        let mut r = Receiver::new(9, 1, GOLDEN.len() as u32, GOLDEN_CRC).unwrap();
        r.take(0, &GOLDEN).unwrap();
        assert_eq!(r.finish().unwrap_err(), Damage::Undecodable);
    }

    #[test]
    fn colours_match_the_serial_capture() {
        let shot = Screenshot { width: 3, height: 1, pixels: vec![0xFFFF, 0x0000, 0xD8A7] };
        // 0xD8A7: r 27, g 5, b 7 → 222, 20, 57 (high bits repeated low).
        assert_eq!(shot.to_rgb8(), vec![255, 255, 255, 0, 0, 0, 222, 20, 57]);
        let png = shot.to_png().unwrap();
        assert_eq!(&png[..8], b"\x89PNG\r\n\x1a\n");
    }
}
