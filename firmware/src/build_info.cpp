#include "build_info.h"

#ifdef CLAWD_BOARD_ID  // simulator
const char* CLAWD_ENV = CLAWD_BOARD_ID;
#else
#include <sdkconfig.h>
const char* CLAWD_ENV = "shared_" CONFIG_IDF_TARGET;
#endif
