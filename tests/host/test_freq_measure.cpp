/**
 * @file test_freq_measure.cpp
 * @brief 脉冲计数到频率换算单测。
 */
#include "check.h"
#include "domain/freq_measure.h"

void test_freq_measure() {
    // U05：125ms 窗口折成每秒就是 ×8；采样窗口与换算系数绑定，改窗口时此断言应同步失败。
    CHECK(domain::pulses_to_hz(100) == 800);
    CHECK(domain::pulses_to_hz(0) == 0);          // U06
    CHECK(domain::pulses_to_hz(125) == 1000);
    CHECK(domain::pulses_to_hz(100, 0) == 0);     // 除零保护
    // 窗口改成 250ms 时同样 100 个脉冲对应 400Hz。
    CHECK(domain::pulses_to_hz(100, 250) == 400);
}
