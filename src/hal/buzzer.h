#pragma once
#include <Arduino.h>

/**
 * 蜂鸣器 HAL：非阻塞短鸣。
 * beep() 只登记时长，由 tick() 在主循环里关闭，不再占用 CPU 等待。
 */
namespace hal {
namespace buzzer {

void init();                              // LEDC 通道挂载，静音
void beep(uint16_t ms = 30);              // 非阻塞：触发一次短鸣
void tick();                              // 主循环调用：到点自动关响

} // namespace buzzer
} // namespace hal
