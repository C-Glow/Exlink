#pragma once
/**
 * @file sim_autopilot.h
 * @brief Exlink PC 仿真的自动操作脚本接口。
 *
 * 用「帧号 → 动作」的表格模拟点击、按键与滑动，使 CI / 无人值守也能验证
 * 按钮回调、界面跳转与扫描结果等交互链路。
 */
namespace sim_auto {

/** @brief 一次触摸按下或松开动作。 */
struct Step {
    int   frame;     ///< 执行帧号
    int   x, y;      ///< 逻辑坐标（0..319 / 0..239）
    bool  down;      ///< true 为按下，false 为松开
};

/** @brief 三向实体键动作。 */
struct KeyStep {
    int  frame;
    int  key;   ///< 0=右，1=左，2=按下
};

/** @brief 从 (x1,y1) 滑向 (x2,y2) 的返回手势，跨 @p steps 帧完成。 */
struct SwipeStep {
    int frame;
    int x1, y1, x2, y2;
    int steps;
};

/** @brief 按 `--autopilot NAME` 载入一套动作；@return 是否识别该名称。 */
bool load(const char* name);
/** @brief 执行当前帧到点的触摸动作。 */
void tick(int frame, void (*touch)(int, int, bool));
/** @brief 执行当前帧到点的按键动作。 */
void tick_keys(int frame, void (*key)(int));
/** @brief 启动当前帧到点的滑动，并推进所有进行中的滑动一步。 */
void tick_swipe(int frame, void (*begin)(int, int, int, int, int), bool (*step)());

} // namespace sim_auto
