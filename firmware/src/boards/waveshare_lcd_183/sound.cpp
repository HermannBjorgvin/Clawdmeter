#include "../../hal/sound_hal.h"

namespace CLAWD_BOARD {

// LCD-1.83: no sound path wired up in this port, so every sound HAL call is a
// no-op. See boards/waveshare_lcd_154/sound.cpp for an ES8311 speaker
// reference if the onboard audio ever gets hooked up.

void sound_hal_init(void) {}
void sound_hal_tick(void) {}
void sound_hal_chime(void) {}
void sound_hal_tune(float, int) {}

}  // namespace CLAWD_BOARD
