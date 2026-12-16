#pragma once

#include <stdint.h>

/**
 * @file i2c_scanner.h
 * @brief 独立 I2C 总线扫描驱动（供 I2C SCAN 界面使用）。
 *
 * 扫描口为板侧排针（SDA=GPIO7 / SCL=GPIO6），与触摸、INA226 共用的
 * hal::i2c_bus（18/21）不是同一条总线，因此这里持有独立的 TwoWire。
 */
namespace drivers {
namespace i2c_scanner {

/** @brief 配置扫描总线；幂等，重复调用不改变配置。 */
void begin();

/**
 * @brief 探测单个 7 位地址。
 * @param addr 目标地址。
 * @param err 返回 Wire 原始错误码（0=ACK，4=其它错误）。
 * @return 有器件应答返回 true。
 */
bool probe(uint8_t addr, uint8_t* err);

} // namespace i2c_scanner
} // namespace drivers
