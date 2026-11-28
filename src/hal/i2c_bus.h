#pragma once

/**
 * I2C 总线（触摸 CST816T、INA226、MCP4017 共用 SDA18/SCL21）。
 *
 * 为什么要有它：三个器件各自在自己 init 里调 Wire.begin()，谁先谁后决定了
 * 总线的最终配置；一旦某个 init 用了不同的时钟或引脚，前面配好的就被覆盖，
 * 表现为"单独测都好、装在一起就时好时坏"。
 * 收成一次显式初始化，顺序由外壳指定（见 shell::wiring）。
 *
 * 注意 CST816T 的库在 begin() 内部仍会调 Wire.begin(sda, scl) —— 那是第三方
 * 库的行为，改不了；用同一组引脚重复 begin 不会改配置，所以这里仍作为
 * 唯一的"配置点"，只保证调用时机在所有器件 init 之前。
 */
namespace hal {
namespace i2c_bus {

/** 幂等：重复调用不重复配置。 */
void ensure();

} // namespace i2c_bus
} // namespace hal
