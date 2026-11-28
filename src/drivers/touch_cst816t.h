#pragma once

/**
 * CST816T 电容触摸驱动。
 * 对外只给"按下/坐标"，坐标已变换到 LVGL 逻辑坐标，调用方不用再算。
 */
namespace drivers {
namespace touch_cst816t {

struct Point {
    int x = 0;
    int y = 0;
    bool pressed = false;
};

bool init();
Point read();

} // namespace touch_cst816t
} // namespace drivers
