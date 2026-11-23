#pragma once
/**
 * Exlink PC 仿真 —— 自动操作脚本（无头验证用）
 *
 * 用「帧号 → 动作」的表格模拟人在窗口里点点点，
 * 让 CI / 无人值守也能验证交互链路（按钮回调、界面跳转、扫描结果）。
 */
namespace sim_auto {

struct Step {
    int   frame;     /* 第几帧执行 */
    int   x, y;      /* 逻辑坐标（0..319 / 0..239） */
    bool  down;      /* true=按下，false=松开 */
};

/* 按键动作：用三向键模拟真机上的实体键 */
struct KeyStep {
    int  frame;
    int  key;   /* 0=右 1=左 2=按下 */
};

/* 滑动动作：从 (x1,y1) 向 (x2,y2) 滑，跨 steps 帧完成（真机的返回手势） */
struct SwipeStep {
    int frame;
    int x1, y1, x2, y2;
    int steps;
};

/* 由命令行 --autopilot NAME 选择的一套动作 */
bool load(const char* name);
/* 在当前帧执行到点的动作 */
void tick(int frame, void (*touch)(int, int, bool));
void tick_keys(int frame, void (*key)(int));
/* 在当前帧推进滑动 */
void tick_swipe(int frame, void (*begin)(int, int, int, int, int), bool (*step)());

} // namespace sim_auto
