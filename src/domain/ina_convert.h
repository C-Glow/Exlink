#pragma once
#include <cstdint>

#include "domain/ina_sample.h"

/**
 * INA226 原始寄存器值 → InaSample。
 *
 * 单独成文件是因为这里有一条值得被测试钉住的业务规则：电流超过 20A 视为
 * 无效读数归零（INA226 在那个区间已经饱和，读出来的是噪声）。
 * 原来这条规则埋在 ina_service.cpp 的采样函数里，改一行没人知道有没有影响别处。
 */
namespace domain {

struct InaRaw {
    uint32_t bus_mv = 0;
    int64_t  shunt_ua = 0;   // 已按分流电阻换算后的微安
};

/** 超过这个电流认为是噪声（INA226 量程边界）。 */
constexpr int64_t kOverCurrentUa = 20LL * 1000 * 1000;

/**
 * @param now_ms        本次采样时刻
 * @param prev_ms       上次采样时刻（首次传 0 或 now_ms，dt 按 0 处理）
 * @param prev_charge_mah 上次的累计电荷
 *
 * 累计电荷必须乘真实 dt：现状每 100ms 加一次电流值、把"安"当"安·秒"用，
 * 读数与真实电荷差一个数量级，而且采样间隔一改就全错。
 */
InaSample convert(const InaRaw& raw, uint32_t now_ms, uint32_t prev_ms,
                  float prev_charge_mah);

} // namespace domain
