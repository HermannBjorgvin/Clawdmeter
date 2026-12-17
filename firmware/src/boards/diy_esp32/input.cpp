#include "../../hal/input_hal.h"
#include "../../hal/touch_hal.h"
#include "../../hal/sound_hal.h"
#include "../../hal/imu_hal.h"

namespace CLAWD_BOARD {

// BOOT belongs to the power HAL. The wired module is display-only.
void input_hal_init(void) {}
bool input_hal_is_held(InputButton) { return false; }
void touch_hal_init(void) {}
void touch_hal_read(uint16_t*, uint16_t*, bool* pressed) { *pressed = false; }
void imu_hal_init(void) {}
void imu_hal_tick(void) {}
uint8_t imu_hal_rotation_quadrant(void) { return 0; }
void sound_hal_init(void) {}
void sound_hal_tick(void) {}
void sound_hal_chime(void) {}
void sound_hal_tune(float, int) {}

}  // namespace CLAWD_BOARD
