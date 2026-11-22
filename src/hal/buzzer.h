#pragma once
#include <Arduino.h>

/**
 * 蜂鸣器 HAL：显式函数替代原 buzzer_flag / buzzer_task 轮询。
 */
namespace hal {
namespace buzzer {

void init();  // LEDC 通道挂载，静音
void beep(uint16_t ms = 100);

} // namespace buzzer
} // namespace hal
