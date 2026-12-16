#pragma once
/**
 * @file pins.h
 * @brief 板级引脚与默认参数常量，改板只需修改本文件。
 */
namespace hal {
namespace pins {

/// @name 触摸屏（CST816T，I2C）
/// @{
constexpr int TOUCH_SDA = 18;
constexpr int TOUCH_SCL = 21;
constexpr int TOUCH_RST = 16;
constexpr int TOUCH_INT = -1;
/// @}

/// @name 三向按键
/// @{
constexpr int KEY_RIGHT = 38;
constexpr int KEY_LEFT  = 39;
constexpr int KEY_PUSH  = 40;
constexpr uint32_t LONG_PRESS_MS = 300;
constexpr uint16_t BEEP_MS = 30;   ///< 按键提示音时长
/// @}

/// @name 蜂鸣器（LEDC 通道 1）
/// @{
constexpr int BUZZER_PIN    = 3;
constexpr int BUZZER_CH     = 1;
constexpr int BUZZER_FREQ   = 1000;
constexpr int BUZZER_RES    = 8;
constexpr int BUZZER_DUTY   = 3;   ///< 轻响占空比
/// @}

/// @name PWM 输出（LEDC 通道 2）
/// @{
constexpr int PWM_PIN  = 5;
constexpr int PWM_CH   = 2;
constexpr int PWM_RES  = 8;
/// @}

/// @name ADC 采样（DSO / 电压表）
/// @{
constexpr int ADC_PIN_A = 2;
constexpr int ADC_PIN_B = 4;
/// @}

/// @name INA226（I2C 与触摸共总线）
/// @{
constexpr int INA_SDA = 18;
constexpr int INA_SCL = 21;
/// @}

/// @name I2C SCAN 独立总线（板侧排针，接外部器件）
/// @{
constexpr int I2C_SCAN_SDA = 7;
constexpr int I2C_SCAN_SCL = 6;
/// @}

/** @brief 板载 LED 引脚。 */
constexpr int LED_PIN = 1;

} // namespace pins
} // namespace hal
