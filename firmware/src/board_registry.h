#pragma once

#include <stdint.h>

// Lookup never initializes hardware. Selection is permanent until reset.
bool board_supported(const char* id);
bool board_select(const char* id);
uint8_t board_flash_mb(const char* id);  // 0 for an unknown or foreign preset
