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

/* NUS（Nordic UART Service）风格 UUID，与原固件一致 —— 换 UUID 会让手机端
 * 已有的串口 App 全部连不上。 */
constexpr const char* kServiceUuid = "6E400001-B5A3-F393-E0A9-E50E24DCCA9E";
constexpr const char* kRxUuid      = "6E400002-B5A3-F393-E0A9-E50E24DCCA9E";
constexpr const char* kTxUuid      = "6E400003-B5A3-F393-E0A9-E50E24DCCA9E";

/* BLE 回调必须由具体类型实现，而 BLE 类型不能出现在头文件里 —— 于是实现类
 * 藏在这个 TU 的匿名 namespace。用函数内静态对象而不是 new：只有一份，
 * 生命周期等于进程，没必要上堆（也省掉一次 200ms 量级的堆分配失败风险）。 */
struct Impl : public BLEServerCallbacks, public BLECharacteristicCallbacks {
    BLEServer*         server = nullptr;
    BLECharacteristic* tx = nullptr;
    BLECharacteristic* rx = nullptr;

    /* 由 C3 写、C1 读。volatile 只保证不被优化掉，不提供原子性 —— 这里读写
     * 的都是单个 bool，且只有一个写者，够用；不要照这个模式去搬复合数据。 */
    volatile bool connected_flag = false;
    RxSink        sink = nullptr;

    void onConnect(BLEServer*) override { connected_flag = true; }

    void onDisconnect(BLEServer*) override { connected_flag = false; }

    /* C3 上下文：只允许把数据交给 sink，别的一概不做。 */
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
    /* ESP32 BLE 的 notify() 返回 void（仿真替身返回 bool），不取返回值，
     * 两边写法才一致 —— 光靠"发出去了"也没法保证对端收到。 */
    d.tx->notify();
    return true;
}

/* 变化检测放在 C1 侧比较快照：C3 只写 connected_flag 一个 bool，
 * 这里记住上次看到的值，天然不会漏也不会重放。 */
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
