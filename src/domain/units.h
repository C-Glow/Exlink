#pragma once
#include <cstdint>

/**
 * @file units.h
 * @brief 单位换算纯函数，不依赖平台，可直接 host 单测。
 */
namespace domain {

/** @brief 毫伏转伏特。 */
inline float milli_volts_to_volts(uint32_t mv) { return (float)mv / 1000.0f; }

/** @brief 微安转安培。 */
inline float micro_amps_to_amps(int64_t ua) { return (float)ua / 1000000.0f; }

/** @brief 计算电功率（W）。 */
inline float watts(float v, float a) { return v * a; }

/** @brief ADC 满量程码值（ESP32-S3，12 位单端）。 */
constexpr uint16_t kAdcFullScale = 4095;
/** @brief ADC 参考电压（V）。 */
constexpr float kAdcRefVolts = 3.3f;

/**
 * @brief ADC 原始码转电压，结果钳位在 [0, 3.3] V。
 * @param raw ADC 原始码。
 * @return 电压值（V）。
 *
 * 采样通道偶尔会给出超过满量程的码值，统一在此钳位，
 * 避免各 App 算出超过参考电压的读数。入参无符号，只需限制上界。
 */
inline float adc_to_volts(uint16_t raw) {
    uint16_t code = raw > kAdcFullScale ? kAdcFullScale : raw;
    return (float)code / (float)kAdcFullScale * kAdcRefVolts;
}

/**
 * @brief 百分比占空比转 8 位 LEDC 原始占空比（0..255）。
 * @param pct 占空比百分比，超过 100 按 100 处理。
 * @return LEDC 原始占空比值。
 *
 * 换算只在此处进行，调用方传入百分比即可；二次换算会使输出饱和。
 */
inline uint8_t duty_pct_to_raw8(uint8_t pct) {
    uint8_t clamped = pct > 100 ? 100 : pct;
    return (uint8_t)((uint32_t)clamped * 255u / 100u);
}

} // namespace domain
