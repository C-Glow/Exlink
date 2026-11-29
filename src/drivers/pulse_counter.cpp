#include "drivers/pulse_counter.h"

#include <Arduino.h>
#include "driver/pcnt.h"

#include "hal/pins.h"
#include "hal/log.h"

namespace drivers {
namespace pulse_counter {
namespace {

constexpr pcnt_unit_t kUnit = PCNT_UNIT_0;

} // namespace

bool start() {
    pcnt_config_t cfg = {
        .pulse_gpio_num = hal::pins::PWM_PIN,
        .ctrl_gpio_num  = PCNT_PIN_NOT_USED,
        .lctrl_mode     = PCNT_MODE_KEEP,
        .hctrl_mode     = PCNT_MODE_KEEP,
        .pos_mode       = PCNT_COUNT_INC,
        .neg_mode       = PCNT_COUNT_DIS,
        .unit           = kUnit,
        .channel        = PCNT_CHANNEL_0,
    };
    const int err = pcnt_unit_config(&cfg);
    pcnt_counter_clear(kUnit);
    if (err != 0) hal::log::warn("PCNT", "unit_config err=%d", err);
    return true;
}

/* 读+清零必须成对：分开两次调用会给窗口之间留下未清的计数值，
 * 下一次读数就把它算进新窗口，频率读数偏高。 */
uint16_t read_and_reset() {
    int16_t count = 0;
    pcnt_get_counter_value(kUnit, &count);
    pcnt_counter_clear(kUnit);
    return (uint16_t)count;
}

void stop() { pcnt_counter_pause(kUnit); }

} // namespace pulse_counter
} // namespace drivers
