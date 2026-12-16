#pragma once
#include <cstdint>

/**
 * @file ina_sample.h
 * @brief INA226 的一次测量结果。
 *
 * 只保存数值，文本格式化由 domain::fmt 负责。
 */
namespace domain {

/** @brief INA226 测量数值。 */
struct InaSample {
    float    volts = 0.0f;        ///< 总线电压（V）
    float    amps = 0.0f;         ///< 电流（A）
    float    watts = 0.0f;        ///< 功率（W）
    float    charge_mah = 0.0f;   ///< 累计电荷（mAh）
    bool     valid = false;       ///< INA226 是否已找到并配置成功
    uint32_t stamp_ms = 0;        ///< 采样时刻（ms），用于计算真实 dt
};

} // namespace domain
