#pragma once

#include "app/app.h"

// PWM 输出 App（原 pwm_init / pwm_task / pwm_flag）。
// 只在本 TU 内构造；外部一律通过这个工厂取同一实例。
App& pwm_app();
