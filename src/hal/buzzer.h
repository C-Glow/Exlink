#pragma once
#include <Arduino.h>

/**
 * @file buzzer.h
 * @brief 蜂鸣器 HAL：非阻塞短鸣。
 *
 * beep() 只登记结束时刻，由主循环中的 tick() 负责关闭。
 * 是否发声与音量占空比由上层（设置服务）通过 set_enabled()/set_duty() 注入，
 * HAL 不保存用户偏好。
 */
namespace hal {
namespace buzzer {

/** @brief 挂载 LEDC 通道并使蜂鸣器保持静音，同时复位为默认可发声、轻响占空比。 */
void init();
/** @brief 开关提示音；关闭时立即静音，并丢弃尚未走完的鸣响。 */
void set_enabled(bool on);
/** @brief 当前是否允许发声。 */
bool enabled();
/** @brief 设置音量占空比（8 位 LEDC，0 视为静音）；从下一次 beep() 起生效。 */
void set_duty(uint8_t duty);
/** @brief 当前音量占空比。 */
uint8_t duty();
/**
 * @brief 触发一次非阻塞短鸣；提示音被关闭或占空比为 0 时不动作。
 * @param ms 鸣响时长（ms）。
 */
void beep(uint16_t ms = 30);
/** @brief 主循环调用，到点后关闭蜂鸣器。 */
void tick();

} // namespace buzzer
} // namespace hal
