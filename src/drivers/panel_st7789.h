#pragma once
#include <cstdint>

/**
 * ST7789 面板（320x240）驱动。
 *
 * 从 hal/display.cpp 拆出来的理由：那一层要同时管"面板怎么推像素"和
 * "LVGL 驱动怎么注册"，两件事的改动原因完全不同 —— 换屏或调 SPI 只该动这里，
 * LVGL 版本升级只该动 hal 层。
 */
namespace drivers {
namespace panel_st7789 {

void init();

/**
 * 把一块像素推上面板。
 * @param swap_bytes ST7789 要大端；LV_COLOR_16_SWAP=0 时 LVGL 给的是小端，
 *                   所以这里默认要逐字节交换（走 pushSwapBytePixels）。
 */
void push_area(int x, int y, int w, int h, const void* pixels, bool swap_bytes);

/** 面板宽高（原始像素，不是 LVGL 逻辑坐标）。 */
constexpr int kWidth = 320;
constexpr int kHeight = 240;

} // namespace panel_st7789
} // namespace drivers
