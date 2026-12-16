#include "services/serial_router.h"

#include "hal/log.h"

namespace services {
namespace {

SerialConsumer g_owner = SerialConsumer::None;

// 日志输出可读名称而非枚举值，便于现场直接定位。
const char* consumer_name(SerialConsumer who) {
    switch (who) {
    case SerialConsumer::UartTool:
        return "uart-tool";
    case SerialConsumer::BleBridge:
        return "ble-bridge";
    case SerialConsumer::None:
        break;
    }
    return "none";
}

} // namespace

SerialConsumer serial_router_get() { return g_owner; }

void serial_router_set(SerialConsumer who) {
    if (g_owner != who) {
        hal::log::info("UART", "owner %s -> %s", consumer_name(g_owner), consumer_name(who));
    }
    g_owner = who;
}

bool serial_router_claim(SerialConsumer who) {
    // 后来者抢占：BLE 桥接启动时直接接管，原持有者不再收到数据。
    if (g_owner != who) {
        if (g_owner == SerialConsumer::None) {
            hal::log::info("UART", "%s takes uart", consumer_name(who));
        } else {
            hal::log::info("UART", "%s preempts %s", consumer_name(who), consumer_name(g_owner));
        }
    }
    g_owner = who;
    return true;
}

void serial_router_release(SerialConsumer who) {
    if (g_owner == who) {
        g_owner = SerialConsumer::None;
        hal::log::info("UART", "owner %s released", consumer_name(who));
    }
}

bool serial_router_owns(SerialConsumer who) { return g_owner == who; }

} // namespace services
