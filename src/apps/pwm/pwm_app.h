#pragma once

#include "app/app.h"

/** @brief 新建 PWM 输出 App 实例；每次进入都是全新的运行状态。 */
App* pwm_create();
