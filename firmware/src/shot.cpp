#include "shot.h"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <string.h>

#include "ble.h"
#include "ota.h"
#include "screenshot.h"
#include "shot_proto.h"

static const uint16_t NO_CONN = 0xFFFF;
// At most this many notifications a loop pass.
static const int FRAMES_PER_TICK = 16;
// A connection that takes no notification for this long is given up on.
static const uint32_t STALL_MS = 10000;

// Set on the NimBLE host task, taken by the loop.
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static bool req = false;
static uint16_t req_conn = NO_CONN, req_mtu = 23;
static uint16_t gone_conn = NO_CONN;

// The loop's: the encoded screenshot being sent.
static uint8_t* enc = nullptr;
static uint32_t enc_len = 0, sent = 0;
static uint16_t conn = NO_CONN;
static size_t chunk = 0;
static uint8_t info[SHOT_INFO_LEN];
static bool info_due = false;
static uint32_t moved_at = 0, started_at = 0;

void shot_on_frame(const uint8_t* data, size_t len, uint16_t c, uint16_t mtu) {
    if (len == 0 || data[0] != SHOT_OP_TAKE) return;
    portENTER_CRITICAL(&lock);
    req = true;
    req_conn = c;
    req_mtu = mtu;
    portEXIT_CRITICAL(&lock);
}

void shot_on_disconnect(uint16_t c) {
    portENTER_CRITICAL(&lock);
    if (req && req_conn == c) req = false;
    gone_conn = c;
    portEXIT_CRITICAL(&lock);
}

static void stop(const char* why) {
    if (why) Serial.printf("shot: stopped (%s)\n", why);
    if (enc) heap_caps_free(enc);
    enc = nullptr;
    enc_len = sent = 0;
    conn = NO_CONN;
    info_due = false;
}

static void refuse(uint16_t c, ShotErr code) {
    uint8_t out[2];
    ble_tx_reply(out, shot_error_frame(out, code), c);
    Serial.printf("shot: refused (error %u)\n", (unsigned)code);
}

static void start(uint16_t c, uint16_t mtu) {
    stop(nullptr);   // a new request replaces one still going
    if (!screenshot_supported()) return refuse(c, SHOT_ERR_UNSUPPORTED);
    if (ota_active()) return refuse(c, SHOT_ERR_BUSY);
    started_at = millis();
    Screenshot s = screenshot_take();
    if (!s.pixels) return refuse(c, s.no_memory ? SHOT_ERR_NO_MEMORY : SHOT_ERR_SNAPSHOT);
    const size_t px = (size_t)s.w * s.h;
    enc = (uint8_t*)heap_caps_malloc(shot_rle_bound(px), MALLOC_CAP_SPIRAM);
    if (!enc) {
        screenshot_free(s);
        return refuse(c, SHOT_ERR_NO_MEMORY);
    }
    enc_len = (uint32_t)shot_rle_encode(s.pixels, px, enc);
    screenshot_free(s);
    shot_info_frame(info, s.w, s.h, enc_len, shot_crc32(enc, enc_len));
    info_due = true;
    conn = c;
    chunk = shot_chunk_size(mtu);
    sent = 0;
    moved_at = millis();
    Serial.printf("shot: %ux%u, %lu bytes encoded in %lu ms, %u-byte frames\n", (unsigned)s.w, (unsigned)s.h,
                  (unsigned long)enc_len, (unsigned long)(millis() - started_at), (unsigned)chunk);
}

// Send what the link takes now; a notification it can't queue goes again
// on the next pass.
static void pump(void) {
    uint8_t frame[SHOT_DATA_HEADER + 512];
    for (int i = 0; i < FRAMES_PER_TICK; i++) {
        if (info_due) {
            if (!ble_tx_reply(info, SHOT_INFO_LEN, conn)) break;
            info_due = false;
            moved_at = millis();
            continue;
        }
        if (sent >= enc_len) {
            Serial.printf("shot: sent %lu bytes in %lu ms\n", (unsigned long)enc_len,
                          (unsigned long)(millis() - started_at));
            stop(nullptr);
            return;
        }
        const size_t n = enc_len - sent < chunk ? enc_len - sent : chunk;
        shot_data_header(frame, sent);
        memcpy(frame + SHOT_DATA_HEADER, enc + sent, n);
        if (!ble_tx_reply(frame, SHOT_DATA_HEADER + n, conn)) break;
        sent += (uint32_t)n;
        moved_at = millis();
    }
    if (millis() - moved_at > STALL_MS) stop("the link stopped taking notifications");
}

void shot_tick(void) {
    bool take = false;
    uint16_t c = NO_CONN, mtu = 23, gone;
    portENTER_CRITICAL(&lock);
    if (req) {
        take = true;
        c = req_conn;
        mtu = req_mtu;
        req = false;
    }
    gone = gone_conn;
    gone_conn = NO_CONN;
    portEXIT_CRITICAL(&lock);
    if (gone != NO_CONN && gone == conn) stop("the link dropped");
    if (take) start(c, mtu);
    if (conn != NO_CONN) pump();
}
