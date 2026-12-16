#pragma once
#include <Arduino.h>
#include <lvgl.h>

/**
 * @file display.h
 * @brief 显示 HAL：LVGL 驱动注册与输入回调翻译。
 *
 * 面板、触摸、按键的硬件实现分别位于 drivers/ 下，换屏只需替换 driver。
 */
namespace hal {
namespace display {

/** @brief 初始化面板、触摸、按键，并注册 LVGL 显示/输入设备与 1ms tick 定时器。 */
void init();

/** @brief 三向按键状态。 */
enum class Key : uint8_t { NONE, RIGHT, LEFT, PUSH };
/** @brief 非阻塞读取按键状态；@return 当前按下的按键，无按键返回 NONE。 */
Key readKey();

/** @brief 屏幕宽度（像素）。 */
constexpr uint32_t SCREEN_W = 320;
/** @brief 屏幕高度（像素）。 */
constexpr uint32_t SCREEN_H = 240;

extern lv_indev_t* keypad_indev;   ///< LVGL 键盘输入设备

} // namespace display
} // namespace hal
