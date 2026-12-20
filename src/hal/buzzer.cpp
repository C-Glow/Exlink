#include "buzzer.h"
#include <Arduino.h>
#include "domain/settings_model.h"
#include "esp32-hal-ledc.h"
#include "pins.h"

namespace hal {
namespace buzzer {

static uint32_t beepUntil_ = 0;   ///< 结束时刻；0 表示当前未鸣响
static bool enabled_ = true;       ///< 提示音总开关，init 后由设置服务覆盖
static uint8_t duty_ = domain::beep_duty(domain::BeepVolume::Low);   ///< 当前音量占空比

void init() {
    enabled_ = true;
    duty_ = domain::beep_duty(domain::BeepVolume::Low);
    beepUntil_ = 0;
    pinMode(pins::LED_PIN, OUTPUT);
    digitalWrite(pins::LED_PIN, LOW);
    ledcAttachChannel(pins::BUZZER_PIN, pins::BUZZER_FREQ, pins::BUZZER_RES, pins::BUZZER_CH);
    ledcWriteChannel(pins::BUZZER_CH, 0);
}

void set_enabled(bool on) {
    enabled_ = on;
    if (!on) {
        ledcWriteChannel(pins::BUZZER_CH, 0);
        beepUntil_ = 0;
    }
}

bool enabled() { return enabled_; }

void set_duty(uint8_t duty) {
    duty_ = duty;
    // 正在鸣响时被调成静音，也要立刻关掉，不能等 tick 到点。
    if (duty_ == 0 && beepUntil_) {
        ledcWriteChannel(pins::BUZZER_CH, 0);
        beepUntil_ = 0;
    }
}

uint8_t duty() { return duty_; }

void beep(uint16_t ms) {
    if (!enabled_ || duty_ == 0) return;
    // 只登记结束时刻，避免 delay 阻塞主循环。
    ledcWriteChannel(pins::BUZZER_CH, duty_);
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
