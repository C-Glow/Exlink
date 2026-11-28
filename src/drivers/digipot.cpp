#include "drivers/digipot.h"

#include <Arduino.h>
#include <Wire.h>

namespace drivers {
namespace digipot {
namespace {

constexpr uint8_t kAddr = 0x2F;
/* 上电初值与旧 App 成员 potValue_ 一致（0x10）：器件本身不可读，
 * 第一次 +/- 必须从同一个基准算起，否则开机第一次按 + 会跳到 0x01。 */
uint8_t g_value = 0x10;

} // namespace

bool write(uint8_t value) {
    Wire.beginTransmission(kAddr);
    Wire.write(value);
    /* 记录值只在写成功后更新：写失败还改记录，软件认知会和器件实际输出
     * 永久错位，之后的 +/- 就一路偏下去。 */
    if (Wire.endTransmission() != 0) return false;
    g_value = value;
    return true;
}

uint8_t value() { return g_value; }

} // namespace digipot
} // namespace drivers
