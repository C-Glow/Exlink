#pragma once
#include <cstddef>
#include <cstdint>

/**
 * BLE 链路（NUS 风格的服务/特征值）。
 *
 * 这是全仓库唯一 include BLEDevice/BLEServer/BLECharacteristic/BLE2902 的地方。
 * 原来 ble_uart_service.h 直接 include 这三个头、还继承 BLEServerCallbacks，
 * 于是任何 include 它的文件（UART App、main.cpp）都被迫编译整套 BLE 栈；
 * 仿真器也得跟着造一套 BLE 替身。PIMPL 之后头文件零第三方类型。
 */
namespace drivers {
namespace ble_link {

/**
 * 收到一帧数据的回调。
 * **在 BLE 协议栈任务（C3）上下文里调用** —— 实现只允许入队，不得阻塞、
 * 不得碰 UART/LVGL。
 */
using RxSink = void (*)(const uint8_t* data, size_t len);

bool init(const char* device_name);
void set_rx_sink(RxSink sink);

bool connected();
void start_advertising();

/** 发送（C1 调用）。未连接时返回 false。 */
bool send(const uint8_t* data, size_t len);

/**
 * 轮询连接状态是否变化：有变化则写入 *now_connected 并返回 true。
 * 做成轮询而不是从 C3 直接回调进 C1 逻辑 —— 跨任务调 UI/服务状态会撞车。
 */
bool take_connection_event(bool* now_connected);

} // namespace ble_link
} // namespace drivers
