#include "build_info.h"

// Only this object needs rebuilding to identify a different board over
// serial, BLE and OTA. The simulator provides the ID via build_flags.
const char CLAWD_ENV[] = CLAWD_BOARD_ID;
