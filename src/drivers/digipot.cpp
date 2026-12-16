#include "drivers/digipot.h"

#include <Arduino.h>
#include <Wire.h>

#include "hal/log.h"

namespace drivers {
namespace digipot {
namespace {

constexpr uint8_t kAddr = 0x2F;
// 器件不可读，软件记录初值必须与上电实际抽头一致（5V 档 0x2C），
// 否则首次加减基于错误档位，会出现 5V 直接跳到 11V/3.3V 的跳变。
uint8_t g_value = 0x2C;
// 写失败只在状态翻转时告警，避免连续操作刷屏。
bool g_fail_logged = false;

} // namespace

bool write(uint8_t value) {
    Wire.beginTransmission(kAddr);
    Wire.write(value);
    // 仅写成功后更新记录，否则软件记录与器件输出会永久错位。
    const uint8_t err = Wire.endTransmission();
    if (err != 0) {
        if (!g_fail_logged) {
            hal::log::warn("POT", "write 0x%02X failed, err=%u", static_cast<unsigned>(value),
                           static_cast<unsigned>(err));
            g_fail_logged = true;
        }
        return false;
    }
    if (g_fail_logged) {
        hal::log::info("POT", "write recovered, value=0x%02X", static_cast<unsigned>(value));
        g_fail_logged = false;
    }
    g_value = value;
    return true;
}

uint8_t value() { return g_value; }

} // namespace digipot
} // namespace drivers
