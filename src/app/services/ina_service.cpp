#include "ina_service.h"
#include "INA.h"
#include "Wire.h"
#include "hal/pins.h"

namespace hal_pins = hal::pins;

static INA_Class INA;

InaService& ina_service() {
    static InaService svc;
    return svc;
}

void InaService::begin() {
    data_.valid = false;
    Wire.begin(hal_pins::INA_SDA, hal_pins::INA_SCL);
    i2cReady_ = true;
    // 只探测一次，不再阻塞启动：没找到就交给 tick() 后台重试，
    // 保证 UI/开机动画先跑起来（原 while(true) 会把画面永远卡黑）。
    probe();
}

bool InaService::probe() {
    if (!i2cReady_) return false;
    uint8_t found = INA.begin(10, 10000);
    for (uint8_t i = 0; i < found; i++) {
        const char* nm = INA.getDeviceName(i);
        if (nm && strcmp(nm, "INA226") == 0) {
            dev_ = i;
            initSensor();
            data_.valid = true;
            Serial.println("INA226 ready");
            return true;
        }
    }
    data_.valid = false;
    return false;
}

void InaService::initSensor() {
    INA.reset(dev_);
    INA.setAveraging(4, dev_);
    INA.setBusConversion(8244, dev_);
    INA.setShuntConversion(8244, dev_);
}

void InaService::tick() {
    if (!data_.valid) {
        // 每 3s 后台重试一次；探到就接着测，探不到不影响界面
        uint32_t now = millis();
        if (now - lastProbeMs_ >= 3000) {
            lastProbeMs_ = now;
            if (!probe()) return;
        } else {
            return;
        }
    }
    if (!sampling_) return;

    /* 采样节流：INA226 的转换时间本身就是 8.2ms（固件 setBusConversion(8244)），
     * 60Hz 读取拿到的多半是同一个值；而且每次采样是 3 次 I2C 事务 ≈ 0.3ms，
     * 每帧都做会白白吃掉帧预算。按 100ms 采一次即可。 */
    uint32_t now = millis();
    if (now - lastSampleMs_ < kSampleIntervalMs) return;
    lastSampleMs_ = now;

    sample();
}

void InaService::sample() {
    uint64_t vol = INA.getBusMilliVolts(dev_);
    int64_t cur = INA.getBusMicroAmps(dev_) / 5000;
    if (cur > 20 * 1000) cur = 0;

    double v = vol / 1000.0;
    double a = cur / 1000.0;
    double w = v * a;

    snprintf(data_.voltage, sizeof(data_.voltage), v > 10 ? "%0.2f" : "%0.3f", v);
    snprintf(data_.current, sizeof(data_.current), a > 10 ? "%0.2f" : "%0.3f", a);
    snprintf(data_.power,   sizeof(data_.power),   w > 10 ? "%0.2f" : "%0.3f", w);

    mahAcc_ += cur;
    snprintf(data_.mAh, sizeof(data_.mAh), "%0.3f", mahAcc_ / (60 * 60) / 1000.0);
}
