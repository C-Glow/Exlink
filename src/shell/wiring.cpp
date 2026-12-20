#include "shell/wiring.h"

#include "app/app_manager.h"
#include "hal/log.h"
#include "services/ble_uart.h"
#include "services/ina.h"
#include "services/ota.h"
#include "services/settings.h"

namespace shell {
namespace wiring {

void init_services() {
    hal::log::debug("SVC", "register ina + ble_uart + ota");
    // 设置不占后台轮询，只需在任何 App 进入前完成载入并应用到蜂鸣器。
    services::settings().begin();
    AppManager::instance().registerService(&services::ina());
    AppManager::instance().registerService(&services::ble_uart());
    AppManager::instance().registerService(&services::ota());
    services::ina().begin();
    services::ble_uart().begin();
    services::ota().begin();
}

} // namespace wiring
} // namespace shell
