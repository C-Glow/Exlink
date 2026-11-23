/**
 * Exlink PC 仿真 —— 自动操作脚本实现
 */
#include "sim_autopilot.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace sim_auto {

namespace {

std::vector<Step>     g_steps;
std::vector<KeyStep>  g_keys;
std::vector<SwipeStep> g_swipes;

void press(int frame, int key) { g_keys.push_back({frame, key}); }

void tap(int frame, int x, int y) {
    g_steps.push_back({frame, x, y, true});
    g_steps.push_back({frame + 3, x, y, false});
}

void swipe(int frame, int x1, int y1, int x2, int y2, int steps = 12) {
    g_swipes.push_back({frame, x1, y1, x2, y2, steps});
}

} // namespace

bool load(const char* name) {
    g_steps.clear();
    g_keys.clear();
    g_swipes.clear();
    if (!name || !*name) return false;

    if (!strcmp(name, "i2c-scan")) {
        /* I2C SCAN 界面：点右上角 SCAN 按钮 */
        tap(20, 245, 42);
        return true;
    }
    if (!strcmp(name, "back")) {
        /* 子界面：从左向右滑 → 返回（真机就是这个手势，没有返回按钮） */
        swipe(20, 20, 120, 280, 120, 14);
        return true;
    }
    if (!strcmp(name, "ble-tx")) {
        /* 无线串口界面：模拟手机写入一行数据（走 BLECharacteristicCallbacks::onWrite） */
        tap(30, 200, 40);
        return true;
    }
    if (!strcmp(name, "uart-rx")) {
        /* 串口助手：先点 OPEN 打开接收，再注入几行 */
        tap(15, 152, 46);
        return true;
    }
    if (!strcmp(name, "keys")) {
        /* 主菜单：用三向键走两格再按下，验证 lv_group 键盘导航 */
        press(25, 0); /* 右 */
        press(45, 0); /* 右 */
        press(65, 2); /* 按下 → 进入当前焦点项 */
        return true;
    }
    if (!strcmp(name, "power-presets")) {
        /* 功率计界面：依次点 11V / 5V / 3V3 预设 */
        tap(20, 176, 22);
        tap(40, 176, 49);
        tap(60, 176, 76);
        return true;
    }
    return false;
}

void tick(int frame, void (*touch)(int, int, bool)) {
    for (const Step& s : g_steps) {
        if (s.frame == frame) {
            if (getenv("EXLINK_AUTO_DBG")) {
                fprintf(stderr, "[auto] frame=%d touch(%d,%d,%d)\n", frame, s.x, s.y,
                        (int)s.down);
            }
            touch(s.x, s.y, s.down);
        }
    }
}

void tick_keys(int frame, void (*key)(int)) {
    for (const KeyStep& k : g_keys) {
        if (k.frame == frame) {
            if (getenv("EXLINK_AUTO_DBG")) {
                fprintf(stderr, "[auto] frame=%d key=%d\n", frame, k.key);
            }
            key(k.key);
        }
    }
}

void tick_swipe(int frame, void (*begin)(int, int, int, int, int), bool (*step)()) {
    for (const SwipeStep& s : g_swipes) {
        if (s.frame == frame) {
            if (getenv("EXLINK_AUTO_DBG")) {
                fprintf(stderr, "[auto] frame=%d swipe(%d,%d)->(%d,%d) steps=%d\n", frame, s.x1,
                        s.y1, s.x2, s.y2, s.steps);
            }
            begin(s.x1, s.y1, s.x2, s.y2, s.steps);
        }
    }
    /* 滑动开始后，后续每帧推进一步 */
    step();
}

} // namespace sim_auto
