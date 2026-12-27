#pragma once
// ESP-IDF boundary for profile_store.cpp. The host supplies the USB digest
// and the verified legacy application hash. Slot and NVS state survive a boot.
#include <cassert>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include <sdkconfig.h>
#include <esp_flash.h>

inline struct { void begin(int) {} void println(const char*) {} } Serial;
enum class BootExit { Stop, Rollback };
inline void delay(int) { throw BootExit::Stop; }
[[noreturn]] inline void esp_restart() { throw BootExit::Rollback; }
inline int esp_ota_mark_app_invalid_rollback_and_reboot() { return -1; } // exercise restart fallback
inline size_t strlcpy(char* d, const char* s, size_t n) { return snprintf(d, n, "%s", s); }

using esp_ota_img_states_t = int;
using esp_partition_type_t = int;
using esp_partition_subtype_t = int;
constexpr int ESP_PARTITION_TYPE_APP = 0, ESP_PARTITION_SUBTYPE_APP_OTA_0 = 16, ESP_OTA_IMG_PENDING_VERIFY = 1;
struct esp_app_desc_t { uint8_t app_elf_sha256[32]; };
struct esp_partition_t {
    int subtype;
    uint32_t size = 4096, address = 0;
    esp_app_desc_t desc{};
};
inline esp_partition_t slots[2] = {{16}, {17}}, preset{0};
inline int running, state;
inline bool usb = true;
inline uint8_t record[96], digest[32], old_hash[32];

inline auto esp_ota_get_running_partition() { return &slots[running]; }
inline int esp_ota_get_state_partition(const esp_partition_t*, int* value) { *value = state; return ESP_OK; }
inline unsigned esp_ota_get_app_partition_count() { return configured == (4 << 20) ? 1 : 2; }
inline auto esp_partition_find_first(int kind, int type, const char*) {
    if (kind == ESP_PARTITION_TYPE_APP) return &slots[type - ESP_PARTITION_SUBTYPE_APP_OTA_0];
    return usb ? &preset : nullptr;
}
inline auto esp_ota_get_next_update_partition(const esp_partition_t*) { return &slots[1 - running]; }
inline int esp_ota_get_partition_description(const esp_partition_t* slot, esp_app_desc_t* desc) {
    *desc = slot->desc;
    return ESP_OK;
}
inline int esp_partition_get_sha256(const esp_partition_t* source, uint8_t* out) {
    assert(source == &slots[1 - running]);
    memcpy(out, old_hash, sizeof(old_hash));
    return ESP_OK;
}
inline int esp_partition_read(const esp_partition_t*, int, void* out, size_t n) {
    assert(n == sizeof(record));
    memcpy(out, record, n);
    return ESP_OK;
}
inline int mbedtls_sha256(const uint8_t*, size_t n, uint8_t* out, int) {
    assert(n == 64);
    memcpy(out, digest, sizeof(digest));
    return 0;
}

inline std::map<std::string, std::vector<uint8_t>> nvs;
inline bool fail_write, fail_read;
struct Preferences {
    bool begin(const char*, bool) { return true; }
    void end() {}
    size_t getBytes(const char* key, void* dest, size_t n) {
        if (fail_read || nvs[key].size() != n) return 0;
        memcpy(dest, nvs[key].data(), n);
        return n;
    }
    size_t putBytes(const char* key, const void* data, size_t n) {
        if (fail_write) return 0;
        const auto* bytes = static_cast<const uint8_t*>(data);
        nvs[key].assign(bytes, bytes + n);
        return n;
    }
};
