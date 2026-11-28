#include "drivers/panel_st7789.h"

#include <TFT_eSPI.h>

namespace drivers {
namespace panel_st7789 {
namespace {

/* 面板实例只能有一份：TFT_eSPI 内部持有 SPI 配置与窗口状态，
 * 多份会互相覆盖 setAddrWindow 的状态。 */
TFT_eSPI g_tft;

} // namespace

void init() {
    g_tft.init();
    /* rotation 1 才是物理正确的横屏方向（rotation 3 会上下颠倒）。
     * 方向只在这里定一次，LVGL 侧不要再叠加软件旋转。 */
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
