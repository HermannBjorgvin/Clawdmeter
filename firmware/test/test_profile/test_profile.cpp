#include <unity.h>
#include <stdio.h>
#include "profile_format.h"

using namespace profile;

void setUp(void) {}
void tearDown(void) {}

static void test_usb_record() {
    uint8_t record[HEADER_SIZE + SHA_SIZE] = "CM-PROFILE-1\nwaveshare_amoled_216\n";
    uint8_t hash[SHA_SIZE] = {42};
    char board[MAX_ID + 1];
    TEST_ASSERT_FALSE(decode(record, hash, board));
    memcpy(record + HEADER_SIZE, hash, sizeof(hash));
    TEST_ASSERT_TRUE(decode(record, hash, board));
    TEST_ASSERT_EQUAL_STRING("waveshare_amoled_216", board);
    record[HEADER_SIZE - 1] = 'a';
    TEST_ASSERT_FALSE(decode(record, hash, board));
    record[HEADER_SIZE - 1] = 0;
    record[14] = '\0';
    TEST_ASSERT_FALSE(decode(record, hash, board));
    memset(record + 13, 'x', HEADER_SIZE - 13);
    TEST_ASSERT_FALSE(decode(record, hash, board));
    record[13 + MAX_ID] = '\n';
    memset(record + 14 + MAX_ID, 0, HEADER_SIZE - 14 - MAX_ID);
    TEST_ASSERT_TRUE(decode(record, hash, board));
    TEST_ASSERT_EQUAL_UINT(MAX_ID, strlen(board));
}

static void test_previous_release_identity() {
    const struct { const char* id; const char* digest; } cases[] = {
#define LEGACY(id, hash) {#id, hash},
#include "legacy_boards.def"
#undef LEGACY
    };
    TEST_ASSERT_EQUAL_UINT(25 * 3, sizeof(cases) / sizeof(cases[0]));
    uint8_t hash[SHA_SIZE]{};
    TEST_ASSERT_NULL(legacy_board(hash));
    for (const auto& entry : cases) {
        TEST_ASSERT_EQUAL_UINT(SHA_SIZE * 2, strlen(entry.digest));
        for (size_t i = 0; i < SHA_SIZE; ++i) {
            unsigned int byte;
            TEST_ASSERT_EQUAL_INT(1, sscanf(entry.digest + 2 * i, "%2x", &byte));
            hash[i] = byte;
        }
        TEST_ASSERT_EQUAL_STRING(entry.id, legacy_board(hash));
        hash[SHA_SIZE - 1] ^= 1;
        TEST_ASSERT_NULL(legacy_board(hash));
    }
}

static void test_receipt_matches_only_the_saved_application() {
    uint8_t elf[SHA_SIZE]{1};
    Receipt receipt{};
    memcpy(receipt.digest, elf, sizeof(elf));
    TEST_ASSERT_FALSE(receipt.matches(elf));
    strcpy(receipt.board, "waveshare_amoled_216");
    TEST_ASSERT_TRUE(receipt.matches(elf));
    elf[SHA_SIZE - 1] ^= 1;
    TEST_ASSERT_FALSE(receipt.matches(elf));
    memset(receipt.board, 'x', sizeof(receipt.board));
    TEST_ASSERT_FALSE(receipt.matches(receipt.digest));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_usb_record);
    RUN_TEST(test_previous_release_identity);
    RUN_TEST(test_receipt_matches_only_the_saved_application);
    return UNITY_END();
}
