#include "drivers/ble_link.h"

#include <Arduino.h>
#include <BLE2902.h>
#include <BLECharacteristic.h>
#include <BLEDevice.h>
#include <BLEServer.h>

#include "hal/log.h"

namespace drivers {
namespace ble_link {
namespace {

// NUS（Nordic UART Service）UUID，须与手机端已有串口 App 保持一致。
constexpr const char* kServiceUuid = "6E400001-B5A3-F393-E0A9-E50E24DCCA9E";
constexpr const char* kRxUuid      = "6E400002-B5A3-F393-E0A9-E50E24DCCA9E";
constexpr const char* kTxUuid      = "6E400003-B5A3-F393-E0A9-E50E24DCCA9E";

// BLE 回调与第三方类型不进入头文件，实现类放在匿名命名空间；
// 单例使用静态存储，生命周期等于进程，也避免堆分配失败。
struct Impl : public BLEServerCallbacks, public BLECharacteristicCallbacks {
    BLEServer*         server = nullptr;
    BLECharacteristic* tx = nullptr;
    BLECharacteristic* rx = nullptr;

    // C3 写、C1 读的单个 bool：volatile 不提供原子性，不可用于复合数据。
    volatile bool connected_flag = false;
    RxSink        sink = nullptr;

    void onConnect(BLEServer*) override { connected_flag = true; }

    void onDisconnect(BLEServer*) override { connected_flag = false; }

    // C3 上下文：只转交给 sink，不阻塞。
    void onWrite(BLECharacteristic* c) override {
        if (!c || !sink) return;
        String v = c->getValue();
        if (v.length() == 0) return;
        sink((const uint8_t*)v.c_str(), (size_t)v.length());
    }
};

Impl& impl() {
    static Impl s;
    return s;
}

} // namespace

bool init(const char* device_name) {
    BLEDevice::init(device_name ? device_name : "Exlink");
    Impl& d = impl();
    d.server = BLEDevice::createServer();
    if (!d.server) {
        hal::log::error("BLE", "createServer failed");
        return false;
    }
    d.server->setCallbacks(&d);

    BLEService* svc = d.server->createService(kServiceUuid);
    if (!svc) {
        hal::log::error("BLE", "createService failed");
        return false;
    }

    d.tx = svc->createCharacteristic(kTxUuid, BLECharacteristic::PROPERTY_NOTIFY);
    d.tx->addDescriptor(new BLE2902());
    d.rx = svc->createCharacteristic(kRxUuid, BLECharacteristic::PROPERTY_WRITE);
    d.rx->setCallbacks(&d);

    svc->start();
    d.server->getAdvertising()->start();
    hal::log::info("BLE", "nus up as \"%s\", advertising", device_name ? device_name : "Exlink");
    return true;
}

void set_rx_sink(RxSink sink) { impl().sink = sink; }

bool connected() { return impl().connected_flag; }

void start_advertising() {
    Impl& d = impl();
    if (d.server) d.server->getAdvertising()->start();
}

bool send(const uint8_t* data, size_t len) {
    Impl& d = impl();
    if (!d.tx || !data || len == 0) return false;
    if (!d.connected_flag) return false;
    d.tx->setValue((uint8_t*)data, len);
    // 忽略 notify() 返回值：ESP32 API 返回 void，仿真替身返回 bool，统一不检查。
    d.tx->notify();
    return true;
}

// 在 C1 侧比较快照：C3 只写 connected_flag，避免跨任务回调修改状态。
bool take_connection_event(bool* now_connected) {
    static bool last = false;
    bool cur = impl().connected_flag;
    if (cur == last) return false;
    last = cur;
    if (now_connected) *now_connected = cur;
    return true;
}

} // namespace ble_link
} // namespace drivers
