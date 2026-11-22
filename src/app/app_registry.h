#pragma once
// App 注册表：新增 App = 加一对文件 → 这里 include + 声明 → apps[] 加一行。

#include "app.h"
#include "apps/home_app.h"
#include "apps/pinmap_app.h"
#include "apps/power_app.h"
#include "apps/tool_apps.h"

namespace app_registry {

App* apps[] = {
    &home_app(),
    &pinmap_app(),
    &power_app(),
    &pwm_app(),
    &i2c_app(),
    &uart_app(),
    &dso_app(),
    &freq_app(),
    &wireless_app(),
};

} // namespace app_registry
