/**
 * @file test_fmt.cpp
 * @brief 电压、电流、功率与电荷量格式化单测。
 */
#include "check.h"
#include "domain/fmt.h"

void test_fmt() {
    char buf[16];

    // U07：>10 两位小数、否则三位 —— 屏上宽度固定，位数一变整行数字就左右跳。
    domain::format_volts(buf, sizeof(buf), 5.0f);
    CHECK_STR(buf, "5.000");
    domain::format_volts(buf, sizeof(buf), 12.3f);
    CHECK_STR(buf, "12.30");
    domain::format_volts(buf, sizeof(buf), -12.3f);
    CHECK_STR(buf, "-12.30");

    domain::format_amps(buf, sizeof(buf), 0.0012f);
    CHECK_STR(buf, "0.001");
    domain::format_watts(buf, sizeof(buf), 25.5f);
    CHECK_STR(buf, "25.50");

    // 电荷量级跨度大，固定三位小数。
    domain::format_mah(buf, sizeof(buf), 0.0f);
    CHECK_STR(buf, "0.000");
    domain::format_mah(buf, sizeof(buf), 12.3456f);
    CHECK_STR(buf, "12.346");

    // 空指针/零容量不能崩（调用方传错时宁可什么都不写）。
    domain::format_volts(nullptr, 8, 1.0f);
    domain::format_volts(buf, 0, 1.0f);
    CHECK(1);
}
