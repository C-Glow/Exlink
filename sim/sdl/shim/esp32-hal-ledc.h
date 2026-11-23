#pragma once
/**
 * Exlink PC 仿真 —— LEDC（PWM/蜂鸣器）替身
 *
 * 真机上 ledcAttachChannel / ledcWriteChannel 走 ESP32 的 LEDC 外设；
 * 仿真里只记录通道状态，并把蜂鸣器动作打到控制台，方便确认「按键有响」。
 */
#include <Arduino.h>
#include <cstdint>
#include <map>

namespace sim_ledc {
struct ChannelState { uint32_t freq = 0; uint8_t res = 0; uint32_t duty = 0; };
std::map<int, ChannelState>& channels();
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
