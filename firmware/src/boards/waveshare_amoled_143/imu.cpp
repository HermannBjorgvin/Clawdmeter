#include "../../hal/imu_hal.h"

namespace CLAWD_BOARD {

// No IMU on this template. If your board ships an accelerometer (e.g.
// QMI8658 + want auto-rotation), copy boards/waveshare_amoled_216/imu.cpp
// here and set BOARD_ORIENT_TURNS / BOARD_ORIENT_AUTO in board.h.

void    imu_hal_init(void) {}
void    imu_hal_tick(void) {}
uint8_t imu_hal_rotation_quadrant(void) { return 0; }

}  // namespace CLAWD_BOARD
