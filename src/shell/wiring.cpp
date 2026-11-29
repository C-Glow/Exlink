#include "shell/wiring.h"

#include "app/app_manager.h"
#include "hal/log.h"
#include "services/ble_uart.h"
#include "services/ina.h"

namespace shell {
namespace wiring {

void init_services() {
    hal::log::debug("SVC", "register ina + ble_uart");
    AppManager::instance().registerService(&services::ina());
    AppManager::instance().registerService(&services::ble_uart());
    services::ina().begin();       // I2C 初始化 + 首次探测
    services::ble_uart().begin();  // BLE 常驻广播
}

} // namespace wiring
} // namespace shell
