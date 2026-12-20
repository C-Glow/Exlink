#pragma once

#include "app/app.h"

/** @brief 新建 UART 助手 App 实例；串口回显到 textarea，波特率每次进入回默认。 */
App* uart_create();
