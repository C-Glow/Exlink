#pragma once
#include <Arduino.h>
#include <lvgl.h>
#include <TFT_eSPI.h>

/**
 * 显示/触摸/按键 HAL。
 * 拥有 TFT_eSPI 实例与 LVGL 驱动注册；对外只暴露 init() 与按键扫描。
 */
namespace hal {
namespace display {

TFT_eSPI& tft();

void init();          // TFT + LVGL disp/indev 注册 + 1ms tick 定时器

// 主菜单三向按键状态（供 keypad/滚动 UI 使用）
enum class Key : uint8_t { NONE, RIGHT, LEFT, PUSH };
Key readKey();        // 带长按/短按判定的非阻塞扫描

constexpr uint32_t SCREEN_W = 320;
constexpr uint32_t SCREEN_H = 240;

extern lv_indev_t* keypad_indev; // 键盘输入设备（App 里建 lv_group 时绑定）

} // namespace display
} // namespace hal
