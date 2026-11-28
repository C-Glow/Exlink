#include "services/serial_router.h"

namespace services {
namespace {

SerialConsumer g_owner = SerialConsumer::None;

} // namespace

SerialConsumer serial_router_get() { return g_owner; }

void serial_router_set(SerialConsumer who) { g_owner = who; }

bool serial_router_claim(SerialConsumer who) {
    /* 后来者抢占：BLE 桥接启动时直接接管，此时 UART 工具界面上会显示
     * "被占用"而不是静默收不到数据 —— 静默是原来最难查的那种 bug。 */
    g_owner = who;
    return true;
}

void serial_router_release(SerialConsumer who) {
    if (g_owner == who) g_owner = SerialConsumer::None;
}

bool serial_router_owns(SerialConsumer who) { return g_owner == who; }

} // namespace services
