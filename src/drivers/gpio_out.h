#pragma once

/**
 * @file gpio_out.h
 * @brief 板载电源输出开关驱动（GPIO1）。
 *
 * 隔离 GPIO 访问，使引脚号只在 pins.h 出现一次，换板无需改 App。
 */
namespace drivers {
namespace gpio_out {

/** @brief 设置电源输出开关。 */
void power_set(bool on);
/** @brief 读取当前电源输出状态。 */
bool power_get();

} // namespace gpio_out
} // namespace drivers
