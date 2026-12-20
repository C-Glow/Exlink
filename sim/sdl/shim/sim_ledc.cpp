/**
 * @file sim_ledc.cpp
 * @brief Exlink PC 仿真的 LEDC 通道状态记录。
 */
#include "esp32-hal-ledc.h"

#include <cstdio>

#include "sim_hw.h"

namespace sim_ledc {

std::map<int, ChannelState>& channels() {
    static std::map<int, ChannelState> s;
    return s;
}

void note(int ch, uint32_t duty) {
    // 蜂鸣器通道在 pins.h 中为 1，占空比非 0 表示正在发声；同时打印占空比，
    // 便于自检断言音量档位确实作用到了硬件通道。
    static uint32_t lastDuty = 0xFFFFFFFF;
    if (duty == lastDuty) return;
    lastDuty = duty;
    if (ch == 1) {
        sim::log_line("[buzzer] %s duty=%u", duty ? "beep" : "silent", (unsigned)duty);
    }
}

} // namespace sim_ledc
