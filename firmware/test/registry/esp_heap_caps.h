#pragma once

constexpr int MALLOC_CAP_SPIRAM = 1;
inline unsigned psram;
inline unsigned heap_caps_get_total_size(int) { return psram; }
