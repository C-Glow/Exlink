#pragma once
#include <cstddef>
#include <cstdint>

#include "app/app.h"
#include "domain/spsc_ring.h"

/**
 * @file ble_uart.h
 * @brief BLE 无线串口服务（NUS 风格）。
 *
 * 头文件不暴露任何 BLE 类型，BLE 细节封装在 drivers/ble_link，
 * 避免包含本头文件的编译单元都引入整套 BLE 栈。
 *
 * 数据流（均为非阻塞）：
 * - C3 收到手机数据 → SpscRing → C1 tick 取出 → hal::serial::write
 * - C1 tick → hal::serial::read_line → drivers::ble_link::send
 */
namespace services {

class BleUart : public BackgroundService {
public:
    void begin() override;
    void tick(uint32_t now_ms) override;

    /** @brief 设置串口波特率，变化时重新初始化 UART。 */
    void set_baud(uint32_t baud);
    /** @brief 当前波特率。 */
    uint32_t baud() const { return baud_; }

    /** @brief 每收到一行（从手机或从串口）回调一次，用于界面显示。 */
    using TextSink = void (*)(const char* text);
    /** @brief 设置行接收回调；传 nullptr 取消。 */
    void set_text_sink(TextSink sink) { sink_ = sink; }

    /** @brief 当前是否已连接 BLE 中心设备。 */
    bool connected() const { return connected_; }

private:
    /** @brief 由 ble_link 在 C3 上下文调用，只允许入队。 */
    static void on_rx(const uint8_t* data, size_t len);
    void pump_rx_to_serial();
    void pump_serial_to_ble();

    bool connected_ = false;
    bool was_connected_ = false;
    uint32_t baud_ = 115200;
    TextSink sink_ = nullptr;
    uint32_t reconnect_at_ms_ = 0;   ///< 断连后延迟重广播的时刻
};

/** @brief 返回 BLE 串口服务单例。 */
BleUart& ble_uart();

} // namespace services
