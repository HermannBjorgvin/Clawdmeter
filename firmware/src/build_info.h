#pragma once

// Build identity reported by the `info` serial command.
//   CLAWD_ENV      stable preset ID, selected before the hardware starts.
//   CLAWD_VERSION  release tag; CI sets it through PLATFORMIO_BUILD_FLAGS,
//                  e.g. PLATFORMIO_BUILD_FLAGS='-DCLAWD_VERSION=\"v1.9.0\"'.
extern const char* CLAWD_ENV;

//   CLAWD_FAMILY   the shared application this is: the chip, plus the PSRAM
//                  type where a chip needs one build for each.
#if __has_include(<sdkconfig.h>)
#include <sdkconfig.h>
#if CONFIG_IDF_TARGET_ESP32S3 && CONFIG_SPIRAM_MODE_QUAD
#define CLAWD_FAMILY CONFIG_IDF_TARGET "_quad"
#else
#define CLAWD_FAMILY CONFIG_IDF_TARGET
#endif
#endif

#ifndef CLAWD_VERSION
#define CLAWD_VERSION "dev"
#endif
