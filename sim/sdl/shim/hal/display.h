#pragma once
/**
 * Exlink PC 仿真 —— display HAL 替身（替换 src/hal/display.h）
 *
 * 真机的 display.cpp 绑死 TFT_eSPI + CST816T，PC 上无法编译；
 * 仿真版用 SDL3 开窗口、鼠标当触摸、键盘当三向按键，但对外暴露的符号
 * （SCREEN_W/H、Key、readKey、keypad_indev）与真机完全一致，
 * 因此 App 层代码一行都不用改。
 */
#include <cstdint>
#include <lvgl.h>

namespace hal {
namespace display {

constexpr uint32_t SCREEN_W = 320;
constexpr uint32_t SCREEN_H = 240;

/* 三向按键（右/左/按下），与真机 pins.h 语义一致 */
enum class Key : uint8_t { NONE, RIGHT, LEFT, PUSH };

void init();      /* 初始化 SDL 窗口 + LVGL disp/indev */
Key  readKey();   /* 仿真里由 SDL 键盘事件维护 */

extern lv_indev_t* keypad_indev;

/* ---- 仅仿真使用，App 层不要调用 ---- */
bool sim_pump();          /* 处理一次 SDL 事件与一帧呈现；返回 false 表示窗口关闭 */
void sim_set_touch(int x, int y, bool down);
void sim_push_key(Key k); /* 注入一次按键（供脚本 / 自测用） */
void sim_screenshot(const char* path);

/**
 * 累计「flush 到屏幕的像素数」与清零。
 *
 * 用来量"一次操作到底重绘了多少像素"：LVGL 只在脏区绘制，静态界面应为 0；
 * 一旦某个对象整块失效（例如面板被滚动），这个数会立刻跳到面板面积量级。
 * 真机上它直接换算成 SPI 时间（40MHz、16bpp = 0.4μs/像素）。
 */
uint64_t sim_flushed_px();
void     sim_reset_flushed_px();
void sim_set_scale(int scale);
int  sim_scale();

/**
 * 模拟一次向右滑动（真机上的返回手势）。
 * LVGL 的手势判定需要连续的 press → move → release，
 * 所以滑动能拆成多帧推进：
 *   sim_swipe_begin() 开始，随后每帧调一次 sim_swipe_step()
 */
void sim_swipe_begin(int fromX, int fromY, int toX, int toY, int steps);
bool sim_swipe_step();

/**
 * 无人值守模式：不等 vsync、不等事件，尽快把帧跑完（出图 / CI 用）。
 * 开启后帧率会远高于显示刷新率，但画面只用于截图核对，不追求观感。
 */
void sim_set_fast_mode(bool on);
bool sim_fast_mode();

/**
 * 目标帧率（D3D11 窗口模式 present 不阻塞，必须自己限速）。
 * 超出显示器刷新率会撕裂，建议保持 60。
 */
void sim_set_target_fps(int fps);
int  sim_target_fps();

} // namespace display
} // namespace hal
