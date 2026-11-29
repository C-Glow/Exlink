#include "drivers/pwm_out.h"

#include <Arduino.h>

#include "domain/units.h"
#include "hal/log.h"
#include "hal/pins.h"

namespace drivers {
namespace pwm_out {
namespace {

uint32_t g_freq = 0;
uint8_t  g_duty = 0;   // 0..100，与 App 侧单位一致（不是 0..255 的原始占空比）

/* 8 位分辨率下 duty 用 0..255；App 传的是百分比，换算收在 domain::units，
 * 免得每个调用点各自 map 一次、单位漂移（曾经 App 与驱动各换一次，50% 饱和）。 */
uint32_t raw_duty(uint8_t pct) { return domain::duty_pct_to_raw8(pct); }

/* 8 位分辨率下 LEDC 定时器上限 = 80MHz / 2^8 = 312.5kHz。超限时
 * ledcAttachChannel 不会报错，只会静默退回内部默认频点，输出与用户输入
 * 不一致——所以在上层把非法值直接拒掉。 */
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
    if (freq_hz == g_freq && duty_pct == g_duty) return true;   // 参数没变，不碰外设

    ledcAttachChannel(hal::pins::PWM_PIN, freq_hz, hal::pins::PWM_RES, hal::pins::PWM_CH);
    ledcWriteChannel(hal::pins::PWM_CH, raw_duty(duty_pct));
    g_freq = freq_hz;
    g_duty = duty_pct;
    hal::log::info("PWM", "start %lu Hz, %u%%", static_cast<unsigned long>(freq_hz),
                   static_cast<unsigned>(duty_pct));
    return true;
}

bool set_duty(uint8_t duty_pct) {
    if (g_freq == 0) return false;   // 没启动过，改占空比无意义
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
