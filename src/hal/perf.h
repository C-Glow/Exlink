#pragma once
/**
 * @file perf.h
 * @brief 帧率与分段耗时监测。
 *
 * 分段统计整帧、LVGL、App 与 SPI 耗时，用于定位卡顿瓶颈。
 *
 * setup 中调用 begin()；主循环每帧首尾调用 frame_begin()/frame_end()；
 * 统计每 2 秒自动打印一次。
 *
 * 输出格式：
 *   [perf] fps=58.9 frame=16.98ms lvgl=9.12ms app=1.03ms max=18.4ms
 */
#include <cstdint>

namespace hal {
namespace perf {

/** @brief 开启监测；默认关闭。 */
void begin();

/** @brief 标记整帧开始。 */
void frame_begin();
/** @brief 标记整帧结束，并触发周期上报。 */
void frame_end();

/** @brief 标记 App 分发阶段开始（可选）。 */
void app_begin();
/** @brief 标记 App 分发阶段结束（可选）。 */
void app_end();

/**
 * @brief 标记 SPI 刷屏阶段开始，在 flush 回调中调用。
 */
void spi_begin();
/** @brief 标记 SPI 刷屏阶段结束，用于拆出纯 SPI 传输耗时。 */
void spi_end();

/** @brief 立即打印一次统计。 */
void report();

} // namespace perf
} // namespace hal
