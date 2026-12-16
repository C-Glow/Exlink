#pragma once
#include <cstddef>
#include <cstdint>

/**
 * @file ble_link.h
 * @brief BLE 链路驱动（NUS 风格的服务/特征值）。
 *
 * BLE 库头文件与回调实现全部封装在本模块的 .cpp 中，对外不暴露第三方类型，
 * 上层无需引入整套 BLE 栈。
 */
namespace drivers {
namespace ble_link {

/**
 * @brief 收到一帧数据的回调，在 BLE 协议栈任务（C3）上下文调用。
 *
 * 实现只允许入队，不得阻塞，也不得访问 UART 或 LVGL。
 */
using RxSink = void (*)(const uint8_t* data, size_t len);

/** @brief 初始化 BLE 链路；@return 成功返回 true。 */
bool init(const char* device_name);
/** @brief 设置接收回调。 */
void set_rx_sink(RxSink sink);

/** @brief 当前是否已连接中心设备。 */
bool connected();
/** @brief 开始广播。 */
void start_advertising();

/** @brief 发送数据（C1 调用）；未连接时返回 false。 */
bool send(const uint8_t* data, size_t len);

/**
 * @brief 轮询连接状态是否变化。
 * @param now_connected 有变化时写入最新连接状态。
 * @return 状态发生变化返回 true。
 *
 * 采用轮询而非从 C3 直接回调进 C1，避免跨任务修改状态。
 */
bool take_connection_event(bool* now_connected);

} // namespace ble_link
} // namespace drivers
