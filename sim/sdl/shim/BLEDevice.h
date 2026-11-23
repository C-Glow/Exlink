#pragma once
/**
 * Exlink PC 仿真 —— BLE 替身（BLEDevice / BLEServer / BLEService / BLECharacteristic）
 *
 * bluetooth 在 PC 上不存在，但 BLE 无线串口 App 与服务逻辑本身是纯状态机，
 * 因此这里按 Arduino-ESP32 的 BLE API 形状给一个最小实现：
 *   - 服务/特征值注册正常走一遍（UUID 打日志）
 *   - 连接状态由 sim::ble_connected() 决定，按 F2 可切换
 *   - 特征值写入的回调链路保留，方便把「手机发来的数据」注入进来
 */
#include <Arduino.h>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "sim_hw.h"

class BLECharacteristic;
class BLEServer;
class BLEService;
class BLEAdvertising;

/* ---------------------------- 回调基类 ---------------------------- */

class BLEServerCallbacks {
public:
    virtual ~BLEServerCallbacks() = default;
    virtual void onConnect(BLEServer*) {}
    virtual void onDisconnect(BLEServer*) {}
};

class BLECharacteristicCallbacks {
public:
    virtual ~BLECharacteristicCallbacks() = default;
    virtual void onWrite(BLECharacteristic*) {}
    virtual void onRead(BLECharacteristic*) {}
    virtual void onNotify(BLECharacteristic*) {}
    virtual void onStatus(BLECharacteristic*, int, int) {}
};

class BLEDescriptor {
public:
    BLEDescriptor(const char* uuid) : uuid_(uuid ? uuid : "") {}
    virtual ~BLEDescriptor() = default;
    const char* uuid() const { return uuid_.c_str(); }
protected:
    std::string uuid_;
};

/* 2902 = CCCD（客户端特征配置），真机上用于开关通知 */
class BLE2902 : public BLEDescriptor {
public:
    BLE2902() : BLEDescriptor("00002902-0000-1000-8000-00805f9b34fb") {}
};

/* ---------------------------- 特征值 ---------------------------- */

class BLECharacteristic {
public:
    static constexpr uint32_t PROPERTY_READ  = 0x02;
    static constexpr uint32_t PROPERTY_WRITE = 0x08;
    static constexpr uint32_t PROPERTY_NOTIFY = 0x10;
    static constexpr uint32_t PROPERTY_WRITE_NR = 0x04;
    static constexpr uint32_t PROPERTY_INDICATE = 0x20;
    static constexpr uint32_t PROPERTY_BROADCAST = 0x01;

    BLECharacteristic(const char* uuid, uint32_t props) : uuid_(uuid ? uuid : ""), props_(props) {}
    ~BLECharacteristic() = default;

    const char* getUUID() const { return uuid_.c_str(); }
    uint32_t    properties() const { return props_; }

    void setCallbacks(BLECharacteristicCallbacks* cb) { cb_ = cb; }

    void addDescriptor(BLEDescriptor* d) {
        if (d) descriptors_.push_back(d);
    }

    void setValue(const uint8_t* data, size_t len) { value_.assign((const char*)data, len); }
    void setValue(const std::string& s) { value_ = s; }
    void setValue(uint8_t v) { value_.assign(1, (char)v); }
    String getValue() const { return String(value_); }
    size_t getLength() const { return value_.size(); }

    bool notify() { return props_ & PROPERTY_NOTIFY; }
    bool indicate() { return props_ & PROPERTY_INDICATE; }

    /* 仿真注入：模拟手机写入 */
    void simWrite(const std::string& data) {
        value_ = data;
        if (cb_) cb_->onWrite(this);
    }

private:
    std::string uuid_;
    uint32_t    props_;
    std::string value_;
    BLECharacteristicCallbacks* cb_ = nullptr;
    std::vector<BLEDescriptor*> descriptors_;
};

/* ---------------------------- 服务 ---------------------------- */

class BLEService {
public:
    explicit BLEService(const char* uuid) : uuid_(uuid ? uuid : "") {}
    ~BLEService() = default;

    BLECharacteristic* createCharacteristic(const char* uuid, uint32_t props) {
        chars_.emplace_back(new BLECharacteristic(uuid, props));
        return chars_.back().get();
    }
    BLECharacteristic* getCharacteristic(const char* uuid) {
        for (auto& c : chars_)
            if (c->getUUID() == std::string(uuid ? uuid : "")) return c.get();
        return nullptr;
    }
    void start() { sim::log_line("[ble] service %s started", uuid_.c_str()); }
    const char* getUUID() const { return uuid_.c_str(); }

private:
    std::string                                  uuid_;
    std::vector<std::unique_ptr<BLECharacteristic>> chars_;
};

/* ---------------------------- 广播 ---------------------------- */

class BLEAdvertising {
public:
    void start() { sim::log_line("[ble] advertising start"); }
    void stop() {}
    void setScanResponse(bool) {}
    void addServiceUUID(const char*) {}
};

/* ---------------------------- 服务器 ---------------------------- */

class BLEServer {
public:
    BLEServer() : advertising_(new BLEAdvertising()) {}
    ~BLEServer() = default;

    void setCallbacks(BLEServerCallbacks* cb) { cb_ = cb; }

    BLEService* createService(const char* uuid) {
        services_.emplace_back(new BLEService(uuid));
        return services_.back().get();
    }

    BLEAdvertising* getAdvertising() { return advertising_.get(); }
    void            startAdvertising() { advertising_->start(); }
    void            setConnected(bool on) {
        if (on == connected_) return;
        connected_ = on;
    }
    bool isConnected() const { return connected_; }

private:
    BLEServerCallbacks* cb_ = nullptr;
    bool                connected_ = false;
    std::unique_ptr<BLEAdvertising> advertising_;
    std::vector<std::unique_ptr<BLEService>> services_;
};

/* ---------------------------- 设备 ---------------------------- */

class BLEDevice {
public:
    static void init(const char* name) { sim::log_line("[ble] init \"%s\"", name ? name : ""); }
    static void deinit() {}
    static BLEServer* createServer() {
        static BLEServer s;
        return &s;
    }
    static void startAdvertising() {}
};
