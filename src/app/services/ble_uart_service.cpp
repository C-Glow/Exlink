#include "ble_uart_service.h"
#include "hal/pins.h"

// UUID（原 main.cpp 宏）
#define SERVICE_UUID         "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define CHARACTERISTIC_UUID_RX "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
#define CHARACTERISTIC_UUID_TX "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"

BleUartService& ble_uart_service() {
    static BleUartService svc;
    return svc;
}

void BleUartService::onConnect(BLEServer*) {
    deviceConnected_ = true;
}

void BleUartService::onDisconnect(BLEServer*) {
    deviceConnected_ = false;
}

void BleUartService::onWrite(BLECharacteristic* characteristic) {
    String rxValue = characteristic->getValue();
    for (int i = 0; i < (int)rxValue.length(); i++) {
        Serial.write(rxValue[i]); // BLE 收到 → 转发到硬件串口
    }
}

void BleUartService::begin() {
    Serial.begin(currentBaud_);
    BLEDevice::init("Exlink");
    server_ = BLEDevice::createServer();
    server_->setCallbacks(this); // 静态回调转发回单例

    BLEService* service = server_->createService(SERVICE_UUID);
    txChar_ = service->createCharacteristic(CHARACTERISTIC_UUID_TX, BLECharacteristic::PROPERTY_NOTIFY);
    txChar_->addDescriptor(new BLE2902());
    rxChar_ = service->createCharacteristic(CHARACTERISTIC_UUID_RX, BLECharacteristic::PROPERTY_WRITE);
    rxChar_->setCallbacks(this);
    service->start();
    server_->getAdvertising()->start();
    Serial.println("BLE UART service started");
}

void BleUartService::setBaud(long baud) {
    if (baud == currentBaud_) return;
    Serial.end();
    Serial.begin(baud);
    currentBaud_ = baud;
}

void BleUartService::tick() {
    if (deviceConnected_ && Serial.available() > 0) {
        String line = Serial.readStringUntil('\n');
        txChar_->setValue((uint8_t*)line.c_str(), line.length());
        txChar_->notify();
        if (sink_) sink_(line.c_str());
        delay(100);
    }

    if (!deviceConnected_ && oldDeviceConnected_) {
        delay(500);
        server_->startAdvertising();
        Serial.println("start advertising");
        oldDeviceConnected_ = deviceConnected_;
    }
    if (deviceConnected_ && !oldDeviceConnected_) {
        oldDeviceConnected_ = deviceConnected_;
    }
}
