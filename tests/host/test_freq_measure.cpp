#include "check.h"
#include "domain/freq_measure.h"

void test_freq_measure() {
    // U05：125ms 窗口折成每秒就是 ×8；这条断言把窗口与换算绑在一起，
    // 改采样窗口时必须同步看到这里失败。
    CHECK(domain::pulses_to_hz(100) == 800);
    CHECK(domain::pulses_to_hz(0) == 0);          // U06
    CHECK(domain::pulses_to_hz(125) == 1000);
    CHECK(domain::pulses_to_hz(100, 0) == 0);     // 除零保护
    // 窗口改成 250ms 时同样 100 个脉冲对应 400Hz。
    CHECK(domain::pulses_to_hz(100, 250) == 400);
}
