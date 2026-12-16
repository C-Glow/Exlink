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
    // ESP32-S3 上 TFT_eSPI 不支持 DMA，且 ADC 连续模式 API 与当前核心版本不一致。
    return false;
}

bool start(int, uint32_t) {
    s_write = 0;
    s_read  = 0;
    return false;
}

void stop() {
    s_write = 0;
    s_read  = 0;
}

void poll_batch(int pin, int batch) {
    // 写满时覆盖最旧数据：示波器只需要最近的一段波形。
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
