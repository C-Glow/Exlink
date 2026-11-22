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
    while (true) {
        uint8_t found = INA.begin(10, 10000);
        for (uint8_t i = 0; i < found; i++) {
            if (strcmp(INA.getDeviceName(i), "INA226") == 0) {
                dev_ = i;
                INA.reset(dev_);
                INA.setAveraging(4, dev_);
                INA.setBusConversion(8244, dev_);
                INA.setShuntConversion(8244, dev_);
                data_.valid = true;
                Serial.println("INA226 ready");
                return;
            }
        }
        Serial.println("No INA found. Retrying in 5s...");
        delay(5000);
    }
}

void InaService::tick() {
    if (!data_.valid || !sampling_) return;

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
