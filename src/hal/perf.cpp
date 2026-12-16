#include "perf.h"

#include <Arduino.h>

namespace hal {
namespace perf {

namespace {

bool     s_enabled = false;
uint64_t s_frameStart = 0;
uint64_t s_appStart   = 0;
uint64_t s_spiStart   = 0;
uint64_t s_lvglUs = 0;
uint64_t s_spiUs  = 0;
uint64_t s_appUs  = 0;
uint64_t s_totalUs = 0;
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
    // frame_begin 到 app_begin 即 lv_timer_handler() 全程。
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
    // LVGL 软件渲染耗时 ≈ lvgl - spi。
    double drawMs  = lvglMs > spiMs ? lvglMs - spiMs : 0.0;

    Serial.printf("[perf] fps=%.1f frame=%.2fms lvgl=%.2fms(spi=%.2f draw=%.2f) app=%.2fms max=%.1fms\n",
                  fps, frameMs, lvglMs, spiMs, drawMs, appMs, maxMs);

    s_frames = 0;
    s_lvglUs = s_spiUs = s_appUs = s_totalUs = 0;
    s_maxFrameUs = 0;
}

} // namespace perf
} // namespace hal
