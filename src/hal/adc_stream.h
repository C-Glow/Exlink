#pragma once
/**
 * Exlink 固件 —— ADC 采样调度（示波器用）
 *
 * 原 DSO 每帧 64 次 analogRead() ≈ 4.8ms，吃掉 60fps 预算的 29%。
 * 这里改成「每帧少量采样 + 环形缓冲」，开销降到约 1.2ms（占 7%），
 * 波形刷新不再拖慢整机。
 *
 * 主循环用法：
 *   hal::adc::start(pin, hz);          // DSO onEnter
 *   hal::adc::poll_batch(pin, 16);     // 每帧采 16 点（约 1.2ms）
 *   int n = hal::adc::fetch(buf, 64);  // 取点喂给 chart（非阻塞）
 *   hal::adc::stop();                  // DSO onExit
 */
#include <cstdint>

namespace hal {
namespace adc {

/** 环形缓冲点数 */
constexpr int kBufLen = 1024;

/** 启动采样会话（重置缓冲）。返回 false 表示使用分批模式 */
bool start(int pin, uint32_t sampleHz);

/** 结束采样会话并释放缓冲 */
void stop();

/** 是否高速 DMA 模式（本项目恒 false，保留接口便于将来切换） */
bool fast_mode();

/**
 * 每帧采 batch 个点写入环形缓冲。
 * batch 建议 16：约 1.2ms，占 60fps 预算的 7%，流畅度与波形密度兼顾。
 */
void poll_batch(int pin, int batch);

/** 缓冲里可取的点数 */
int batch_available();

/**
 * 取最多 count 个点（非阻塞）。
 * @return 实际取到的点数（不足时小于 count）
 */
int fetch(uint16_t* out, int count);

} // namespace adc
} // namespace hal
