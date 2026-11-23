#pragma once
/**
 * Exlink 固件 —— 帧率 / 耗时监测
 *
 * 目的：实机上「感觉卡」很难定位，这里把每帧的耗时拆开量：
 *   - lvgl   : lv_timer_handler() 的耗时（含 SPI 刷屏阻塞）
 *   - app    : AppManager::loop()（各 App 的 onLoop + 后台服务 tick）
 *   - frame  : 整帧墙钟
 *
 * 用法：
 *   hal::perf::begin();                 // setup 里开一次
 *   hal::perf::frame_begin();            // loop() 开头
 *   ... 干活 ...
 *   hal::perf::frame_end();              // loop() 结尾
 *   hal::perf::report();                 // 每 2 秒打印一次（自动）
 *
 * 串口输出格式：
 *   [perf] fps=58.9 frame=16.98ms lvgl=9.12ms app=1.03ms max=18.4ms
 */
#include <cstdint>

namespace hal {
namespace perf {

/** 开启监测（默认关，避免影响正常固件输出） */
void begin();

/** 每帧开始/结束 */
void frame_begin();
void frame_end();

/** 标记 App 分发阶段的起止（可选，用于细分） */
void app_begin();
void app_end();

/**
 * 标记 SPI 刷屏阶段的起止（在 flush_cb 里调用）。
 * 用来把 lvgl 总耗时拆成「LVGL 软件渲染」和「SPI 传输」两部分 ——
 * 只有拆开才知道该优化渲染还是该优化总线。
 */
void spi_begin();
void spi_end();

/** 立即打印一次统计 */
void report();

} // namespace perf
} // namespace hal
