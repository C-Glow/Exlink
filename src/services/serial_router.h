#pragma once

/**
 * 单一 UART 的消费权仲裁。
 *
 * 现状两个消费者（UART 工具 App、BLE 桥接）各自调 Serial.available()，
 * 谁先跑谁把字节吃掉，另一个静默收不到数据；波特率也能被互相改掉。
 * 收成"当前只有一个 owner"之后，抢占是显式的，被抢的一方能在界面上看到原因。
 */
namespace services {

enum class SerialConsumer { None, UartTool, BleBridge };

SerialConsumer serial_router_get();
void serial_router_set(SerialConsumer who);

/** 后来者抢占：返回是否真的拿到。抢占成功时原持有者不再收到数据。 */
bool serial_router_claim(SerialConsumer who);

/** 只在自己持有时才释放，避免误释放别人抢到的所有权。 */
void serial_router_release(SerialConsumer who);

/** 当前是否由 who 持有（App 每帧判断要不要读串口）。 */
bool serial_router_owns(SerialConsumer who);

} // namespace services
