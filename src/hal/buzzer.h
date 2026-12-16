#pragma once
#include <Arduino.h>

/**
 * @file buzzer.h
 * @brief 蜂鸣器 HAL：非阻塞短鸣。
 *
 * beep() 只登记结束时刻，由主循环中的 tick() 负责关闭。
 */
namespace hal {
namespace buzzer {

/** @brief 挂载 LEDC 通道并使蜂鸣器保持静音。 */
void init();
/**
 * @brief 触发一次非阻塞短鸣。
 * @param ms 鸣响时长（ms）。
 */
void beep(uint16_t ms = 30);
/** @brief 主循环调用，到点后关闭蜂鸣器。 */
void tick();

} // namespace buzzer
} // namespace hal
