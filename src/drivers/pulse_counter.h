#pragma once
#include <cstdint>

/**
 * 脉冲计数（PCNT_UNIT_0，输入脚 GPIO5）。
 *
 * 只回原始计数：×8 是频点换算（125ms 窗口），属于 domain，不是硬件事实。
 * 硬件层一旦掺进业务系数，以后换采样窗口就得改驱动。
 */
namespace drivers {
namespace pulse_counter {

bool start();
uint16_t read_and_reset();
void stop();

} // namespace pulse_counter
} // namespace drivers
