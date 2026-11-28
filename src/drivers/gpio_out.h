#pragma once

/**
 * 板载电源输出开关（GPIO1）。
 *
 * 一个 digitalWrite 也要收：App 层出现 GPIO 调用就意味着 App 认识引脚，
 * 换个板子要改 App。收进来后引脚号只在 pins.h 出现一次。
 */
namespace drivers {
namespace gpio_out {

void power_set(bool on);
bool power_get();

} // namespace gpio_out
} // namespace drivers
