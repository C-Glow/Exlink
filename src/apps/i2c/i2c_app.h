#pragma once

#include "app/app.h"

/** @brief 新建 I2C 扫描 App 实例；逐个地址探测并列出应答设备。 */
App* i2c_create();
