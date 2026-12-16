#pragma once

/**
 * @file touch_cst816t.h
 * @brief CST816T 电容触摸驱动。
 *
 * 对外只提供按下状态与坐标，坐标已转换为 LVGL 逻辑坐标。
 */
namespace drivers {
namespace touch_cst816t {

struct Point {
    int x = 0;           ///< X 坐标（LVGL 逻辑坐标）
    int y = 0;           ///< Y 坐标（LVGL 逻辑坐标）
    bool pressed = false; ///< 是否处于触摸按下状态
};

/** @brief 初始化触摸芯片；@return 成功返回 true。 */
bool init();
/** @brief 读取一次触摸状态与坐标。 */
Point read();

} // namespace touch_cst816t
} // namespace drivers
