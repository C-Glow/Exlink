/**
 * Exlink 固件 —— 帧率 / 耗时监测实现
 *
 * 用 esp_timer_get_time()（微秒）分段计时。
 * 开销：每帧若干次 esp_timer 调用 ≈ 几 μs，可忽略。
 *
 * 三个指标的分工：
 *   lvgl : lv_timer_handler() 全程（= LVGL 软件渲染 + SPI 刷屏）
 *   spi  : flush_cb 里 pushColors 的纯传输时间（lvgl 的子集）
 *   app  : AppManager::loop()（各 App 的 onLoop + 后台服务）
 *
 * 于是「LVGL 软件渲染」≈ lvgl - spi，能直接看出瓶颈在总线还是在画图。
 */
#include "perf.h"

#include <Arduino.h>

namespace hal {
namespace perf {

namespace {

bool     s_enabled = false;
uint64_t s_frameStart = 0;
uint64_t s_appStart   = 0;
uint64_t s_spiStart   = 0;
uint64_t s_lvglUs = 0;  /* 累计 lv_timer_handler 耗时 */
uint64_t s_spiUs  = 0;  /* 累计 SPI 传输耗时 */
uint64_t s_appUs  = 0;  /* 累计 App 分发耗时 */
uint64_t s_totalUs = 0; /* 累计整帧耗时 */
uint32_t s_frames  = 0;
uint32_t s_maxFrameUs = 0;
uint32_t s_lastReportMs = 0;

} // namespace

void begin() {
    s_enabled = true;
    s_lastReportMs = millis();
    Serial.println("[perf] enabled (fps / lvgl / spi / app timing)");
}

void frame_begin() {
    if (!s_enabled) return;
    s_frameStart = esp_timer_get_time();
}

void app_begin() {
    if (!s_enabled) return;
    s_appStart = esp_timer_get_time();
    /* 结算 LVGL 阶段：frame_begin → app_begin 就是 lv_timer_handler() 全程 */
    s_lvglUs += s_appStart - s_frameStart;
}

void app_end() {
    if (!s_enabled) return;
    s_appUs += esp_timer_get_time() - s_appStart;
}

void spi_begin() {
    if (!s_enabled) return;
    s_spiStart = esp_timer_get_time();
}

void spi_end() {
    if (!s_enabled) return;
    s_spiUs += esp_timer_get_time() - s_spiStart;
}

void frame_end() {
    if (!s_enabled) return;
    uint64_t now = esp_timer_get_time();
    uint64_t total = now - s_frameStart;

    s_totalUs += total;
    s_frames++;
    if (total > s_maxFrameUs) s_maxFrameUs = (uint32_t)total;

    uint32_t ms = millis();
    if (ms - s_lastReportMs >= 2000) {
        s_lastReportMs = ms;
        report();
    }
}

void report() {
    if (!s_enabled || s_frames == 0) return;

    double fps     = s_totalUs ? (double)s_frames * 1e6 / (double)s_totalUs : 0.0;
    double frameMs = s_totalUs / (double)s_frames / 1000.0;
    double lvglMs  = s_lvglUs / (double)s_frames / 1000.0;
    double spiMs   = s_spiUs  / (double)s_frames / 1000.0;
    double appMs   = s_appUs  / (double)s_frames / 1000.0;
    double maxMs   = s_maxFrameUs / 1000.0;
    /* lvgl 减去 spi 就是 LVGL 自己画图的时间 */
    double drawMs  = lvglMs > spiMs ? lvglMs - spiMs : 0.0;

    Serial.printf("[perf] fps=%.1f frame=%.2fms lvgl=%.2fms(spi=%.2f draw=%.2f) app=%.2fms max=%.1fms\n",
                  fps, frameMs, lvglMs, spiMs, drawMs, appMs, maxMs);

    s_frames = 0;
    s_lvglUs = s_spiUs = s_appUs = s_totalUs = 0;
    s_maxFrameUs = 0;
}

} // namespace perf
} // namespace hal
