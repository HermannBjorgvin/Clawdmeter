#include "board_registry.h"
#include "build_info.h"
#include "hal/board_caps.h"
#include "hal/board_info_hal.h"
#include "hal/display_hal.h"
#include "hal/imu_hal.h"
#include "hal/input_hal.h"
#include "hal/power_hal.h"
#include "hal/sound_hal.h"
#include "hal/touch_hal.h"
#include "hal/panel_stream.h"
#include <sdkconfig.h>
#include <esp_flash.h>
#include <esp_heap_caps.h>
#include <string.h>

// Larger OTA layouts rely on retaining the installed bootloader's geometry.
// The application header always declares the family's minimum flash size.
#if CONFIG_SPI_FLASH_SIZE_OVERRIDE
#error Shared images require bootloader-provided flash geometry
#endif

// Use the public HAL signatures to declare each preset's implementation,
// then bind them into a read-only table. Missing required hooks fail the link.
// Each preset can override the optional hooks.
extern "C" void board_init(void);

#define HAL_METHODS(M, b) \
    M(b, board_init) \
    M(b, board_caps) \
    M(b, display_hal_init) \
    M(b, display_hal_begin) \
    M(b, display_hal_set_brightness) \
    M(b, display_hal_draw_bitmap) \
    M(b, display_hal_tick) \
    M(b, display_hal_round_area) \
    M(b, touch_hal_init) \
    M(b, touch_hal_read) \
    M(b, input_hal_init) \
    M(b, input_hal_is_held) \
    M(b, power_hal_init) \
    M(b, power_hal_tick) \
    M(b, power_hal_battery_pct) \
    M(b, power_hal_is_charging) \
    M(b, power_hal_is_vbus_in) \
    M(b, power_hal_pwr_pressed) \
    M(b, power_hal_pwr_long_pressed) \
    M(b, power_hal_pwr_released) \
    M(b, imu_hal_init) \
    M(b, imu_hal_tick) \
    M(b, imu_hal_rotation_quadrant) \
    M(b, sound_hal_init) \
    M(b, sound_hal_tick) \
    M(b, sound_hal_chime) \
    M(b, sound_hal_tune)
#define OPTIONAL_METHODS(M, b) \
    M(b, board_hal_rev) \
    M(b, board_serial_command) \
    M(b, imu_hal_fixed_quadrant) \
    M(b, display_hal_stream)

#define DECLARE(b, fn) decltype(::fn) fn;
#define OPTIONAL(b, fn) decltype(::fn) fn __attribute__((weak));
#define PRESET(chip, id, mb) namespace id { HAL_METHODS(DECLARE, id) OPTIONAL_METHODS(OPTIONAL, id) }
#include "board_presets.def"
#undef PRESET
#undef OPTIONAL
#undef DECLARE

struct Preset {
    const char* id;
    uint8_t flash_mb;
#define FIELD(b, fn) decltype(&::fn) fn;
    HAL_METHODS(FIELD, _)
    OPTIONAL_METHODS(FIELD, _)
#undef FIELD
};

static constexpr Preset presets[] = {
#define BIND(b, fn) &b::fn,
#define PRESET(chip, id, mb) {#id, mb, HAL_METHODS(BIND, id) OPTIONAL_METHODS(BIND, id)},
#include "board_presets.def"
#undef PRESET
#undef BIND
};

static const Preset* active;

static const Preset* find_preset(const char* id) {
    if (id) {
        for (const auto& preset : presets)
            if (!strcmp(id, preset.id)) return &preset;
    }
    return nullptr;
}

bool board_supported(const char* id) { return find_preset(id) != nullptr; }

uint8_t board_flash_mb(const char* id) {
    const auto* preset = find_preset(id);
    return preset ? preset->flash_mb : 0;
}

bool board_select(const char* id) {
    const auto* preset = find_preset(id);
    if (!preset || (active && active != preset)) return false;
    uint32_t physical_bytes, available_bytes;
    if (esp_flash_get_physical_size(nullptr, &physical_bytes) != ESP_OK ||
        esp_flash_get_size(nullptr, &available_bytes) != ESP_OK ||
        physical_bytes < preset->flash_mb * 1024u * 1024u ||
        available_bytes < preset->flash_mb * 1024u * 1024u) return false;
#if CONFIG_IDF_TARGET_ESP32 || CONFIG_IDF_TARGET_ESP32S3
    // All integrated S3 and M5Stack boards need external RAM. The custom
    // and 4 MiB classic presets support internal SRAM alone.
    if (preset->flash_mb > 4 && !heap_caps_get_total_size(MALLOC_CAP_SPIRAM)) return false;
#endif
    active = preset;
    CLAWD_ENV = active->id;
    return true;
}

void board_init() { active->board_init(); }
const BoardCaps& board_caps() { return active->board_caps(); }
const char* board_hal_rev() { return active->board_hal_rev ? active->board_hal_rev() : ""; }
bool board_serial_command(const char* cmd) {
    return active->board_serial_command && active->board_serial_command(cmd);
}

void display_hal_init() { active->display_hal_init(); }
void display_hal_begin() { active->display_hal_begin(); }
void display_hal_tick() { active->display_hal_tick(); }
void display_hal_set_brightness(uint8_t level) { active->display_hal_set_brightness(level); }
void display_hal_draw_bitmap(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t* px) {
    active->display_hal_draw_bitmap(x, y, w, h, px);
}
void display_hal_round_area(int32_t* x1, int32_t* y1, int32_t* x2, int32_t* y2) {
    active->display_hal_round_area(x1, y1, x2, y2);
}

const PanelStream* display_hal_stream() { return active->display_hal_stream ? active->display_hal_stream() : nullptr; }

void input_hal_init() { active->input_hal_init(); }
bool input_hal_is_held(InputButton btn) { return active->input_hal_is_held(btn); }
void touch_hal_init() { active->touch_hal_init(); }
void touch_hal_read(uint16_t* x, uint16_t* y, bool* pressed) { active->touch_hal_read(x, y, pressed); }

void power_hal_init() { active->power_hal_init(); }
void power_hal_tick() { active->power_hal_tick(); }
int power_hal_battery_pct() { return active->power_hal_battery_pct(); }
bool power_hal_is_charging() { return active->power_hal_is_charging(); }
bool power_hal_is_vbus_in() { return active->power_hal_is_vbus_in(); }
bool power_hal_pwr_pressed() { return active->power_hal_pwr_pressed(); }
bool power_hal_pwr_long_pressed() { return active->power_hal_pwr_long_pressed(); }
bool power_hal_pwr_released() { return active->power_hal_pwr_released(); }

void imu_hal_init() { active->imu_hal_init(); }
void imu_hal_tick() { active->imu_hal_tick(); }
uint8_t imu_hal_rotation_quadrant() { return active->imu_hal_rotation_quadrant(); }
uint8_t imu_hal_fixed_quadrant(uint8_t turns) {
    return active->imu_hal_fixed_quadrant ? active->imu_hal_fixed_quadrant(turns) : turns;
}

void sound_hal_init() { active->sound_hal_init(); }
void sound_hal_tick() { active->sound_hal_tick(); }
void sound_hal_chime() { active->sound_hal_chime(); }
void sound_hal_tune(float gain, int volume) { active->sound_hal_tune(gain, volume); }
