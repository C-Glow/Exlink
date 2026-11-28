#pragma once

#include "app/app.h"

// BLE 无线串口: 只做配置 UI，服务本体常驻在 ble_uart_service
App& wireless_app();
