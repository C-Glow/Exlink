/**
 * @file test_units.cpp
 * @brief 单位换算与占空比换算单测。
 */
#include "check.h"
#include "domain/units.h"

void test_units() {
    // U01 / U02：换算系数只有一处定义，改动必须被这两条钉住。
    CHECK_NEAR(domain::milli_volts_to_volts(5000), 5.0f, 1e-6);
    CHECK_NEAR(domain::micro_amps_to_amps(-1500000), -1.5f, 1e-6);
    CHECK_NEAR(domain::watts(5.0f, 2.0f), 10.0f, 1e-6);

    // U11：ADC 码值换算，越界码值钳到满量程——否则引脚过压/噪声会让
    // 示波器的 Vmax/Vpp 显示出 >3.3V 的读数，看着像硬件坏了。
    CHECK_NEAR(domain::adc_to_volts(0), 0.0f, 1e-6);
    CHECK_NEAR(domain::adc_to_volts(domain::kAdcFullScale), 3.3f, 1e-6);
    CHECK_NEAR(domain::adc_to_volts(4096), 3.3f, 1e-6);

    // U12：百分比到 8 位原始占空比只换算一次；重复换算会使 50% 饱和到 255。
    CHECK(domain::duty_pct_to_raw8(0) == 0);
    CHECK(domain::duty_pct_to_raw8(50) == 127);
    CHECK(domain::duty_pct_to_raw8(100) == 255);
    CHECK(domain::duty_pct_to_raw8(200) == 255);
}
