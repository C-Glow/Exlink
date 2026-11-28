#include "hal/i2c_bus.h"

#include <Wire.h>

#include "hal/pins.h"

namespace hal {
namespace i2c_bus {
namespace {

bool g_ready = false;

} // namespace

void ensure() {
    if (g_ready) return;
    Wire.begin(pins::INA_SDA, pins::INA_SCL);
    g_ready = true;
}

} // namespace i2c_bus
} // namespace hal
