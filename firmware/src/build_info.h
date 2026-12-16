#pragma once

// Build identity reported by the `info` serial command.
//   CLAWD_ENV      public board ID bound by hardware_profile.py (sim uses build_flags).
//   CLAWD_VERSION  release tag; CI sets it through PLATFORMIO_BUILD_FLAGS,
//                  e.g. PLATFORMIO_BUILD_FLAGS='-DCLAWD_VERSION=\"v1.9.0\"'.
extern const char CLAWD_ENV[];

#ifndef CLAWD_VERSION
#define CLAWD_VERSION "dev"
#endif
