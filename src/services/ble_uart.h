#pragma once
#include <cstddef>
#include <cstdint>

#include "app/app.h"
#include "domain/spsc_ring.h"

/**
 * BLE 无线串口服务（NUS 风格）。
 *
 * 头文件零 BLE 类型 —— 原来它直接 include BLEDevice/BLEServer/BLECharacteristic
 * 并继承 BLE 回调基类，于是任何 include 它的 TU 都被迫编译整套 BLE 栈。
 * 现在 BLE 细节全在 drivers/ble_link.cpp 里，这里只做数据流。
 *
 * 数据流（两条路都必须非阻塞）：
 *   C3（BLE 收到手机数据）→ SpscRing → C1 tick 取出 → hal::serial::write
 *   C1 tick → hal::serial::read_line → drivers::ble_link::send
 */
namespace services {

class BleUart : public BackgroundService {
public:
    void begin() override;
    void tick(uint32_t now_ms) override;

    void set_baud(uint32_t baud);
    uint32_t baud() const { return baud_; }

    /** 每收到一行（从手机或从串口）回调一次，用于界面显示。 */
    using TextSink = void (*)(const char* text);
    void set_text_sink(TextSink sink) { sink_ = sink; }

    bool connected() const { return connected_; }

private:
    /** 由 ble_link 在 C3 上下文调用 —— 这里只允许入队。 */
    static void on_rx(const uint8_t* data, size_t len);
    void pump_rx_to_serial();
    void pump_serial_to_ble();

    bool connected_ = false;
    bool was_connected_ = false;
    uint32_t baud_ = 115200;
    TextSink sink_ = nullptr;
    uint32_t reconnect_at_ms_ = 0;   // 断连后延迟重广播，取代 delay(500)
};

BleUart& ble_uart();

} // namespace services
