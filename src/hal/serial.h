#pragma once
#include <cstddef>
#include <cstdint>

/**
 * 硬件串口（UART0）的唯一 owner。
 *
 * 为什么要有这一层：现状三处各自碰 Serial —— ble_uart_service 的 setBaud 里
 * Serial.end()/begin()、它 tick() 里的 readStringUntil、UART 工具 App 里
 * 也是 readStringUntil。两个消费者抢同一个口，谁先 available() 谁把字节吃掉，
 * 另一个永远收不到；波特率也能被互相改掉。收成一个 owner 之后，
 * 谁来消费由 services::serial_router 仲裁（见 7.3）。
 *
 * 顺带去掉 String：readStringUntil 每行都堆分配一次，高频收数据时碎片化明显。
 */
namespace hal {
namespace serial {

void begin(uint32_t baud);
void end();

/**
 * 非阻塞读一行（到 '\n' 或缓冲满）。返回实际字节数；0 = 暂无完整行。
 * 行缓冲在内部跨帧保留，半行不会丢。
 */
size_t read_line(char* out, size_t cap);

/** 非阻塞写。返回实际写入字节数。 */
size_t write(const uint8_t* data, size_t len);

int available();

} // namespace serial
} // namespace hal
