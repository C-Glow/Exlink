/**
 * Exlink 固件 —— ADC 采样调度（示波器用）
 *
 * 背景：
 *   原 DSO 每帧调 64 次 analogRead()。ESP32-S3 上每次 analogRead() 都要做
 *   「引脚→通道」查表 + periman 查询 + 阻塞等待转换完成，单次约 50~100μs，
 *   64 次 ≈ 4.8ms，直接吃掉 60fps 预算（16.7ms）的 29%。
 *   表现为：波形刷新时整机掉帧、按键响应变慢。
 *
 * 方案（分批采样 + 环形缓冲）：
 *   每帧只做少量阻塞采样（默认 16 次 ≈ 1.2ms，占预算 7%），
 *   数据进环形缓冲；onLoop 从缓冲取点喂给 chart。
 *   —— 相比原来 8 倍开销下降，且完全不依赖不稳定的底层 API。
 *
 * 为什么不用 ADC 连续模式 DMA：
 *   - 本项目的 Arduino 3.3.12 / ESP-IDF 5.5 组合里，
 *     esp_adc/adc_continuous.h 的释放函数、输出格式枚举与旧文档不一致，
 *     强行适配会引入编译风险；
 *   - TFT_eSPI 在 ESP32-S3 上也不支持 DMA（官方编译警告）；
 *   - 分批采样已经拿到主要收益（4.8ms → 1.2ms），性价比最高。
 */
#include "adc_stream.h"

#include <Arduino.h>

namespace hal {
namespace adc {

namespace {

uint16_t s_ring[kBufLen];
int      s_write = 0;
int      s_read  = 0;

} // namespace

bool fast_mode() {
    /* 没有 DMA，恒为分批模式 */
    return false;
}

bool start(int, uint32_t) {
    s_write = 0;
    s_read  = 0;
    return false; /* false = 分批模式（DSO 据此选择调用 poll_batch） */
}

void stop() {
    s_write = 0;
    s_read  = 0;
}

void poll_batch(int pin, int batch) {
    /* 每帧采 batch 个点，写进环形缓冲。
     * 环形缓冲写满时覆盖最旧数据 —— 示波器只需要最近的一段波形。 */
    for (int i = 0; i < batch; i++) {
        s_ring[s_write % kBufLen] = (uint16_t)analogRead(pin);
        s_write++;
    }

}

int batch_available() {
    return s_write - s_read;
}

int fetch(uint16_t* out, int count) {
    if (count <= 0) return 0;
    int have = s_write - s_read;
    if (have <= 0) return 0;

    int n = (have < count) ? have : count;
    for (int i = 0; i < n; i++) {
        out[i] = s_ring[(s_read + i) % kBufLen];
    }
    s_read += n;
    return n;
}

} // namespace adc
} // namespace hal
