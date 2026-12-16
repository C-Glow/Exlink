#include "buzzer.h"
#include <Arduino.h>
#include "esp32-hal-ledc.h"
#include "pins.h"

namespace hal {
namespace buzzer {

static uint32_t beepUntil_ = 0;   ///< 结束时刻；0 表示当前未鸣响

void init() {
    pinMode(pins::LED_PIN, OUTPUT);
    digitalWrite(pins::LED_PIN, LOW);
    ledcAttachChannel(pins::BUZZER_PIN, pins::BUZZER_FREQ, pins::BUZZER_RES, pins::BUZZER_CH);
    ledcWriteChannel(pins::BUZZER_CH, 0);
}

void beep(uint16_t ms) {
    // 只登记结束时刻，避免 delay 阻塞主循环。
    ledcWriteChannel(pins::BUZZER_CH, pins::BUZZER_DUTY);
    beepUntil_ = millis() + ms;
    if (beepUntil_ == 0) beepUntil_ = 1;   // 0 代表未鸣响，不能作为结束时刻
}

void tick() {
    if (beepUntil_ && (int32_t)(millis() - beepUntil_) >= 0) {
        ledcWriteChannel(pins::BUZZER_CH, 0);
        beepUntil_ = 0;
    }
}

} // namespace buzzer
} // namespace hal
