/**
 * @file test_ina_convert.cpp
 * @brief INA226 采样换算与电荷累计单测。
 */
#include "check.h"
#include "domain/ina_convert.h"

void test_ina_convert() {
    domain::InaRaw raw;
    raw.bus_mv   = 5000;      // 5V
    raw.shunt_ua = 1000000;   // 1A

    // U03：累计电荷必须按真实 dt 计算，与采样间隔成正比。
    const auto a = domain::convert(raw, 1000, 900, 0.0f);    // dt = 100ms
    const auto b = domain::convert(raw, 1000, 800, 0.0f);    // dt = 200ms
    CHECK_NEAR(b.charge_mah / a.charge_mah, 2.0, 0.01);

    // 首次采样（prev_ms = 0）不产生电荷，避免开机就跳一个数。
    const auto first = domain::convert(raw, 1000, 0, 0.0f);
    CHECK_NEAR(first.charge_mah, 0.0f, 1e-6);

    // 时间倒流（millis 回绕）按 dt=0，不能记出负电荷。
    const auto back = domain::convert(raw, 500, 900, 3.0f);
    CHECK_NEAR(back.charge_mah, 3.0f, 1e-6);

    // U04：超过 20A 视为饱和区噪声，归零而不是显示一个巨大电流。
    domain::InaRaw over = raw;
    over.shunt_ua = domain::kOverCurrentUa + 1;
    const auto o = domain::convert(over, 1000, 900, 0.0f);
    CHECK_NEAR(o.amps, 0.0f, 1e-6);
    CHECK_NEAR(o.watts, 0.0f, 1e-6);

    // 边界：正好等于阈值仍然算有效读数。
    domain::InaRaw edge = raw;
    edge.shunt_ua = domain::kOverCurrentUa;
    const auto e = domain::convert(edge, 1000, 900, 0.0f);
    CHECK_NEAR(e.amps, 20.0f, 1e-3);

    CHECK(a.valid);
    CHECK(!(a.stamp_ms != 1000));
}
