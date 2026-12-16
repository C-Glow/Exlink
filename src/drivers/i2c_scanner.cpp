#include "drivers/i2c_scanner.h"

#include <Arduino.h>
#include <Wire.h>

#include "hal/pins.h"

namespace drivers {
namespace i2c_scanner {

void begin() {
    // 同参数重复 begin 幂等，可在总线被别处重配后恢复配置。
    Wire1.begin(hal::pins::I2C_SCAN_SDA, hal::pins::I2C_SCAN_SCL);
    // 总线异常时 endTransmission 默认可能阻塞 50ms；扫描放在主循环里，必须限时。
    Wire1.setTimeOut(10);
}

bool probe(uint8_t addr, uint8_t* err) {
    Wire1.beginTransmission(addr);
    const uint8_t e = Wire1.endTransmission();
    if (err) *err = e;
    return e == 0;
}

} // namespace i2c_scanner
} // namespace drivers
