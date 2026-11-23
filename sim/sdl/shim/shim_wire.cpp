/**
 * Exlink PC 仿真 —— Wire 全局实例
 *
 * 固件的 Wire（触摸 + INA + 数字电位器共用）与 Wire1（I2C 扫描用另一组脚）都指向
 * 同一张虚拟总线：扫描界面因此能看到全部板载器件。
 */
#include "Wire.h"

#include "sim_hw.h"

TwoWire Wire;
TwoWire Wire1;

/* Arduino 核心在 setup 之前会自动构造 Wire，这里只需要保证
 * 首次访问时把板载器件挂到总线上。 */
namespace {
struct AttachOnce {
    AttachOnce() { sim::devices_attach(); }
};
AttachOnce g_attachOnce;
} // namespace
