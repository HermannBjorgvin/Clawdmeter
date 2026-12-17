#pragma once
#include "profile.h"
#include <sdkconfig.h>

namespace CLAWD_BOARD {

#if CONFIG_IDF_TARGET_ESP32
inline constexpr auto& controller = diy::Esp32;
#elif CONFIG_IDF_TARGET_ESP32S3
inline constexpr auto& controller = diy::S3;
#elif CONFIG_IDF_TARGET_ESP32C6
inline constexpr auto& controller = diy::C6;
#else
#error Unsupported custom display controller
#endif

#define BTN_PWR_GPIO controller.boot
#define BTN_PWR_LONG_MS 1500

const diy::Profile& diy_profile(void);
[[noreturn]] void diy_wait_for_profile(void);

}  // namespace CLAWD_BOARD
