#include "build_info.h"

#ifdef CLAWD_BOARD_ID  // simulator
const char* CLAWD_ENV = CLAWD_BOARD_ID;
#else
const char* CLAWD_ENV = "shared_" CLAWD_FAMILY;
#endif
