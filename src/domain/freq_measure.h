#pragma once
#include <cstdint>

/**
 * @file freq_measure.h
 * @brief 脉冲计数换算频率。
 *
 * 采样窗口作为参数传入，改窗口不会影响换算公式的正确性。
 */
namespace domain {

/** @brief 默认采样窗口（ms）。 */
constexpr uint32_t kSampleWindowMs = 125;

/**
 * @brief 将窗口内脉冲数换算为频率。
 * @param count 窗口内脉冲数。
 * @param window_ms 采样窗口（ms）。
 * @return 频率（Hz）；window_ms 为 0 时返回 0。
 */
inline uint32_t pulses_to_hz(uint16_t count, uint32_t window_ms = kSampleWindowMs) {
    if (window_ms == 0) return 0;
    return (uint32_t)count * 1000u / window_ms;
}

} // namespace domain
