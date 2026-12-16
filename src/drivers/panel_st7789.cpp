#include "drivers/panel_st7789.h"

#include <TFT_eSPI.h>

namespace drivers {
namespace panel_st7789 {
namespace {

// TFT_eSPI 内部保存 SPI 与窗口状态，全进程只保留一个实例。
TFT_eSPI g_tft;

} // namespace

void init() {
    g_tft.init();
    // rotation 1 对应物理正确的横屏方向；旋转只在此处设定，LVGL 侧不再叠加。
    g_tft.setRotation(1);
}

void push_area(int x, int y, int w, int h, const void* pixels, bool swap_bytes) {
    if (!pixels || w <= 0 || h <= 0) return;
    g_tft.startWrite();
    g_tft.setAddrWindow(x, y, w, h);
    g_tft.pushColors((uint16_t*)pixels, (uint32_t)(w * h), swap_bytes);
    g_tft.endWrite();
}

} // namespace panel_st7789
} // namespace drivers
