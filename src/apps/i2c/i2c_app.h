#pragma once

#include "app/app.h"

// I2C 扫描: 逐个地址探测并列出应答设备（原 i2c_init / i2cscan_task）
App& i2c_app();
