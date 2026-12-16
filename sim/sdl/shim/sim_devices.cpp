/**
 * @file sim_devices.cpp
 * @brief Exlink PC 仿真的板载 I2C 器件模型。
 *
 * 三个器件按真实寄存器协议应答：MCP4017 (0x2F) 数字电位器决定数控电源输出；
 * INA226 (0x40) 功率计按当前电压/电流填寄存器；CST816T (0x15) 仅做地址应答，
 * 触摸输入来自 SDL 鼠标。
 *
 * INA226 库的探测流程是「写 RESET 到配置寄存器 → 回读配置寄存器」，回读必须为
 * 0x4127 才被识别，DIE ID 须为 0x2260；这两个值必须精确复现，否则读数无效。
 *
 * I2C 事务语义与 INA 库的 readWord/writeWord 对齐：写 1 字节设置寄存器指针，
 * 写 3 字节写寄存器（地址 + 2 字节大端数据），读 N 字节从当前指针读取。
 */
#include <cstring>

#include "sim_hw.h"

namespace sim {

namespace {

// ---------------------------- MCP4017 ----------------------------

class DigipotDevice : public I2CDevice {
public:
    void onWrite(const uint8_t* d, size_t n) override {
        if (n >= 1) {
            board_set_digipot(d[0]);
            log_line("[digipot] pos=0x%02X -> %.2fV", d[0], board_output_volts());
        }
    }
    void onRead(uint8_t* out, size_t n) override {
        for (size_t i = 0; i < n; i++) out[i] = 0;
    }
};

// ------------------------------ INA226 ------------------------------

class Ina226Device : public I2CDevice {
public:
    Ina226Device() { memset(regs_, 0, sizeof(regs_)); }

    void onWrite(const uint8_t* d, size_t n) override {
        if (n == 0) return;
        uint8_t reg = d[0];
        if (n == 1) {                 // 只写地址 = 设置寄存器指针
            ptr_ = reg;
            return;
        }
        if (n >= 3) {                 // 写寄存器
            uint16_t v = (uint16_t)((d[1] << 8) | d[2]);
            if (reg == 0x00 && (v & 0x8000)) {  // RESET 位：回到上电默认
                ptr_ = 0x00;
                reset_ = true;
                return;
            }
            regs_[reg] = v;
            ptr_       = reg;
        }
    }

    void onRead(uint8_t* out, size_t n) override {
        uint16_t w = value_of(ptr_);
        if (n >= 2) {
            out[0] = (uint8_t)(w >> 8);
            out[1] = (uint8_t)(w & 0xFF);
            for (size_t i = 2; i < n; i++) out[i] = 0;
        } else if (n == 1) {
            out[0] = (uint8_t)(w >> 8);
        }
    }

private:
    uint16_t value_of(uint8_t reg) {
        switch (reg) {
        case 0x00: return 0x4127;  // 配置寄存器：INA226 上电默认值，库靠它识别型号
        case 0x01:                 // 分流电压：raw = mV / 2.5µV
            return clamp_s16(board_load_amps() * 100000.0 / 250.0);
        case 0x02: {               // 总线电压：raw = V / 1.25mV
            double v = board_output_enabled() ? board_output_volts() : 0.0;
            double raw = v * 1000.0 / 1.25;
            if (raw > 65535) raw = 65535;
            return (uint16_t)raw;
        }
        case 0x03: {               // 功率：raw = V*I*25/current_LSB（近似）
            double p   = board_output_enabled() ? board_output_volts() * board_load_amps() : 0.0;
            double raw = p * 1000.0 * 25.0 / (10.0 / 32767.0) / 1000.0;
            if (raw > 65535) raw = 65535;
            return (uint16_t)raw;
        }
        case 0x04: {               // 电流：raw = I * 32767 / maxBusAmps(10)
            double a   = board_output_enabled() ? board_load_amps() : 0.0;
            double raw = a * 32767.0 / 10.0;
            return clamp_s16(raw);
        }
        case 0x05: return regs_[0x05];  // 校准寄存器：原样回读，由库自行计算
        case 0xFE: return 0x5449;       // 厂商 ID 'TI'
        case 0xFF: return 0x2260;       // DIE ID：INA226
        default:   return regs_[reg];
        }
    }

    static uint16_t clamp_s16(double v) {
        if (v > 32767) v = 32767;
        if (v < -32768) v = -32768;
        return (uint16_t)(int16_t)v;
    }

    uint16_t regs_[256];
    uint8_t  ptr_   = 0;
    bool     reset_ = false;
};

// ----------------------------- CST816T -----------------------------

class TouchDevice : public I2CDevice {
public:
    void onWrite(const uint8_t*, size_t) override {}
    void onRead(uint8_t* out, size_t n) override {
        // 仿真触摸不走 I2C，这里只保证地址应答；读到全 0 表示无触摸。
        for (size_t i = 0; i < n; i++) out[i] = 0;
    }
};

DigipotDevice g_digipot;
Ina226Device  g_ina;
TouchDevice   g_touch;
bool          g_attached = false;

} // namespace

void devices_attach() {
    if (g_attached) return;
    g_attached = true;
    i2c_attach(ADDR_DIGIPOT, &g_digipot);
    i2c_attach(ADDR_INA226, &g_ina);
    i2c_attach(ADDR_TOUCH, &g_touch);
}

} // namespace sim
