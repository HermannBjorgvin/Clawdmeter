#include "../../hal/imu_hal.h"

namespace CLAWD_BOARD {

// No IMU; fixed landscape orientation.

void    imu_hal_init(void) {}
void    imu_hal_tick(void) {}
uint8_t imu_hal_rotation_quadrant(void) { return 0; }

}  // namespace CLAWD_BOARD
