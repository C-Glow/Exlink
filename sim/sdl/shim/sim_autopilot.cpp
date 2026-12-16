/**
 * @file sim_autopilot.cpp
 * @brief Exlink PC 仿真的自动操作脚本实现。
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
        // 点 I2C SCAN 界面右上角的 SCAN 按钮。
        tap(20, 245, 42);
        return true;
    }
    if (!strcmp(name, "back")) {
        // 子界面的右滑返回手势，与真机一致。
        swipe(20, 20, 120, 280, 120, 14);
        return true;
    }
    if (!strcmp(name, "home-swipe")) {
        // 进子页面 → 滑回主菜单 → 再滑一次。pop() 恢复主菜单时必须重新挂
        // EVENT_BUBBLE，否则第二次滑动会补发 CLICKED 而误进 App。
        g_steps.push_back({20, 158, 121, true});
        g_steps.push_back({23, 158, 121, false});
        g_swipes.push_back({40, 20, 120, 280, 120, 14});   // 回主菜单
        g_swipes.push_back({80, 20, 120, 280, 120, 14});   // 主菜单上再滑
        return true;
    }
    if (!strcmp(name, "home-drag")) {
        // 在主菜单网格上纵向拖动两次。verify.sh 用 flushed_px 断言面板不可滚动，
        // 防止整块 280x236 失效导致每次拖动重绘约 66k 像素。
        g_swipes.push_back({20, 120, 190, 120, 30, 10});
        g_swipes.push_back({50, 120, 30, 120, 190, 10});
        return true;
    }
    if (!strcmp(name, "cycle")) {
        // 反复「进子页面 → 滑回主菜单」3 轮，验证屏幕回调不累积、按压状态不残留。
        for (int i = 0; i < 3; i++) {
            int base = 20 + i * 40;
            g_steps.push_back({base, 158, 121, true});      // 点 I2C SCAN 格子
            g_steps.push_back({base + 3, 158, 121, false});
            g_swipes.push_back({base + 20, 20, 120, 280, 120, 10});
        }
        return true;
    }
    if (!strcmp(name, "hold-touch")) {
        // 在子界面长按屏幕 30 帧（约 480ms，超过 400ms 长按阈值），
        // 验证触摸长按不会误触发返回并在松手时再次进入。
        g_steps.push_back({20, 160, 120, true});
        g_steps.push_back({50, 160, 120, false});
        return true;
    }
    if (!strcmp(name, "hold-then-tap")) {
        // 长按屏幕后松手不应退出或跳转。
        g_steps.push_back({20, 160, 120, true});
        g_steps.push_back({50, 160, 120, false});
        return true;
    }
    if (!strcmp(name, "ble-tx")) {
        // 无线串口界面：模拟手机写入一行数据（走 BLECharacteristicCallbacks::onWrite）。
        tap(30, 200, 40);
        return true;
    }
    if (!strcmp(name, "uart-rx")) {
        // 串口助手：点 OPEN 打开接收。
        tap(15, 152, 46);
        return true;
    }
    if (!strcmp(name, "keys")) {
        // 主菜单：用三向键右移两格再按下，验证 lv_group 键盘导航。
        press(25, 0);
        press(45, 0);
        press(65, 2);  // 按下 → 进入当前焦点项
        return true;
    }
    if (!strcmp(name, "game2048-back")) {
        // 2048 界面：棋盘占满左侧、没有空白可右滑，只能点右侧 BACK 退出。
        tap(38, 252, 173);   // BACK (220,160 64x26)
        return true;
    }
    if (!strcmp(name, "game2048")) {
        // 点 NEW 重开，再在棋盘上滑两轮 ← ↓ → ↑；棋盘是唯一手势区（59,33 202x202）。
        tap(20, 252, 150);   // NEW (220,136 64x28)
        // 跨 60px / 8 帧 = 每帧 7.5px：首帧未达 kSwipeMin=8，第二帧 15px 触发一次移动。
        const int swipes[4][4] = {
            {124, 110, 64, 110},    // ←
            {124, 110, 124, 170},   // ↓
            {124, 110, 184, 110},   // →
            {124, 110, 124, 50},    // ↑
        };
        int f = 36;
        for (int round = 0; round < 2; round++) {
            for (int i = 0; i < 4; i++) {
                swipe(f, swipes[i][0], swipes[i][1], swipes[i][2], swipes[i][3], 8);
                f += 20;   // 8 帧滑完 + 余量，别让两次 swipe 抢同一个 tick
            }
        }
        return true;
    }
    if (!strcmp(name, "power-presets")) {
        // 功率计界面：依次点 11V / 5V / 3V3 预设。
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
    // 滑动开始后，后续每帧推进一步。
    step();
}

} // namespace sim_auto
