#include "drivers/i2c_scanner.h"

#include <Arduino.h>
#include <Wire.h>

#include "hal/pins.h"

namespace drivers {
namespace i2c_scanner {

void begin() {
    /* 每轮扫描前都调一次：原实现在循环体里调，是为了让从"总线被别处重配"
     * 的状态里恢复。同参数重复 begin 不改配置，保留这个防御。 */
    Wire1.begin(hal::pins::I2C_SCAN_SDA, hal::pins::I2C_SCAN_SCL);
}

bool probe(uint8_t addr, uint8_t* err) {
    Wire1.beginTransmission(addr);
    const uint8_t e = Wire1.endTransmission();
    if (err) *err = e;
    return e == 0;
}

} // namespace i2c_scanner
} // namespace drivers
