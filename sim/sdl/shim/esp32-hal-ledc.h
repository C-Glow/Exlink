#pragma once
/**
 * @file esp32-hal-ledc.h
 * @brief Exlink PC 仿真的 LEDC（PWM / 蜂鸣器）替身。
 *
 * 真机经 ESP32 LEDC 外设输出 PWM；仿真只记录通道状态，并把蜂鸣器动作打到控制台，
 * 便于确认按键是否有提示音。
 */
#include <Arduino.h>
#include <cstdint>
#include <map>

namespace sim_ledc {
/** @brief 单个 LEDC 通道的配置与占空比。 */
struct ChannelState { uint32_t freq = 0; uint8_t res = 0; uint32_t duty = 0; };
/** @brief 返回通道状态表。 */
std::map<int, ChannelState>& channels();
/** @brief 记录蜂鸣器通道的占空比变化并输出日志。 */
void note(int ch, uint32_t duty);
} // namespace sim_ledc

inline bool ledcAttachChannel(int pin, uint32_t freq, uint8_t res, int ch) {
    (void)pin;
    auto& s = sim_ledc::channels()[ch];
    s.freq  = freq;
    s.res   = res;
    return true;
}

inline void ledcWriteChannel(int ch, uint32_t duty) {
    sim_ledc::channels()[ch].duty = duty;
    sim_ledc::note(ch, duty);
}

inline void ledcSetup(int ch, uint32_t freq, uint8_t res) { ledcAttachChannel(ch, freq, res, ch); }
inline void ledcAttachPin(int, int) {}
inline void ledcWrite(int ch, uint32_t duty) { ledcWriteChannel(ch, duty); }
inline void ledcDetachPin(int) {}
