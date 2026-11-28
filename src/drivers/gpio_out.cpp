#include "drivers/gpio_out.h"

#include <Arduino.h>

#include "hal/pins.h"

namespace drivers {
namespace gpio_out {
namespace {

bool g_on = false;

} // namespace

void power_set(bool on) {
    digitalWrite(hal::pins::LED_PIN, on ? HIGH : LOW);
    g_on = on;
}

bool power_get() { return g_on; }

} // namespace gpio_out
} // namespace drivers
