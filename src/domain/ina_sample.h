#pragma once
#include <cstdint>

/**
 * INA226 的一次测量结果（数值，不是字符串）。
 *
 * 现状 InaData 存的是格式化好的 char[12]，导致：服务层干 UI 的活、
 * 想算累计电荷还得回头解析自己的字符串、单测只能比字符串。
 * 这里只放数值，格式化成文本是 domain::fmt 的事。
 */
namespace domain {

struct InaSample {
    float    volts = 0.0f;
    float    amps = 0.0f;
    float    watts = 0.0f;
    float    charge_mah = 0.0f;   // 累计电荷
    bool     valid = false;       // INA 是否已找到并配置成功
    uint32_t stamp_ms = 0;        // 采样时刻，供算真实 dt
};

} // namespace domain
