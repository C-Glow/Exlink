#include "services/ble_uart.h"

#include <Arduino.h>

#include "drivers/ble_link.h"
#include "hal/log.h"
#include "hal/serial.h"
#include "services/serial_router.h"

namespace services {
namespace {

// 放在静态区而非堆：缓冲由 C3 写入，堆分配需要加锁；256 字节足够一帧 BLE 写入。
constexpr uint32_t kRingCap = 256;
uint8_t g_ring_buf[kRingCap];
domain::SpscRing g_ring(g_ring_buf, kRingCap);

char g_line[96];

// C3 回调里不能打日志（UART 写可能阻塞协议栈），只累计丢弃字节数，由 tick() 限频上报。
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

// C3 上下文：只入队。直接 Serial.write 可能阻塞并拖垮 BLE 协议栈。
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
    // C3 只更新 bool，这里轮询取走并处理，避免跨核回调同时修改状态。
    bool now_connected = false;
    if (drivers::ble_link::take_connection_event(&now_connected)) {
        connected_ = now_connected;
        if (connected_) {
            hal::log::info("BLE", "central connected");
        } else {
            reconnect_at_ms_ = now_ms + 500;
            hal::log::info("BLE", "central disconnected");
        }
    }

    // 延迟重广播：立即重开会撞上手机侧仍在拆除连接。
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
    // 串口已被 UART 工具抢占时不得再读走数据，否则工具界面会丢失数据行。
    if (connected_ && serial_router_owns(SerialConsumer::BleBridge)) pump_serial_to_ble();
}

void BleUart::pump_rx_to_serial() {
    uint8_t buf[32];
    uint32_t n;
    while ((n = g_ring.pop(buf, sizeof(buf))) > 0) {
        hal::serial::write(buf, n);
    }
}

void BleUart::pump_serial_to_ble() {
    // 每帧最多取一行，避免数据流式涌入时吃光整帧预算。
    size_t n = hal::serial::read_line(g_line, sizeof(g_line));
    if (n == 0) return;
    drivers::ble_link::send((const uint8_t*)g_line, n);
    drivers::ble_link::send((const uint8_t*)"\n", 1);
    if (sink_) sink_(g_line);
}

} // namespace services
