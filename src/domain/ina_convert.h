#pragma once
#include <cstdint>

#include "domain/ina_sample.h"

/**
 * @file ina_convert.h
 * @brief INA226 原始采样值到 InaSample 的换算。
 *
 * 电流超过 20 A 视为饱和噪声并归零，该规则由单测固定。
 */
namespace domain {

/** @brief INA226 原始采样值。 */
struct InaRaw {
    uint32_t bus_mv = 0;     ///< 总线电压（mV）
    int64_t  shunt_ua = 0;   ///< 已按分流电阻换算的电流（uA）
};

/** @brief 过流阈值（uA），超过该值视为 INA226 饱和噪声。 */
constexpr int64_t kOverCurrentUa = 20LL * 1000 * 1000;

/**
 * @brief 将原始采样值换算为 InaSample，并按真实 dt 累计电荷。
 * @param raw 原始采样值。
 * @param now_ms 本次采样时刻（ms）。
 * @param prev_ms 上次采样时刻（ms）；0 或时间倒流时 dt 按 0 处理。
 * @param prev_charge_mah 上次的累计电荷（mAh）。
 * @return 换算后的采样结果。
 *
 * 累计电荷必须乘真实 dt，采样间隔变化时结果仍保持正确。
 */
InaSample convert(const InaRaw& raw, uint32_t now_ms, uint32_t prev_ms,
                  float prev_charge_mah);

} // namespace domain
