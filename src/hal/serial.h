#pragma once
#include <cstddef>
#include <cstdint>

/**
 * @file serial.h
 * @brief 硬件串口 UART0 的唯一持有者。
 *
 * 多个消费者通过 services::serial_router 仲裁后再访问本接口，
 * 避免各自操作 Serial 导致字节被抢读或波特率被覆盖。
 * 行读取使用定长缓冲，避免 String 在频繁收发时产生堆碎片。
 */
namespace hal {
namespace serial {

/** @brief 以 @p baud 波特率启动串口。 */
void begin(uint32_t baud);
/** @brief 关闭串口。 */
void end();

/**
 * @brief 非阻塞读取一行（到 '\n' 或行缓冲满）。
 * @param out 输出缓冲区。
 * @param cap 输出缓冲区容量（字节）。
 * @return 实际字节数；0 表示暂无完整行。
 *
 * 行缓冲在内部跨帧保留，半行不会丢失。
 */
size_t read_line(char* out, size_t cap);

/** @brief 非阻塞写入；@return 实际写入字节数。 */
size_t write(const uint8_t* data, size_t len);

/** @brief 返回串口接收缓冲中可读的字节数。 */
int available();

} // namespace serial
} // namespace hal
