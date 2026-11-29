#include "services/ble_uart.h"

#include <Arduino.h>

#include "drivers/ble_link.h"
#include "hal/log.h"
#include "hal/serial.h"

namespace services {
namespace {

/* 256 字节够一帧 BLE 写入（默认 MTU 下 20 字节/包，攒一小批也不会溢出）。
 * 放静态区而不是堆：这块在 C3 里被写，堆分配本身要加锁，反而不合适。 */
constexpr uint32_t kRingCap = 256;
uint8_t g_ring_buf[kRingCap];
domain::SpscRing g_ring(g_ring_buf, kRingCap);

char g_line[96];

/* C3 回调里不能打日志（UART 写可能阻塞协议栈），只累计丢弃的字节数，
 * 由 tick() 限频上报。单写者、单读者，偶发丢增量只会让统计偏少。 */
volatile uint32_t g_dropped = 0;

} // namespace

BleUart& ble_uart() {
    static BleUart svc;
    return svc;
}

void BleUart::begin() {
    hal::serial::begin(baud_);
    const bool ble_ok = drivers::ble_link::init("Exlink");
    if (!ble_ok) hal::log::error("BLE", "ble_link init failed, bridge disabled");
    drivers::ble_link::set_rx_sink(&BleUart::on_rx);
    if (ble_ok) hal::log::info("UART", "BLE UART service started, baud=%lu", static_cast<unsigned long>(baud_));
}

/* C3 上下文：只入队。绝不在这里 Serial.write —— 串口写一次可能要等 FIFO，
 * 把 BLE 协议栈拖住会连带丢包甚至断连。 */
void BleUart::on_rx(const uint8_t* data, size_t len) {
    if (!g_ring.push(data, (uint32_t)len)) {
        g_dropped += (uint32_t)len;
    }
}

void BleUart::set_baud(uint32_t baud) {
    if (baud == baud_) return;
    hal::serial::begin(baud);
    baud_ = baud;
    hal::log::info("UART", "baud=%lu", static_cast<unsigned long>(baud_));
}

void BleUart::tick(uint32_t now_ms) {
    /* 连接状态变化：C3 只翻一个 bool，这里轮询取走并做后续动作。
     * 从 C3 直接回调进来改状态会和 C1 撞车，轮询是最省事的正确做法。 */
    bool now_connected = false;
    if (drivers::ble_link::take_connection_event(&now_connected)) {
        connected_ = now_connected;
        if (connected_) {
            hal::log::info("BLE", "central connected");
        } else {
            reconnect_at_ms_ = now_ms + 500;   // 原来这里是 delay(500)
            hal::log::info("BLE", "central disconnected");
        }
    }

    /* 断连后延迟重广播：立刻重开会撞上手机侧还在拆连接。 */
    if (!connected_ && reconnect_at_ms_ != 0 && now_ms >= reconnect_at_ms_) {
        reconnect_at_ms_ = 0;
        drivers::ble_link::start_advertising();
        hal::log::debug("BLE", "re-advertising");
    }

    if (g_dropped != 0) {
        const uint32_t dropped = g_dropped;
        g_dropped = 0;
        hal::log::warn("BLE", "rx ring full, dropped %lu bytes", static_cast<unsigned long>(dropped));
    }

    pump_rx_to_serial();
    if (connected_) pump_serial_to_ble();
}

void BleUart::pump_rx_to_serial() {
    uint8_t buf[32];
    uint32_t n;
    while ((n = g_ring.pop(buf, sizeof(buf))) > 0) {
        hal::serial::write(buf, n);
    }
}

void BleUart::pump_serial_to_ble() {
    /* 每帧最多取一行：读空 available() 会在数据流式涌入时把整帧预算吃光，
     * 界面就卡住了。剩下的一行下一帧再取。 */
    size_t n = hal::serial::read_line(g_line, sizeof(g_line));
    if (n == 0) return;
    drivers::ble_link::send((const uint8_t*)g_line, n);
    drivers::ble_link::send((const uint8_t*)"\n", 1);
    if (sink_) sink_(g_line);
}

} // namespace services
