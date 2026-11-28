#pragma once
#include <cstdint>

/**
 * MCP4017 数字电位器（I2C @ 0x2F），单字节写即设定抽头。
 *
 * 器件只可写不可读，所以"当前值"只能由软件记着。记在这里而不是 App 里，
 * 是为了让预设按钮与 +/- 走同一条写路径 —— 原实现里预设直接写器件、
 * 不更新 App 侧记录，点过 5V 预设再按 + 会写出错位值。
 */
namespace drivers {
namespace digipot {

/** 写器件并同步软件记录值。成功返回 true。 */
bool write(uint8_t value);

/** 只读软件记录值，不碰器件。 */
uint8_t value();

} // namespace digipot
} // namespace drivers
