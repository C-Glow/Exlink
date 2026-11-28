#pragma once

#include <stdint.h>

/**
 * 独立 I2C 总线扫描（I2C SCAN 界面用）。
 *
 * 与 hal::i2c_bus 不是同一条总线：扫描口是板子侧面的排针（SDA=GPIO7 / SCL=GPIO6），
 * 用来探外部器件；触摸与 INA226 用的那条（18/21）不参与。
 * 所以这里不用 hal::i2c_bus，而是自己持有第二路 TwoWire。
 */
namespace drivers {
namespace i2c_scanner {

/** 配置扫描总线。重复调用是幂等的（同参数重复 begin 不改配置）。 */
void begin();

/**
 * 探测单个地址。
 * 返回 true 表示有器件应答；err 带回 Wire 的原始错误码（0=ACK，4=其它错误）。
 */
bool probe(uint8_t addr, uint8_t* err);

} // namespace i2c_scanner
} // namespace drivers
