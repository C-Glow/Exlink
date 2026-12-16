#pragma once
/**
 * @file adc_stream.h
 * @brief ADC 分批采样与环形缓冲，供示波器使用。
 *
 * 每帧只做少量阻塞采样并写入环形缓冲，避免一次读满导致掉帧。
 *
 * 典型流程：onEnter 调用 start()，每帧调用 poll_batch() 与 fetch()，
 * onExit 调用 stop()。
 */
#include <cstdint>

namespace hal {
namespace adc {

/** @brief 环形缓冲容量（点数）。 */
constexpr int kBufLen = 1024;

/**
 * @brief 启动采样会话并重置缓冲。
 * @param pin ADC 引脚。
 * @param sampleHz 采样率（Hz）。
 * @return true 表示高速 DMA 模式；false 表示使用分批模式。
 */
bool start(int pin, uint32_t sampleHz);

/** @brief 结束采样会话并清空缓冲。 */
void stop();

/** @brief 当前是否为高速 DMA 模式；本实现恒为 false。 */
bool fast_mode();

/**
 * @brief 每帧采集 batch 个点并写入环形缓冲。
 * @param pin ADC 引脚。
 * @param batch 采样点数；建议 16，兼顾帧率与波形密度。
 */
void poll_batch(int pin, int batch);

/** @brief 缓冲中可取的采样点数。 */
int batch_available();

/**
 * @brief 非阻塞取出最多 @p count 个采样点。
 * @param out 输出缓冲区。
 * @param count 请求点数。
 * @return 实际取到的点数，不足时小于 count。
 */
int fetch(uint16_t* out, int count);

} // namespace adc
} // namespace hal
