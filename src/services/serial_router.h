#pragma once

/**
 * @file serial_router.h
 * @brief 单一 UART 的消费权仲裁。
 *
 * UART 工具与 BLE 桥接共享串口，若各自直接读取会互相抢字节并覆盖波特率；
 * 同一时刻只允许一个持有者，抢占行为显式且有日志可查。
 */
namespace services {

enum class SerialConsumer { None, UartTool, BleBridge };

/** @brief 返回当前持有者。 */
SerialConsumer serial_router_get();

/** @brief 直接指定持有者（初始化或恢复默认时使用）。 */
void serial_router_set(SerialConsumer who);

/** @brief 后来者抢占；@return 是否拿到所有权，成功后原持有者不再收到数据。 */
bool serial_router_claim(SerialConsumer who);

/** @brief 仅当自己是持有者时才释放，避免误释放别人的所有权。 */
void serial_router_release(SerialConsumer who);

/** @brief 判断串口是否由 @p who 持有，用于每帧决定是否读取。 */
bool serial_router_owns(SerialConsumer who);

} // namespace services
