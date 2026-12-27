#include "../../hal/driver_instance.h"
#include "../../hal/imu_hal.h"
#include "board.h"
#include <Arduino.h>
#include <Wire.h>
#include <ImuDrv.hpp>

namespace CLAWD_BOARD {

// QMI8658 is populated but rotation is disabled (no BOARD_ORIENT_TURNS, and
// the C6 has no PSRAM headroom for the rotation strip). We still initialize
// it to keep the shared I2C bus healthy. Always reports quadrant 0.

void imu_hal_init(void) {
    auto& imu = driver_instance<SensorQMI8658>();
    // No pins: board_init() already started Wire, and SensorLib would
    // call Wire.setPins() on the running bus (an [E] log line).
    if (!imu.begin(Wire, QMI8658_L_SLAVE_ADDRESS)) {
        Serial.println("QMI8658 init failed");
        return;
    }
    Serial.println("QMI8658 init OK (rotation disabled on this board)");
}

void imu_hal_tick(void) {
    // No-op — rotation is disabled.
}

uint8_t imu_hal_rotation_quadrant(void) { return 0; }

}  // namespace CLAWD_BOARD
