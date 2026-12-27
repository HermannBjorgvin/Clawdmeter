#include "shot_proto.h"

#include <string.h>

static const size_t LITERAL_MAX = 128;
static const size_t REPEAT_MIN = 2;
static const size_t REPEAT_MAX = 129;

static inline uint16_t px_at(const uint8_t* p, size_t i) {
    return (uint16_t)(p[2 * i] | (p[2 * i + 1] << 8));
}

static void put_le16(uint8_t* p, uint16_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put_le32(uint8_t* p, uint32_t v) {
    for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i));
}

size_t shot_rle_bound(size_t pixels) {
    // All literals: a control byte per 128 pixels.
    return pixels * 2 + (pixels + LITERAL_MAX - 1) / LITERAL_MAX;
}

size_t shot_rle_encode(const uint8_t* rgb565, size_t pixels, uint8_t* out) {
    size_t o = 0, i = 0;
    while (i < pixels) {
        // A repeat where two or more pixels match.
        size_t run = 1;
        const uint16_t v = px_at(rgb565, i);
        while (i + run < pixels && run < REPEAT_MAX && px_at(rgb565, i + run) == v) run++;
        if (run >= REPEAT_MIN) {
            out[o++] = (uint8_t)(0x80 + run - REPEAT_MIN);
            put_le16(out + o, v);
            o += 2;
            i += run;
            continue;
        }
        // Literals up to the next pair of equal pixels.
        size_t n = 1;
        while (i + n < pixels && n < LITERAL_MAX &&
               !(i + n + 1 < pixels && px_at(rgb565, i + n) == px_at(rgb565, i + n + 1)))
            n++;
        out[o++] = (uint8_t)(n - 1);
        memcpy(out + o, rgb565 + 2 * i, 2 * n);
        o += 2 * n;
        i += n;
    }
    return o;
}

bool shot_rle_decode(const uint8_t* in, size_t len, uint8_t* rgb565, size_t pixels) {
    size_t i = 0, px = 0;
    while (i < len) {
        const uint8_t c = in[i++];
        if (c < 0x80) {
            const size_t n = (size_t)c + 1;
            if (px + n > pixels || i + 2 * n > len) return false;
            memcpy(rgb565 + 2 * px, in + i, 2 * n);
            i += 2 * n;
            px += n;
        } else {
            const size_t n = (size_t)(c - 0x80) + REPEAT_MIN;
            if (px + n > pixels || i + 2 > len) return false;
            for (size_t k = 0; k < n; k++) memcpy(rgb565 + 2 * (px + k), in + i, 2);
            i += 2;
            px += n;
        }
    }
    return px == pixels;
}

uint32_t shot_crc32(const uint8_t* data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

size_t shot_info_frame(uint8_t out[SHOT_INFO_LEN], uint16_t w, uint16_t h, uint32_t size, uint32_t crc) {
    out[0] = SHOT_REPLY_INFO;
    put_le16(out + 1, w);
    put_le16(out + 3, h);
    put_le32(out + 5, size);
    put_le32(out + 9, crc);
    return SHOT_INFO_LEN;
}

size_t shot_error_frame(uint8_t out[2], ShotErr code) {
    out[0] = SHOT_REPLY_ERROR;
    out[1] = (uint8_t)code;
    return 2;
}

size_t shot_data_header(uint8_t out[SHOT_DATA_HEADER], uint32_t offset) {
    out[0] = SHOT_REPLY_DATA;
    put_le32(out + 1, offset);
    return SHOT_DATA_HEADER;
}

size_t shot_chunk_size(uint16_t mtu) {
    // The smallest ATT MTU is 23; NimBLE's largest notification is 512 bytes.
    if (mtu < 23) mtu = 23;
    if (mtu > 515) mtu = 515;
    return (size_t)mtu - 3 - SHOT_DATA_HEADER;
}
