#include "drivers/keys.h"

#include <Arduino.h>

#include "hal/pins.h"
#include "hal/log.h"

namespace drivers {
namespace keys {
namespace {

bool     g_long_fired = false;
bool     g_push_down = false;
uint32_t g_push_start_ms = 0;
bool     g_long_sent = false;   // 长按只触发一次

} // namespace

void init() {
    /* 按键是接地式接法，必须开内部上拉。浮空时 digitalRead 会随机读到 LOW，
     * 被当成"一直按住"，表现为列表不停滚动 + 蜂鸣器长响。 */
    pinMode(hal::pins::KEY_RIGHT, INPUT_PULLUP);
    pinMode(hal::pins::KEY_LEFT, INPUT_PULLUP);
    pinMode(hal::pins::KEY_PUSH, INPUT_PULLUP);
    hal::log::info("KEYS", "init, pull-up on 3 keys");
}

Key scan(uint32_t now_ms) {
    g_long_fired = false;

    if (digitalRead(hal::pins::KEY_RIGHT) == LOW) return Key::RIGHT;
    if (digitalRead(hal::pins::KEY_LEFT) == LOW) return Key::LEFT;

    if (digitalRead(hal::pins::KEY_PUSH) == LOW) {
        if (!g_push_down) {
            g_push_down = true;
            g_push_start_ms = now_ms;
            g_long_sent = false;
            return Key::PUSH;      // 按下沿立刻算一次短按
        }
        /* 长按到点只触发一次：反复触发会让"回到主菜单"连续执行，
         * 表现为长按一下弹回好几层。 */
        if (!g_long_sent && now_ms - g_push_start_ms >= hal::pins::LONG_PRESS_MS) {
            g_long_sent = true;
            g_long_fired = true;
        }
        return Key::PUSH;
    }

    g_push_down = false;
    g_long_sent = false;
    return Key::NONE;
}

bool long_pressed() { return g_long_fired; }

} // namespace keys
} // namespace drivers
