#include "profile_store.h"

#include <Arduino.h>
#include <Preferences.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <mbedtls/sha256.h>

#include "board_registry.h"
#include "build_info.h"
#include "profile_format.h"

namespace {

using namespace profile;
bool needs_receipt;

// Check both slots before selecting any pins. An OTA preserves the entire
// old partition table, including its unused filesystem instead of cm_profile.
bool select_preset(const char* id, const esp_partition_t* usb = nullptr) {
    const auto mb = board_flash_mb(id);
    const auto bytes = slot_size(mb);
    const unsigned count = mb == 4 ? 1 : 2;
    if (!bytes || (!usb && count == 1) || esp_ota_get_app_partition_count() != count) return false;
    uint32_t offset = 0x10000;
    for (unsigned i = 0; i < count; ++i) {
        auto subtype = static_cast<esp_partition_subtype_t>(ESP_PARTITION_SUBTYPE_APP_OTA_0 + i);
        const auto* slot = esp_partition_find_first(ESP_PARTITION_TYPE_APP, subtype, nullptr);
        if (!slot || slot->address != offset || slot->size != bytes) return false;
        offset += bytes;
    }
    return (!usb || usb->address == offset) && board_select(id);
}

bool usb_profile(const esp_partition_t* part, char (&board)[MAX_ID + 1]) {
    uint8_t data[HEADER_SIZE + SHA_SIZE];
    uint8_t digest[SHA_SIZE];
    return part->size == 4096 &&
           esp_partition_read(part, 0, data, sizeof(data)) == ESP_OK &&
           mbedtls_sha256(data, HEADER_SIZE, digest, 0) == 0 &&
           decode(data, digest, board);
}

const char* key(const esp_partition_t* slot) {
    return slot->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_0 ? "preset0" : "preset1";
}

bool read_receipt(const esp_partition_t* slot, Receipt& receipt) {
    Preferences prefs;
    esp_app_desc_t desc;
    return esp_ota_get_partition_description(slot, &desc) == ESP_OK &&
           prefs.begin("clawdmeter", true) &&
           prefs.getBytes(key(slot), &receipt, sizeof(receipt)) == sizeof(receipt) &&
           receipt.matches(desc.app_elf_sha256);
}

// An OTA changes only the application. The original partition table stays
// intact, so these boards must retain their identity in NVS across upgrades.
bool ota_profile(const esp_partition_t* running, bool pending) {
    if (!running || esp_ota_get_app_partition_count() != 2) return false;
    const auto* source = pending ? esp_ota_get_next_update_partition(running) : running;
    if (!source || (pending && source == running)) return false;

    Receipt saved{};
    if (read_receipt(source, saved)) return select_preset(saved.board);

    // Only the first boot after an OTA may import a 2.9.x preset. IDF checks
    // the old application against its appended SHA before returning the hash.
    // Never infer a board from the chip or from a string in an unknown build.
    uint8_t hash[SHA_SIZE];
    if (!pending || esp_partition_get_sha256(source, hash) != ESP_OK) return false;
    const char* board = legacy_board(hash);
    return board && select_preset(board);
}

} // namespace

[[noreturn]] void profile_store_rollback() {
    Serial.println("OTA: cannot confirm board profile, rolling back");
    esp_ota_mark_app_invalid_rollback_and_reboot();
    // After the first update the old USB-installed app in slot 0 can have
    // no OTA state yet. A reset lets the bootloader abort this pending boot.
    esp_restart();
}

const char* profile_store_marker() { return "CM-SHARED-1:" CONFIG_IDF_TARGET; }

void profile_store_init() {
    const auto* running = esp_ota_get_running_partition();
    esp_ota_img_states_t state;
    const bool pending = running && esp_ota_get_state_partition(running, &state) == ESP_OK &&
                         state == ESP_OTA_IMG_PENDING_VERIFY;
    const auto* usb = esp_partition_find_first(static_cast<esp_partition_type_t>(0x40),
                                              static_cast<esp_partition_subtype_t>(0), "cm_profile");
    if (usb) {
        char board[profile::MAX_ID + 1];
        if (usb_profile(usb, board) && select_preset(board, usb)) return;
    } else if (ota_profile(running, pending)) {
        needs_receipt = pending;
        return;
    }
    if (pending) profile_store_rollback();

    // A corrupt or missing USB record must not select arbitrary GPIOs.
    Serial.begin(115200);
    Serial.println("Missing or invalid board preset. Reinstall with Flash over USB.");
    for (;;) delay(1000);
}

bool profile_store_commit() {
    if (!needs_receipt) return true;
    const auto* running = esp_ota_get_running_partition();
    esp_app_desc_t desc;
    if (!running || esp_ota_get_partition_description(running, &desc) != ESP_OK) return false;
    profile::Receipt saved{};
    memcpy(saved.digest, desc.app_elf_sha256, sizeof(saved.digest));
    if (strlcpy(saved.board, CLAWD_ENV, sizeof(saved.board)) >= sizeof(saved.board)) return false;
    Preferences prefs;
    if (!prefs.begin("clawdmeter", false) ||
        prefs.putBytes(key(running), &saved, sizeof(saved)) != sizeof(saved)) return false;
    prefs.end();
    profile::Receipt check{};
    return read_receipt(running, check) && strcmp(check.board, saved.board) == 0;
}
