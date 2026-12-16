/**
 * @file shim_wire.cpp
 * @brief Exlink PC 仿真的 Wire 全局实例。
 *
 * 固件的 Wire（触摸 + INA + 数字电位器共用）与 Wire1（I2C 扫描用另一组脚）
 * 指向同一张虚拟总线，因此扫描界面能看到全部板载器件。
 */
#include "Wire.h"

#include "sim_hw.h"

TwoWire Wire;
TwoWire Wire1;

namespace {
// 等价于 Arduino 核心在 setup 前构造 Wire；首次构造时把板载器件挂到总线上。
struct AttachOnce {
    AttachOnce() { sim::devices_attach(); }
};
AttachOnce g_attachOnce;
} // namespace
