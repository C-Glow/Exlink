#pragma once
#include <cstdint>

/**
 * @file panel_st7789.h
 * @brief ST7789 面板（320x240）驱动。
 *
 * 面板初始化与像素推送独立于 LVGL 驱动注册：换屏或调 SPI 只改这里，
 * LVGL 版本升级只改 hal 层。
 */
namespace drivers {
namespace panel_st7789 {

/** @brief 初始化面板（SPI 与初始化序列）。 */
void init();

/**
 * @brief 推送一块像素到面板。
 * @param x 区域左上角 X 坐标。
 * @param y 区域左上角 Y 坐标。
 * @param w 区域宽度。
 * @param h 区域高度。
 * @param pixels 像素数据。
 * @param swap_bytes 是否逐字节交换；ST7789 需要大端，而 LV_COLOR_16_SWAP=0 时
 *                   LVGL 输出小端，因此需传 true。
 */
void push_area(int x, int y, int w, int h, const void* pixels, bool swap_bytes);

/** @brief 面板宽度（原始像素，非 LVGL 逻辑坐标）。 */
constexpr int kWidth = 320;
/** @brief 面板高度（原始像素，非 LVGL 逻辑坐标）。 */
constexpr int kHeight = 240;

} // namespace panel_st7789
} // namespace drivers
