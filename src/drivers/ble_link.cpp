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
constexpr const char* kOtaControlUuid = "7e11a000-6b3c-4f5e-9a7d-2c4b6d8e0f01";
constexpr const char* kOtaDataUuid    = "7e11a000-6b3c-4f5e-9a7d-2c4b6d8e0f02";
constexpr const char* kOtaStatusUuid  = "7e11a000-6b3c-4f5e-9a7d-2c4b6d8e0f03";

// BLE 回调与第三方类型不进入头文件，实现类放在匿名命名空间；
// 单例使用静态存储，生命周期等于进程，也避免堆分配失败。
struct Impl : public BLEServerCallbacks, public BLECharacteristicCallbacks {
    BLEServer*         server = nullptr;
    BLECharacteristic* tx = nullptr;
    BLECharacteristic* rx = nullptr;
    BLECharacteristic* otaControl = nullptr;
    BLECharacteristic* otaData = nullptr;
    BLECharacteristic* otaStatus = nullptr;

    // C3 写、C1 读的单个 bool：volatile 不提供原子性，不可用于复合数据。
    volatile bool connected_flag = false;
    volatile uint32_t connection_gen = 0;
    RxSink        sink = nullptr;
    OtaRxSink     otaSink = nullptr;

    // onConnect/onDisconnect 都在 BLE 任务上下文；代际计数只由该上下文写。
    void onConnect(BLEServer*) override {
        connected_flag = true;
        connection_gen = connection_gen + 1;
    }

    void onDisconnect(BLEServer*) override {
        connected_flag = false;
        connection_gen = connection_gen + 1;
    }

    // C3 上下文：只转交给 sink，不阻塞。
    void onWrite(BLECharacteristic* c) override {
        if (!c) return;
        const uint8_t* data = c->getData();
        const size_t len = c->getLength();
        if (!data || len == 0) return;
        if (c == otaControl) {
            if (otaSink) otaSink(kOtaKindControl, data, len);
            return;
        }
        if (c == otaData) {
            if (otaSink) otaSink(kOtaKindData, data, len);
            return;
        }
        if (c == rx && sink) sink(data, len);
    }
};

Impl& impl() {
    static Impl s;
    return s;
}

} // namespace

bool init(const char* device_name) {
    BLEDevice::init(device_name ? device_name : "Exlink");
    // 先抬高 ATT MTU，网页端才能用一次写携带更大分片（仍受实际协商结果限制）。
    BLEDevice::setMTU(517);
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

    BLEService* otaSvc = d.server->createService(kOtaServiceUuid);
    if (!otaSvc) {
        hal::log::error("BLE", "create ota service failed");
        return false;
    }
    d.otaControl = otaSvc->createCharacteristic(
        kOtaControlUuid, BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
    d.otaData = otaSvc->createCharacteristic(
        kOtaDataUuid, BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
    d.otaStatus = otaSvc->createCharacteristic(
        kOtaStatusUuid, BLECharacteristic::PROPERTY_NOTIFY);
    d.otaStatus->addDescriptor(new BLE2902());
    d.otaControl->setCallbacks(&d);
    d.otaData->setCallbacks(&d);
    otaSvc->start();

    d.server->getAdvertising()->addServiceUUID(kOtaServiceUuid);
    d.server->getAdvertising()->start();
    hal::log::info("BLE", "nus up as \"%s\", advertising", device_name ? device_name : "Exlink");
    return true;
}

void set_rx_sink(RxSink sink) { impl().sink = sink; }
void set_ota_rx_sink(OtaRxSink sink) { impl().otaSink = sink; }

uint32_t connection_generation() { return impl().connection_gen; }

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

bool ota_notify(const uint8_t* data, size_t len) {
    Impl& d = impl();
    if (!d.otaStatus || !data || len == 0) return false;
    if (!d.connected_flag) return false;
    d.otaStatus->setValue((uint8_t*)data, len);
    // 同 send()：忽略 ESP32 void 与仿真 bool 的返回差异。
    d.otaStatus->notify();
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
