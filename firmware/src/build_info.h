#pragma once

// Build identity reported by the `info` serial command.
//   CLAWD_ENV      stable preset ID, selected before the hardware starts.
//   CLAWD_VERSION  release tag; CI sets it through PLATFORMIO_BUILD_FLAGS,
//                  e.g. PLATFORMIO_BUILD_FLAGS='-DCLAWD_VERSION=\"v1.9.0\"'.
extern const char* CLAWD_ENV;

#ifndef CLAWD_VERSION
#define CLAWD_VERSION "dev"
#endif
