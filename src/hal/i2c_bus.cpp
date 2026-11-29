#include "hal/i2c_bus.h"

#include <Wire.h>

#include "hal/pins.h"
#include "log.h"

namespace hal {
namespace i2c_bus {
namespace {

bool g_ready = false;

} // namespace

void ensure() {
    if (g_ready) return;
    Wire.begin(pins::INA_SDA, pins::INA_SCL);
    g_ready = true;
    log::info("I2C", "bus up sda=%d scl=%d", static_cast<int>(pins::INA_SDA),
              static_cast<int>(pins::INA_SCL));
}

} // namespace i2c_bus
} // namespace hal
