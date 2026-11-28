#pragma once
#include <cstdint>

/**
 * 单位换算（纯函数，无平台依赖 —— 可用 host clang 直接单测）。
 *
 * 抽出来的理由：换算散在业务代码里时，"这里除 5000 是为什么"没人说得清，
 * 也没法验证。收成具名函数后，系数只有一处定义。
 */
namespace domain {

inline float milli_volts_to_volts(uint32_t mv) { return (float)mv / 1000.0f; }

inline float micro_amps_to_amps(int64_t ua) { return (float)ua / 1000000.0f; }

inline float watts(float v, float a) { return v * a; }

/** ADC 满量程码值与参考电压（ESP32-S3，12 位单端，3.3V 参考）。 */
constexpr uint16_t kAdcFullScale = 4095;
constexpr float kAdcRefVolts = 3.3f;

/**
 * ADC 原始码 → 电压，钳位在 [0, 3.3]。
 *
 * 钳位放在这里而不是各 App 的画图代码里：采样通道偶尔会给出超过满量程的码值
 * （引脚过压或噪声），不钳位时 %Vpp 会算出 >3.3V 的读数，看着像硬件坏了。
 * 入参用 uint16_t，下界天然为 0，只需挡上界。
 */
inline float adc_to_volts(uint16_t raw) {
    uint16_t code = raw > kAdcFullScale ? kAdcFullScale : raw;
    return (float)code / (float)kAdcFullScale * kAdcRefVolts;
}

/**
 * 百分比占空比 → 8 位 LEDC 原始占空比（0..255）。
 *
 * 只许换算一次：App 传百分比，驱动在这里换成原始值。App 侧再 map 到 0..255
 * 会被二次换算，50% 直接饱和成 100%（PWM 输出不可用的典型症状）。
 * 超 100 的输入钳到 255，不外传越界值。
 */
inline uint8_t duty_pct_to_raw8(uint8_t pct) {
    uint8_t clamped = pct > 100 ? 100 : pct;
    return (uint8_t)((uint32_t)clamped * 255u / 100u);
}

} // namespace domain
