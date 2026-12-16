#pragma once
#include "profile.h"

#define BOARD_ORIENT_TURNS 0x0F
#define BOARD_ORIENT_AUTO ORIENT_AUTO_NONE
#define BTN_PWR_GPIO 0
#define BTN_PWR_LONG_MS 1500

const diy::Profile& diy_profile(void);
