// shot_proto: the screenshot frames and the run-length encoding.
//   pio test -d firmware -e native -f test_shot
#include <unity.h>
#include <string.h>
#include <vector>
#include "shot_proto.h"

void setUp(void) {}
void tearDown(void) {}

static std::vector<uint8_t> pixels(const std::vector<uint16_t>& px) {
    std::vector<uint8_t> out;
    for (uint16_t v : px) {
        out.push_back((uint8_t)v);
        out.push_back((uint8_t)(v >> 8));
    }
    return out;
}

static std::vector<uint8_t> encode(const std::vector<uint16_t>& px) {
    const std::vector<uint8_t> raw = pixels(px);
    std::vector<uint8_t> out(shot_rle_bound(px.size()));
    out.resize(shot_rle_encode(raw.data(), px.size(), out.data()));
    return out;
}

static void round_trip(const std::vector<uint16_t>& px) {
    const std::vector<uint8_t> raw = pixels(px);
    const std::vector<uint8_t> enc = encode(px);
    TEST_ASSERT_TRUE(enc.size() <= shot_rle_bound(px.size()));
    std::vector<uint8_t> back(raw.size());
    TEST_ASSERT_TRUE(shot_rle_decode(enc.data(), enc.size(), back.data(), px.size()));
    TEST_ASSERT_EQUAL_MEMORY(raw.data(), back.data(), raw.size());
}

// The same bytes are in clawdmeter-ble's shot.rs tests, so the two sides
// agree on the format, not just with themselves.
static void test_golden_vector(void) {
    const std::vector<uint8_t> enc = encode({0x1234, 0x1234, 0x1234, 0xABCD, 0x0001, 0x0001, 0xFFFF, 0x0F0F});
    const uint8_t want[] = {0x81, 0x34, 0x12, 0x00, 0xCD, 0xAB, 0x80, 0x01, 0x00, 0x01, 0xFF, 0xFF, 0x0F, 0x0F};
    TEST_ASSERT_EQUAL_UINT32(sizeof(want), enc.size());
    TEST_ASSERT_EQUAL_MEMORY(want, enc.data(), sizeof(want));
    TEST_ASSERT_EQUAL_HEX32(0xBC028E35, shot_crc32(want, sizeof(want)));
}

static void test_long_runs_split(void) {
    // 130 of one pixel: a repeat of 129, then one literal.
    const std::vector<uint8_t> rep = encode(std::vector<uint16_t>(130, 0x0F00));
    const uint8_t want_rep[] = {0xFF, 0x00, 0x0F, 0x00, 0x00, 0x0F};
    TEST_ASSERT_EQUAL_UINT32(sizeof(want_rep), rep.size());
    TEST_ASSERT_EQUAL_MEMORY(want_rep, rep.data(), sizeof(want_rep));
    // 129 different pixels: literals of 128 and 1.
    std::vector<uint16_t> ramp;
    for (int i = 0; i < 129; i++) ramp.push_back((uint16_t)i);
    const std::vector<uint8_t> lit = encode(ramp);
    TEST_ASSERT_EQUAL_UINT32(1 + 256 + 1 + 2, lit.size());
    TEST_ASSERT_EQUAL_UINT8(0x7F, lit[0]);
    TEST_ASSERT_EQUAL_UINT8(0x00, lit[257]);
    round_trip(ramp);
}

static void test_round_trips(void) {
    round_trip({0x1234});
    round_trip({0x1234, 0x1234});
    round_trip({1, 2, 2, 3, 3, 3, 4, 5, 5});
    // A screen-like mix: flat runs, anti-aliased edges, a run at the very end.
    std::vector<uint16_t> screen;
    uint32_t seed = 7;
    for (int row = 0; row < 40; row++) {
        for (int x = 0; x < 480; x++) {
            seed = seed * 1103515245u + 12345u;
            const bool edge = (x % 37) < 3;
            screen.push_back(edge ? (uint16_t)(seed >> 16) : (uint16_t)(row < 20 ? 0x0000 : 0x18E3));
        }
    }
    round_trip(screen);
    // The worst case: no two neighbours alike stays within the bound.
    std::vector<uint16_t> noise;
    for (int i = 0; i < 1000; i++) noise.push_back((uint16_t)(i * 7919));
    round_trip(noise);
    TEST_ASSERT_EQUAL_UINT32(1000 * 2 + 8, encode(noise).size());
}

static void test_decode_rejects_bad_input(void) {
    const uint8_t ok[] = {0x81, 0x34, 0x12};
    uint8_t out[16];
    TEST_ASSERT_TRUE(shot_rle_decode(ok, sizeof(ok), out, 3));
    TEST_ASSERT_FALSE(shot_rle_decode(ok, sizeof(ok), out, 4));       // pixels left unfilled
    TEST_ASSERT_FALSE(shot_rle_decode(ok, sizeof(ok), out, 2));       // runs past the end
    TEST_ASSERT_FALSE(shot_rle_decode(ok, 2, out, 3));                // cut short in a repeat
    const uint8_t lit[] = {0x01, 0x01, 0x00, 0x02};
    TEST_ASSERT_FALSE(shot_rle_decode(lit, sizeof(lit), out, 2));     // cut short in literals
}

static void test_frames(void) {
    TEST_ASSERT_EQUAL_HEX32(0xCBF43926, shot_crc32((const uint8_t*)"123456789", 9));
    uint8_t info[SHOT_INFO_LEN];
    TEST_ASSERT_EQUAL_UINT32(SHOT_INFO_LEN, shot_info_frame(info, 480, 368, 0x00012345, 0xCBF43926));
    const uint8_t want[] = {0x90, 0xE0, 0x01, 0x70, 0x01, 0x45, 0x23, 0x01, 0x00, 0x26, 0x39, 0xF4, 0xCB};
    TEST_ASSERT_EQUAL_MEMORY(want, info, sizeof(want));
    uint8_t data[SHOT_DATA_HEADER];
    shot_data_header(data, 0x0201);
    const uint8_t want_data[] = {0x91, 0x01, 0x02, 0x00, 0x00};
    TEST_ASSERT_EQUAL_MEMORY(want_data, data, sizeof(want_data));
    uint8_t err[2];
    TEST_ASSERT_EQUAL_UINT32(2, shot_error_frame(err, SHOT_ERR_BUSY));
    TEST_ASSERT_EQUAL_UINT8(0x92, err[0]);
    TEST_ASSERT_EQUAL_UINT8(3, err[1]);
    // A notification holds MTU - 3 bytes, less the header.
    TEST_ASSERT_EQUAL_UINT32(15, shot_chunk_size(23));
    TEST_ASSERT_EQUAL_UINT32(15, shot_chunk_size(0));
    TEST_ASSERT_EQUAL_UINT32(239, shot_chunk_size(247));
    TEST_ASSERT_EQUAL_UINT32(507, shot_chunk_size(1000));
    // Screenshot frames on the OTA characteristic, apart from the update's.
    TEST_ASSERT_TRUE(shot_is_op(SHOT_OP_TAKE));
    for (uint8_t op = 0x01; op <= 0x04; op++) TEST_ASSERT_FALSE(shot_is_op(op));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_golden_vector);
    RUN_TEST(test_long_runs_split);
    RUN_TEST(test_round_trips);
    RUN_TEST(test_decode_rejects_bad_input);
    RUN_TEST(test_frames);
    return UNITY_END();
}
