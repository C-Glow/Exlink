#include "buzzer.h"
#include <Arduino.h>
#include "esp32-hal-ledc.h"
#include "pins.h"

namespace hal {
namespace buzzer {

static uint32_t beepUntil_ = 0; // 0 = 当前没有响

void init() {
    pinMode(pins::LED_PIN, OUTPUT);
    digitalWrite(pins::LED_PIN, LOW);
    ledcAttachChannel(pins::BUZZER_PIN, pins::BUZZER_FREQ, pins::BUZZER_RES, pins::BUZZER_CH);
    ledcWriteChannel(pins::BUZZER_CH, 0);
}

void beep(uint16_t ms) {
    // 非阻塞：只登记结束时刻，由 tick() 关闭。
    // 原实现直接 delay(ms)，按键时会卡住整个主循环，动画跟着顿一下。
    ledcWriteChannel(pins::BUZZER_CH, pins::BUZZER_DUTY);
    beepUntil_ = millis() + ms;
    if (beepUntil_ == 0) beepUntil_ = 1; // 避免 0 被当作“未在响”
}

void tick() {
    if (beepUntil_ && (int32_t)(millis() - beepUntil_) >= 0) {
        ledcWriteChannel(pins::BUZZER_CH, 0);
        beepUntil_ = 0;
    }
}

} // namespace buzzer
} // namespace hal
