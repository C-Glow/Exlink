#pragma once
#include <cstdint>

/**
 * 脉冲计数 → 频率。
 *
 * 现状 `count * 8` 直接写在 App 的 snprintf 里，8 这个数是"125ms 窗口折成
 * 每秒"的倒数，改采样窗口就悄悄错了。收进这里，窗口是参数。
 */
namespace domain {

constexpr uint32_t kSampleWindowMs = 125;

inline uint32_t pulses_to_hz(uint16_t count, uint32_t window_ms = kSampleWindowMs) {
    if (window_ms == 0) return 0;
    return (uint32_t)count * 1000u / window_ms;
}

} // namespace domain
