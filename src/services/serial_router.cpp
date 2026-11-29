#include "services/serial_router.h"

#include "hal/log.h"

namespace services {
namespace {

SerialConsumer g_owner = SerialConsumer::None;

/* 日志里用名字而不是枚举值，现场看串口不用回头翻头文件。 */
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
    /* 后来者抢占：BLE 桥接启动时直接接管，此时 UART 工具界面上会显示
     * "被占用"而不是静默收不到数据 —— 静默是原来最难查的那种 bug。 */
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
