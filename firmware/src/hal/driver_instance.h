#pragma once

// Each preset uses at most one sensor or PMIC of any given type. The
// selected preset owns this instance for the lifetime of the boot. Even
// presets with separate board-init and power sources see the same device.
template <class Driver>
Driver& driver_instance() {
    static Driver instance;
    return instance;
}
