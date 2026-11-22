#pragma once
#include "app/app.h"
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>

/**
 * BLE 无线串口常驻服务。
 * 原 BluetoothSerial_task：BLE init 由 begin() 一次完成；
 * 波特率切换/串口转发/广告恢复在 tick() 中处理。
 * 无线串口 App 通过 setTextSink()/getTextBuffer() 接 UI 显示。
 */
class BleUartService : public BackgroundService,
                       public BLEServerCallbacks,
                       public BLECharacteristicCallbacks {
public:
    void begin() override;
    void tick() override;

    void setBaud(long baud);                 // 波特率切换（App 下拉框调用）
    long baud() const { return currentBaud_; }

    // UI 接收区：App 设置接收回调（收到的每行文本）
    using TextSink = void (*)(const char* text);
    void setTextSink(TextSink sink) { sink_ = sink; }

    bool connected() const { return deviceConnected_; }

private:
    // BLEServerCallbacks
    void onConnect(BLEServer* server) override;
    void onDisconnect(BLEServer* server) override;
    // BLECharacteristicCallbacks
    void onWrite(BLECharacteristic* characteristic) override;

    BLEServer* server_ = nullptr;
    BLECharacteristic* txChar_ = nullptr;
    BLECharacteristic* rxChar_ = nullptr;

    bool deviceConnected_ = false;
    bool oldDeviceConnected_ = false;
    long currentBaud_ = 115200;
    TextSink sink_ = nullptr;
};

BleUartService& ble_uart_service();
