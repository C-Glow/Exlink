#include "buzzer.h"
#include <Arduino.h>
#include "esp32-hal-ledc.h"
#include "pins.h"

namespace hal {
namespace buzzer {

void init() {
    pinMode(pins::LED_PIN, OUTPUT);
    digitalWrite(pins::LED_PIN, LOW);
    ledcAttachChannel(pins::BUZZER_PIN, pins::BUZZER_FREQ, pins::BUZZER_RES, pins::BUZZER_CH);
    ledcWriteChannel(pins::BUZZER_CH, 0);
}

void beep(uint16_t ms) {
    ledcWriteChannel(pins::BUZZER_CH, pins::BUZZER_DUTY);
    delay(ms);
    ledcWriteChannel(pins::BUZZER_CH, 0);
}

} // namespace buzzer
} // namespace hal
