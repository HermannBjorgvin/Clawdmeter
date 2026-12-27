#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sdkconfig.h>
#include <esp_flash.h>
#include <esp_heap_caps.h>
#include "board_registry.h"
#include "build_info.h"
#include "profile_format.h"
#include "profile_store.h"
#include "storage.h"
#include "hal/board_caps.h"
#include "hal/board_info_hal.h"
#include "hal/input_hal.h"
#include "hal/imu_hal.h"
#include "boards/diy_esp32/profile.h"

// The actual board_caps functions are linked separately. Stub the IO calls,
// including the init hook to record which preset would drive the pins.
extern "C" void board_init();
static const char* initialized;
#define PRESET(chip, id, mb) namespace id { \
    void board_init() { initialized = #id; } \
    void display_hal_init() {} \
    void display_hal_begin() {} \
    void display_hal_tick() {} \
    void display_hal_set_brightness(uint8_t) {} \
    void display_hal_draw_bitmap(int32_t, int32_t, int32_t, int32_t, const uint16_t*) {} \
    void display_hal_round_area(int32_t*, int32_t*, int32_t*, int32_t*) {} \
    void touch_hal_init() {} \
    void touch_hal_read(uint16_t*, uint16_t*, bool*) {} \
    void input_hal_init() {} \
    bool input_hal_is_held(InputButton) { return false; } \
    void power_hal_init() {} \
    void power_hal_tick() {} \
    int power_hal_battery_pct() { return -1; } \
    bool power_hal_is_charging() { return false; } \
    bool power_hal_is_vbus_in() { return true; } \
    bool power_hal_pwr_pressed() { return false; } \
    bool power_hal_pwr_long_pressed() { return false; } \
    bool power_hal_pwr_released() { return false; } \
    void imu_hal_init() {} \
    void imu_hal_tick() {} \
    uint8_t imu_hal_rotation_quadrant() { return 0; } \
    void sound_hal_init() {} \
    void sound_hal_tick() {} \
    void sound_hal_chime() {} \
    void sound_hal_tune(float, int) {} \
}
#include "board_presets.def"
#undef PRESET

namespace waveshare_lcd_4 { bool io_expander_has_battery() { return true; } }
namespace waveshare_lcd_154 { uint8_t imu_hal_fixed_quadrant(uint8_t) { return 3; } }
namespace waveshare_amoled_18 { const char* board_hal_rev() { return "test"; } }

#if CONFIG_IDF_TARGET_ESP32
namespace diy_esp32 {
#elif CONFIG_IDF_TARGET_ESP32C6
namespace diy_esp32c6 {
#else
namespace diy_esp32s3 {
#endif
    bool board_serial_command(const char*) { return true; }
    const diy::Profile& diy_profile() {
        static const diy::Profile wiring{&diy::panels[0]};
        return wiring;
    }
}

static void expect_exit(BootExit expected) {
    try {
        profile_store_init();
        assert(false);
    } catch (BootExit result) {
        assert(result == expected);
    }
}

static void check_boot(int mb, int source) {
    slots[0].size = slots[1].size = profile::slot_size(mb);
    slots[0].address = 0x10000;
    slots[1].address = slots[0].address + slots[0].size;
    preset.address = slots[0].address + slots[0].size * esp_ota_get_app_partition_count();
    if (source < 0) {
        memcpy(digest, record + profile::HEADER_SIZE, sizeof(digest));
        ++preset.address;
        expect_exit(BootExit::Stop);
        --preset.address;
        record[64] ^= 1;
        expect_exit(BootExit::Stop);
        record[64] ^= 1;
        profile_store_init();
        assert(profile_store_commit() && nvs.empty());
        return;
    }

    usb = false;
    running = 1 - source;
    expect_exit(BootExit::Stop); // no preset on an ordinary boot
    state = ESP_OTA_IMG_PENDING_VERIFY;
    expect_exit(BootExit::Rollback); // unknown build
    assert(fread(old_hash, 1, sizeof(old_hash), stdin) == sizeof(old_hash));
    ++slots[source].address;
    expect_exit(BootExit::Rollback);
    --slots[source].address;
    ++slots[running].size;
    expect_exit(BootExit::Rollback);
    --slots[running].size;
    profile_store_init();
    slots[running].desc.app_elf_sha256[0] = 1;
    fail_write = true;
    assert(!profile_store_commit());
    fail_write = false;
    fail_read = true;
    assert(!profile_store_commit());
    fail_read = false;
    assert(profile_store_commit());

    memset(old_hash, 0, sizeof(old_hash));
    state = 0;
    profile_store_init(); // receipt alone
    running = source;
    state = ESP_OTA_IMG_PENDING_VERIFY;
    slots[running].desc.app_elf_sha256[0] = 2;
    profile_store_init(); // shared-to-shared update
    assert(profile_store_commit());
    state = 0;
    running = 1 - source;
    profile_store_init(); // power cut before confirmation leaves old receipt usable
    running = source;
    profile_store_init();
    ++slots[running].desc.app_elf_sha256[0];
    expect_exit(BootExit::Stop); // stale receipt
}

int main(int argc, char** argv) {
    assert(argc == 5);
    const char* expected = argv[1];
    const auto mb = atoi(argv[2]);
    assert(!strcmp(CLAWD_ENV, "shared_" CONFIG_IDF_TARGET));
    assert(!board_select(nullptr) && !board_select("") && !board_select(argv[3]));
    assert(fread(record, 1, sizeof(record), stdin) == sizeof(record));
    char board[profile::MAX_ID + 1];
    assert(profile::decode(record, record + profile::HEADER_SIZE, board));
    assert(!strcmp(board, expected) && board_supported(board) && board_flash_mb(board) == mb);

    configured = physical = mb * 1024u * 1024u;
    psram = 4 * 1024 * 1024;
    --configured;
    assert(!board_select(board));
    ++configured;
    --physical;
    assert(!board_select(board));
    ++physical;
    psram = 0;
#if !CONFIG_IDF_TARGET_ESP32C6
    if (mb > 4) {
        assert(!board_select(board));
        psram = 4 * 1024 * 1024;
    }
#endif
    check_boot(mb, atoi(argv[4]));
    assert(!initialized);
    board[0] = 0; // transient USB buffer, the registry owns the stable ID
    assert(!strcmp(CLAWD_ENV, expected));
    board_init();
    assert(initialized && !strcmp(initialized, expected));
    const BoardCaps& caps = board_caps();
    assert(caps.width > 0 && caps.height > 0);
    const bool no_ppcp = !strcmp(expected, "waveshare_lcd_154") || !strcmp(expected, "waveshare_lcd_21") ||
                         !strcmp(expected, "waveshare_lcd_28c") || !strcmp(expected, "waveshare_lcd_4");
    assert(caps.legacy_gap_no_ppcp == no_ppcp);
    assert(caps.ble_power_save == !strcmp(expected, "waveshare_epaper_154_c6"));
    // Voxel World: offered where somebody has seen it, tried where it should
    // run, and never on a chip, a panel or wiring that can't.
    const bool seen = !strcmp(expected, "waveshare_amoled_175c") || !strcmp(expected, "waveshare_amoled_216");
    assert((caps.voxel_world == VOXEL_SEEN) == seen);
#if CONFIG_IDF_TARGET_ESP32S3
    assert((caps.voxel_world != VOXEL_NONE) == (!caps.minimal_ui && strncmp(expected, "diy_", 4)));
#else
    assert(caps.voxel_world == VOXEL_NONE);
#endif
    assert(board_serial_command("profile") == !strncmp(expected, "diy_", 4));
    assert(imu_hal_fixed_quadrant(0) == (!strcmp(expected, "waveshare_lcd_154") ? 3 : 0));
    assert(!strcmp(board_hal_rev(), !strcmp(expected, "waveshare_amoled_18") ? "test" : ""));
#define PRESET(chip, id, size) assert(board_select(#id) == !strcmp(#id, expected));
#include "board_presets.def"
#undef PRESET
    puts(caps.name);
}
