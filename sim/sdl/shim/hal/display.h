#pragma once
/**
 * @file display.h
 * @brief Exlink PC 仿真的 display HAL 替身，替换 src/hal/display.h。
 *
 * 真机 display.cpp 绑死 TFT_eSPI + CST816T，PC 上无法编译。仿真版用 SDL3 开窗口、
 * 鼠标充当触摸、键盘充当三向按键，但对外暴露的符号与真机一致，App 层无需改动。
 */
#include <cstdint>
#include <lvgl.h>

namespace hal {
namespace display {

constexpr uint32_t SCREEN_W = 320;
constexpr uint32_t SCREEN_H = 240;

/** @brief 三向按键，与真机 pins.h 语义一致。 */
enum class Key : uint8_t { NONE, RIGHT, LEFT, PUSH };

/** @brief 初始化 SDL 窗口及 LVGL 显示、输入设备。 */
void init();
/** @brief 读取由 SDL 键盘事件维护的当前按键。 */
Key  readKey();

extern lv_indev_t* keypad_indev;

/** @name 仅仿真使用的接口，App 层不要调用 */
/// @{
/** @brief 处理一轮 SDL 事件并呈现一帧；@return false 表示窗口已关闭。 */
bool sim_pump();
/** @brief 直接注入触摸坐标与按下状态。 */
void sim_set_touch(int x, int y, bool down);
/** @brief 注入一次按键，供脚本与自测使用。 */
void sim_push_key(Key k);
/** @brief 将当前帧保存为 BMP 文件 @p path。 */
void sim_screenshot(const char* path);

/**
 * @brief 读取并清零累计 flush 到屏幕的像素数。
 *
 * 用于量化一次操作的重绘量：LVGL 只绘制脏区，静态界面应为 0；对象整块失效
 * （例如面板被滚动）时数值会立即升到面板面积量级。真机上可按 40MHz、16bpp
 * 即 0.4μs/像素换算为 SPI 时间。
 */
uint64_t sim_flushed_px();
void     sim_reset_flushed_px();
/** @brief 设置/读取仿真显示缩放倍数。 */
void sim_set_scale(int scale);
int  sim_scale();

/**
 * @brief 模拟一次向右滑动返回手势。
 *
 * LVGL 手势判定需要连续的 press → move → release，因此先调用 sim_swipe_begin()，
 * 随后每帧调用一次 sim_swipe_step() 推进。
 */
void sim_swipe_begin(int fromX, int fromY, int toX, int toY, int steps);
/** @brief 推进一步滑动；@return 是否仍有后续帧。 */
bool sim_swipe_step();

/**
 * @brief 开关无人值守快进模式。
 *
 * 开启后不等 vsync 与事件，尽快跑完帧，供出图 / CI 使用；帧率会远高于显示刷新率。
 */
void sim_set_fast_mode(bool on);
bool sim_fast_mode();

/**
 * @brief 设置/读取目标帧率。
 *
 * D3D11 窗口模式 present 不阻塞，需自行限速；超出显示器刷新率会撕裂，建议保持 60。
 */
void sim_set_target_fps(int fps);
int  sim_target_fps();
/// @}

} // namespace display
} // namespace hal
