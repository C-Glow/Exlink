#pragma once
#include <cstdint>

/**
 * @file pulse_counter.h
 * @brief 脉冲计数驱动（PCNT_UNIT_0，输入脚 GPIO5）。
 *
 * 只返回原始计数，频率换算属于 domain；硬件层不掺入业务系数，
 * 以后更换采样窗口无需改驱动。
 */
namespace drivers {
namespace pulse_counter {

/** @brief 启动 PCNT 计数；@return 初始化成功返回 true。 */
bool start();
/** @brief 返回当前计数值并清零计数器。 */
uint16_t read_and_reset();
/** @brief 停止计数并释放外设。 */
void stop();

} // namespace pulse_counter
} // namespace drivers
