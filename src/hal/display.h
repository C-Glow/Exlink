#pragma once
#include <Arduino.h>
#include <lvgl.h>

/**
 * 显示 HAL：只做 LVGL 驱动注册与回调翻译。
 *
 * 面板、触摸、按键的实现分别住在 drivers/panel_st7789、touch_cst816t、keys；
 * 这一层回答的是"LVGL 要什么"，不回答"硬件怎么点"。换屏只动 driver。
 */
namespace hal {
namespace display {

void init();          // TFT + LVGL disp/indev 注册 + 1ms tick 定时器

// 主菜单三向按键状态（供 keypad/滚动 UI 使用）
enum class Key : uint8_t { NONE, RIGHT, LEFT, PUSH };
Key readKey();        // 带长按/短按判定的非阻塞扫描

constexpr uint32_t SCREEN_W = 320;
constexpr uint32_t SCREEN_H = 240;

extern lv_indev_t* keypad_indev; // 键盘输入设备（App 里建 lv_group 时绑定）

} // namespace display
} // namespace hal
