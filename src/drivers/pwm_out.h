#pragma once
#include <cstdint>

/**
 * @file pwm_out.h
 * @brief PWM 输出驱动（LEDC 通道 2 / GPIO5）。
 *
 * App 只表达频率与占空比；LEDC 外设配置集中在这一层，避免 App 依赖 ESP32 外设 API。
 */
namespace drivers {
namespace pwm_out {

/**
 * @brief 配置并启动输出；freq_hz=0 或 duty_pct=0 等价于 stop()。
 * @param freq_hz 目标频率（Hz）。
 * @param duty_pct 占空比百分比（0..100）。
 * @return 参数合法并成功配置返回 true；非法参数不会配置外设。
 *
 * 只有参数变化时才重配 LEDC，因为重配会重置定时器导致输出抖动。
 */
bool start(uint32_t freq_hz, uint8_t duty_pct);

/**
 * @brief 仅修改占空比，频点不变时走此路径，避免重配定时器。
 * @param duty_pct 占空比百分比（0..100）。
 * @return 成功返回 true。
 */
bool set_duty(uint8_t duty_pct);

/** @brief 停止输出并归零；离开界面时必须调用，否则引脚持续输出波形。 */
void stop();

/** @brief 当前配置的输出频率（Hz）。 */
uint32_t freq_hz();
/** @brief 当前配置的占空比百分比。 */
uint8_t  duty_pct();

} // namespace pwm_out
} // namespace drivers
