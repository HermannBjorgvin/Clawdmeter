#pragma once
// Screenshots over Bluetooth: the wire format and the encoder, pure (no
// Arduino, no ESP-IDF) so the native tests cover it:
//   pio test -d firmware -e native -f test_shot
// shot.cpp takes the snapshot and sends it; the protocol is in
// docs/protocol.md ("Screenshots").
//
// The request shares the OTA characteristic, which takes writes only from
// a paired computer over an encrypted link (ble.cpp OtaCallbacks):
//   SHOT  0x10                take a screenshot and send it
// The replies go out on TX to that connection alone. Their first byte is
// 0x90 or above, apart from the update replies (0x81-0x87):
//   INFO  0x90 | u16 width | u16 height | u32 encoded bytes | u32 CRC-32 of them
//   DATA  0x91 | u32 offset | encoded bytes
//   ERROR 0x92 | u8 code
// DATA frames come in order, back to back, until every byte is out; one
// missing or a CRC that doesn't match means asking again (SHOT starts over).
//
// The encoded image is the RGB565 framebuffer the serial `screenshot` dumps
// (little-endian pixels, rows top to bottom), as runs:
//   0x00-0x7F n: n + 1 pixels follow as they are (2 bytes each)
//   0x80-0xFF n: the next pixel, repeated n - 0x80 + 2 times
// A run never crosses the end of the image; rows can share one.
#include <stddef.h>
#include <stdint.h>

// Bumped when the frames above change incompatibly; the INFO
// characteristic reports it as `shot` (0: no screenshots over Bluetooth).
#define SHOT_PROTO_VERSION 1

#define SHOT_INFO_LEN   13
#define SHOT_DATA_HEADER 5   // reply + u32 offset

enum ShotOp : uint8_t {
    SHOT_OP_TAKE = 0x10,
};

enum ShotReply : uint8_t {
    SHOT_REPLY_INFO  = 0x90,
    SHOT_REPLY_DATA  = 0x91,
    SHOT_REPLY_ERROR = 0x92,
};

// ERROR codes. The app maps them to messages (clawdmeter-ble's shot.rs).
enum ShotErr : uint8_t {
    SHOT_ERR_UNSUPPORTED = 1,  // no PSRAM for the snapshot (the C6 boards, the Sunton CYDs)
    SHOT_ERR_NO_MEMORY   = 2,  // the snapshot or its encoding didn't fit
    SHOT_ERR_BUSY        = 3,  // a firmware update is running
    SHOT_ERR_SNAPSHOT    = 4,  // LVGL couldn't draw the snapshot
};

// Whether a frame written to the OTA characteristic is a screenshot one.
static inline bool shot_is_op(uint8_t op) { return (op & 0xF0) == 0x10; }

// The most bytes shot_rle_encode() can write for `pixels` pixels.
size_t shot_rle_bound(size_t pixels);
// Encode `pixels` little-endian RGB565 pixels into `out` (shot_rle_bound()
// bytes at least). Returns the bytes written.
size_t shot_rle_encode(const uint8_t* rgb565, size_t pixels, uint8_t* out);
// Decode into `pixels` little-endian RGB565 pixels. False if `in` is cut
// short, runs past `pixels`, or leaves some unfilled.
bool shot_rle_decode(const uint8_t* in, size_t len, uint8_t* rgb565, size_t pixels);

// CRC-32 (IEEE 802.3, zlib's crc32), so the app can check what arrived.
uint32_t shot_crc32(const uint8_t* data, size_t len);

// The reply frames; each returns its length.
size_t shot_info_frame(uint8_t out[SHOT_INFO_LEN], uint16_t w, uint16_t h, uint32_t size, uint32_t crc);
size_t shot_error_frame(uint8_t out[2], ShotErr code);
// DATA: the header for the bytes at `offset`; the caller appends them.
size_t shot_data_header(uint8_t out[SHOT_DATA_HEADER], uint32_t offset);
// How many encoded bytes one DATA notification carries over a link with
// this ATT MTU (a notification holds MTU - 3 bytes).
size_t shot_chunk_size(uint16_t mtu);
