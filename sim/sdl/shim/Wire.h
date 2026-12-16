#pragma once
/**
 * @file Wire.h
 * @brief Exlink PC 仿真的 Wire（I2C）替身。
 *
 * 将 Arduino Wire 接口转接到 sim::i2c_* 虚拟总线，覆盖 INA 库与 App 使用的调用。
 */
#include <Arduino.h>
#include <vector>
#include "sim_hw.h"

/** @brief 挂载到 sim::i2c_* 虚拟总线的 TwoWire 替身。 */
class TwoWire {
public:
    explicit TwoWire(uint8_t bus = 0) : bus_(bus) {}

    bool begin() { return true; }
    bool begin(int, int) { return true; }
    bool begin(int, int, uint32_t) { return true; }
    void end() {}
    void setClock(uint32_t) {}
    void setTimeOut(uint16_t) {}

    void beginTransmission(uint8_t addr) {
        addr_ = addr;
        tx_.clear();
        // 先探测一次，让扫描逻辑看到 NACK。
        probeErr_ = sim::i2c_probe(addr);
    }

    size_t write(uint8_t v) { tx_.push_back(v); return 1; }
    size_t write(const uint8_t* p, size_t n) {
        for (size_t i = 0; i < n; i++) tx_.push_back(p[i]);
        return n;
    }
    size_t write(int v) { tx_.push_back((uint8_t)v); return 1; }

    uint8_t endTransmission(bool stop = true) {
        (void)stop;
        if (probeErr_ != 0) return probeErr_;
        return sim::i2c_write(addr_, tx_.data(), tx_.size());
    }

    uint8_t requestFrom(uint8_t addr, uint8_t n) {
        rx_.assign(n, 0);
        sim::i2c_read(addr, rx_.data(), n);
        rxPos_ = 0;
        return (uint8_t)rx_.size();
    }
    uint8_t requestFrom(int addr, int n) { return requestFrom((uint8_t)addr, (uint8_t)n); }

    int available() { return (int)rx_.size() - (int)rxPos_; }
    int read() { return rxPos_ < rx_.size() ? rx_[rxPos_++] : -1; }
    int peek() { return rxPos_ < rx_.size() ? rx_[rxPos_] : -1; }

private:
    uint8_t bus_;
    uint8_t addr_ = 0;
    uint8_t probeErr_ = 2;
    std::vector<uint8_t> tx_;
    std::vector<uint8_t> rx_;
    size_t rxPos_ = 0;
};

extern TwoWire Wire;
extern TwoWire Wire1;
