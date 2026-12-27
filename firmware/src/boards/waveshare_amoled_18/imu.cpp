#include "../../hal/driver_instance.h"
#include "../../hal/imu_hal.h"
#include "board.h"
#include <Arduino.h>
#include <Wire.h>
#include <ImuDrv.hpp>

namespace CLAWD_BOARD {

// AMOLED-1.8 ships with QMI8658 populated, but the kit's enclosure mounts
// the panel in a fixed orientation. We initialize the device anyway so the
// shared I2C bus stays healthy, but always report rotation 0.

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
