#pragma once

#include <stdint.h>
#include <string.h>

namespace profile {

constexpr size_t MAX_ID = 40;  // same limit as OTA BEGIN
constexpr size_t HEADER_SIZE = 64;
constexpr size_t SHA_SIZE = 32;

// Published slot sizes in bytes. A 4 MiB layout has one application.
constexpr uint32_t slot_size(uint8_t mb) {
    return mb == 4 ? 0x300000 : mb == 8 ? 0x330000 : mb == 16 ? 0x640000 : mb == 32 ? 0xc80000 : 0;
}

// Firmware, release tooling and the desktop agree on this fixed USB record.
// Do not accept a truncated name, embedded newline or nonzero padding.
inline bool decode(const uint8_t* record, const uint8_t* computed_sha, char (&id)[MAX_ID + 1]) {
    constexpr char prefix[] = "CM-PROFILE-1\n";
    constexpr size_t start = sizeof(prefix) - 1;
    if (memcmp(record, prefix, start) != 0 || memcmp(record + HEADER_SIZE, computed_sha, SHA_SIZE) != 0)
        return false;
    size_t end = start;
    while (end < HEADER_SIZE && record[end] != '\n') {
        const auto c = record[end++];
        if (c != '_' && !(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9')) return false;
    }
    if (end == start || end - start > MAX_ID) return false;
    for (size_t i = end + 1; i < HEADER_SIZE; ++i)
        if (record[i] != 0) return false;
    memcpy(id, record + start, end - start);
    id[end - start] = 0;
    return true;
}

// An OTA install cannot add a partition. Associate the preset with a
// specific verified image in each slot. A power loss before ESP-IDF
// confirms a new app must leave the previous slot's receipt intact.
struct Receipt {
    uint8_t digest[SHA_SIZE];
    char board[MAX_ID + 1];

    bool matches(const uint8_t* sha) const {
        return board[0] && board[MAX_ID] == 0 && memcmp(digest, sha, SHA_SIZE) == 0;
    }
};

inline const char* legacy_board(const uint8_t* digest) {
    static const struct { const char* hash; const char* board; } known[] = {
#define LEGACY(board, hash) {hash, #board},
#include "legacy_boards.def"
#undef LEGACY
    };
    constexpr char hex[] = "0123456789abcdef";
    char text[SHA_SIZE * 2];
    for (size_t i = 0; i < SHA_SIZE; ++i) {
        text[i * 2] = hex[digest[i] >> 4];
        text[i * 2 + 1] = hex[digest[i] & 15];
    }
    for (const auto& entry : known)
        if (memcmp(text, entry.hash, sizeof(text)) == 0) return entry.board;
    return nullptr;
}

} // namespace profile
