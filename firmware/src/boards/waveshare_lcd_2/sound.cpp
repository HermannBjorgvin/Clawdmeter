#include "../../hal/sound_hal.h"

namespace CLAWD_BOARD {

// No audio output on this port.

void sound_hal_init(void) {}
void sound_hal_tick(void) {}
void sound_hal_chime(void) {}
void sound_hal_tune(float gain, int volume) { (void)gain; (void)volume; }

}  // namespace CLAWD_BOARD
