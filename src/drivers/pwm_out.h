#pragma once
#include <cstdint>

/**
 * PWM 输出（LEDC 通道 2 / GPIO5）。
 *
 * 收在这里的原因：pwm_app 原来直接调 ledcAttachChannel / ledcWriteChannel，
 * App 层因此认识 ESP32 外设 API，仿真器也得为它造一套 LEDC 替身。
 * 现在 App 只说「我要 1kHz、30%」，怎么配外设是这一层的事。
 */
namespace drivers {
namespace pwm_out {

/**
 * 配置并启动输出。freq_hz=0 或 duty_pct=0 等价于 stop()。
 * 只有参数真的变了才重配 LEDC —— 重配会重置定时器，
 * 每帧无脑调一次会让输出抖成一片。
 */
bool start(uint32_t freq_hz, uint8_t duty_pct);

/** 只改占空比（频点不变时走这条，省一次定时器重配）。 */
bool set_duty(uint8_t duty_pct);

/** 停止输出并归零。离开界面时必须调，否则引脚一直有波形。 */
void stop();

uint32_t freq_hz();
uint8_t  duty_pct();

} // namespace pwm_out
} // namespace drivers
