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
    if (!strcmp(name, "home-swipe")) {
        /* 进子页面 → 滑回主菜单 → 再滑一次。
         * 第二轮滑动落在主菜单上，必须留在主菜单：
         * pop() 恢复主菜单时若忘了重新给控件加 EVENT_BUBBLE，
         * 手势冒不到屏幕，抬手会补发 CLICKED → 又点进一个 app。 */
        g_steps.push_back({20, 158, 121, true});
        g_steps.push_back({23, 158, 121, false});
        g_swipes.push_back({40, 20, 120, 280, 120, 14});   /* 回主菜单 */
        g_swipes.push_back({80, 20, 120, 280, 120, 14});   /* 主菜单上再滑 */
        return true;
    }
    if (!strcmp(name, "home-drag")) {
        /* 在主菜单网格上纵向拖动两次（旧布局这里会滚动面板）。
         * 面板一旦被滚动，LVGL 会让整块 280x236 失效 → 每次拖动都重绘 66k 像素，
         * 40MHz SPI 上单帧 26ms，手感就是"黏"。verify.sh 用这次运行的
         * flushed_px 断言压住这条回归：网格必须一屏放下、面板不可滚动。 */
        g_swipes.push_back({20, 120, 190, 120, 30, 10});
        g_swipes.push_back({50, 120, 30, 120, 190, 10});
        return true;
    }
    if (!strcmp(name, "cycle")) {
        /* 反复「进子页面 → 滑回主菜单」3 轮，验证：
         *   - 每次进出不会在屏幕上重复挂事件回调（scr_cbs 应恒为 2）
         *   - 返回后不会残留按压状态导致自动又进入 */
        for (int i = 0; i < 3; i++) {
            int base = 20 + i * 40;
            g_steps.push_back({base, 158, 121, true});      /* 点 I2C SCAN 格子 */
            g_steps.push_back({base + 3, 158, 121, false});
            g_swipes.push_back({base + 20, 20, 120, 280, 120, 10});
        }
        return true;
    }
    if (!strcmp(name, "hold-touch")) {
        /* 在子界面长按屏幕 30 帧（约 480ms > 400ms 长按阈值），
         * 用来验证「触摸长按不会误触发返回」。
         * 之前 LV_EVENT_LONG_PRESSED 对触摸同样生效，长按屏幕会 pop，
         * 松手时主菜单又被点一次 → 表现为「退出又进来」。 */
        g_steps.push_back({20, 160, 120, true});
        g_steps.push_back({50, 160, 120, false});
        return true;
    }
    if (!strcmp(name, "hold-then-tap")) {
        /* 长按屏幕后松手，什么都不该发生（不能退出，也不能跳转） */
        g_steps.push_back({20, 160, 120, true});
        g_steps.push_back({50, 160, 120, false});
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
    if (!strcmp(name, "game2048-back")) {
        /* 2048 界面：点右侧 BACK 退出（棋盘占满左侧，没有空白可以右滑）。 */
        tap(38, 252, 173);   /* BACK (220,160 64x26) */
        return true;
    }
    if (!strcmp(name, "game2048")) {
        /* 2048 界面：点 NEW 重开，再在棋盘上滑两轮 ← ↓ → ↑。
         * 棋盘是唯一的手势区（frame 59,33 202x202），滑动要落在格子内；
         * 连滑两轮是为了让"有效移动 → 生成新块"累积到肉眼可断言的程度。 */
        tap(20, 252, 150);   /* NEW (220,136 64x28) */
        /* 起点 → 终点，跨 60px / 8 帧 = 每帧 7.5px，第一帧 7.5<8 不触发，
         * 第二帧 15px 越过 kSwipeMin，正好走一步。 */
        const int swipes[4][4] = {
            {124, 110, 64, 110},    /* ← */
            {124, 110, 124, 170},   /* ↓ */
            {124, 110, 184, 110},   /* → */
            {124, 110, 124, 50},    /* ↑ */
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
