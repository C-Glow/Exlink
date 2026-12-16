#pragma once
#include <cstdint>

/**
 * @file digipot.h
 * @brief MCP4017 数字电位器驱动（I2C @ 0x2F），单字节写即设定抽头。
 *
 * 器件只可写不可读，当前值由驱动软件记录；所有写入走同一路径，
 * 保证预设与增减操作得到一致的记录值。
 */
namespace drivers {
namespace digipot {

/** @brief 写入器件并同步软件记录值；@return 成功返回 true。 */
bool write(uint8_t value);

/** @brief 读取软件记录值，不访问器件。 */
uint8_t value();

} // namespace digipot
} // namespace drivers
