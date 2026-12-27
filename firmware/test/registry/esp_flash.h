#pragma once
#include <stdint.h>

constexpr int ESP_OK = 0;
inline uint32_t physical, configured;
inline int esp_flash_get_physical_size(void*, uint32_t* bytes) { *bytes = physical; return ESP_OK; }
inline int esp_flash_get_size(void*, uint32_t* bytes) { *bytes = configured; return ESP_OK; }
