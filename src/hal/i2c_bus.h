#pragma once

/**
 * @file i2c_bus.h
 * @brief 共享 I2C 总线初始化（触摸、INA226、MCP4017 共用 SDA18/SCL21）。
 *
 * 总线配置集中在此处并在所有器件初始化之前调用，避免各驱动先后调用
 * Wire.begin() 覆盖彼此的引脚或时钟配置。
 */
namespace hal {
namespace i2c_bus {

/** @brief 初始化总线；幂等，重复调用不重复配置。 */
void ensure();

} // namespace i2c_bus
} // namespace hal
