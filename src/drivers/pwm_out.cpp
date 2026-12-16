#include "drivers/pwm_out.h"

#include <Arduino.h>

#include "domain/units.h"
#include "hal/log.h"
#include "hal/pins.h"

namespace drivers {
namespace pwm_out {
namespace {

uint32_t g_freq = 0;
uint8_t  g_duty = 0;   // 占空比百分比 0..100，而非 8 位原始值

// 百分比到 8 位原始值的换算只放在 domain::units，避免各调用点单位不一致。
uint32_t raw_duty(uint8_t pct) { return domain::duty_pct_to_raw8(pct); }

// LEDC 定时器上限 = 80MHz / 2^PWM_RES；超限会被静默回退到默认频点，故入口直接拒绝。
constexpr uint32_t kMaxFreqHz = 80000000u / (1u << hal::pins::PWM_RES);

} // namespace

bool start(uint32_t freq_hz, uint8_t duty_pct) {
    if (freq_hz == 0 || duty_pct == 0) {
        stop();
        return true;
    }
    if (freq_hz > kMaxFreqHz || duty_pct > 100) {                // 越界值不落到外设
        hal::log::warn("PWM", "reject freq=%lu duty=%u max=%lu", static_cast<unsigned long>(freq_hz),
                       static_cast<unsigned>(duty_pct), static_cast<unsigned long>(kMaxFreqHz));
        return false;
    }
    if (freq_hz == g_freq && duty_pct == g_duty) return true;   // 参数未变，不重配外设

    ledcAttachChannel(hal::pins::PWM_PIN, freq_hz, hal::pins::PWM_RES, hal::pins::PWM_CH);
    ledcWriteChannel(hal::pins::PWM_CH, raw_duty(duty_pct));
    g_freq = freq_hz;
    g_duty = duty_pct;
    hal::log::info("PWM", "start %lu Hz, %u%%", static_cast<unsigned long>(freq_hz),
                   static_cast<unsigned>(duty_pct));
    return true;
}

bool set_duty(uint8_t duty_pct) {
    if (g_freq == 0) return false;   // 尚未启动
    if (duty_pct > 100) return false;
    if (duty_pct == g_duty) return true;
    ledcWriteChannel(hal::pins::PWM_CH, raw_duty(duty_pct));
    g_duty = duty_pct;
    return true;
}

void stop() {
    ledcWriteChannel(hal::pins::PWM_CH, 0);
    g_freq = 0;
    g_duty = 0;
}

uint32_t freq_hz() { return g_freq; }
uint8_t  duty_pct() { return g_duty; }

} // namespace pwm_out
} // namespace drivers
