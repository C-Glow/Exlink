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
    if (!strcmp(name, "settings")) {
        // 设置页：切档试听 → 关提示音 → 关闭期间选 HIGH 只保存不发声 → 重开按保留档位试听
        // → 再次关闭 → RESET 应回到默认 ON + LOW。按钮中心取自控件树：
        // 开关(241,65)、LOW(153,109)、MID(203,109)、HIGH(253,109)、RESET(241,197)。
        // 步进 30 帧：按钮换色有约 0.2s 的过渡，截图须落在过渡结束后。
        tap(20, 203, 109);   // MID
        tap(50, 253, 109);   // HIGH
        tap(80, 153, 109);   // LOW
        tap(110, 241, 65);   // OFF
        tap(140, 253, 109);  // OFF 状态下选 HIGH
        tap(170, 241, 65);   // ON，应以 HIGH 试响
        tap(200, 241, 65);   // OFF
        tap(230, 241, 197);  // RESET
        return true;
    }
    if (!strcmp(name, "ota-page")) {
        // OTA 页面 Start Update 按钮中心（26+125/2, 198+32/2）；武装后由 --ota-selftest 注入 GATT 帧。
        tap(20, 88, 214);
        return true;
    }
    if (!strcmp(name, "settings-back")) {
        // 设置页：改 MID → 关提示音 → 点 BACK 回主菜单 → 再点 Settings 格重进 → 打开提示音，
        // 应沿用离开前保留的 MID 档位（试响占空比 12）。
        tap(20, 203, 109);   // MID
        tap(50, 241, 65);    // OFF
        tap(80, 250, 26);    // BACK
        tap(110, 252, 198);  // 主菜单 Settings 格（slot 11：x 221..284, y 160..236）
        tap(140, 241, 65);   // ON
        return true;
    }
    if (!strcmp(name, "layout-list")) {
        // HOME 网格 → Settings 切 LIST → BACK 回主菜单 → 在列表上纵向滑动。
        tap(20, 252, 198);   // Settings 格
        tap(50, 240, 153);   // LIST（Layout 卡片右半）
        tap(80, 250, 26);    // BACK
        g_swipes.push_back({110, 150, 200, 150, 70, 10});
        return true;
    }
    if (!strcmp(name, "layout-list-top")) {
        // 仅切到列表不滑动，用于检查列表首屏排版。
        tap(20, 252, 198);
        tap(50, 240, 153);
        tap(80, 250, 26);
        return true;
    }
    if (!strcmp(name, "layout-list-keys")) {
        // 列表模式下三向键右移 8 行，焦点应滚入视野，再按下进入 FRE Count。
        tap(20, 252, 198);
        tap(50, 240, 153);
        tap(80, 250, 26);
        for (int i = 0; i < 8; i++) press(110 + i * 8, 0);
        press(200, 2);
        return true;
    }
    if (!strcmp(name, "layout-list-tap")) {
        // 列表上滑后松手不应误触发；拖动停止后点可见行 I2C SCAN 应正常进入。
        tap(20, 252, 198);
        tap(50, 240, 153);
        tap(80, 250, 26);
        g_swipes.push_back({110, 150, 200, 150, 70, 10});
        tap(170, 140, 225);
        return true;
    }
    if (!strcmp(name, "kbd")) {
        // PWM OUT：点 FRE 输入框弹出数字键盘，用于检查键盘左右留边。
        tap(20, 130, 32);
        return true;
    }
    if (!strcmp(name, "layout-reset")) {
        // Settings 选 LIST 后 RESET，默认布局应回到 GRID。
        tap(20, 252, 198);
        tap(50, 240, 153);   // LIST
        tap(80, 241, 197);   // RESET
        tap(110, 250, 26);   // BACK
        return true;
    }
    if (!strcmp(name, "layout-switch-grid")) {
        // LIST 下三向键移到末尾 Settings 并进入，再点 GRID 切回网格。
        tap(20, 252, 198);
        tap(50, 240, 153);   // LIST
        tap(80, 250, 26);    // BACK
        for (int i = 0; i < 11; i++) press(110 + i * 8, 0);
        press(210, 2);       // 进入 Settings
        tap(240, 166, 153);  // GRID
        tap(270, 250, 26);   // BACK
        return true;
    }
    if (!strcmp(name, "power-presets")) {
        // 功率计界面：依次点 11V / 5V / 3V3 预设。
        tap(20, 176, 22);
        tap(40, 176, 49);
        tap(60, 176, 76);
        return true;
    }
    if (!strcmp(name, "uart-baud-reset")) {
        // 串口助手：展开 baud 下拉框，选中弹出列表里可见的 230400（列表 190,70 94x170，
        // 该项行中心在 y=154；列表被滚到当前选中项附近，9600 不在可见区），
        // 再右滑回主菜单重进 UART。常驻单例会保留 230400；每次进入新建实例应回默认 115200。
        tap(20, 237, 50);   // baud 下拉框 (190,30) 94x40 的中心
        tap(40, 237, 154);  // 选 230400，弹出列表关闭
        swipe(80, 20, 120, 280, 120, 14);   // 右滑返回主菜单
        tap(120, 252, 42);  // 主菜单 UART 格子 (221,4) 63x76 的中心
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
