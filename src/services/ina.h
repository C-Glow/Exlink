#pragma once
#include "app/app.h"
#include "domain/every.h"
#include "domain/ina_sample.h"

/**
 * INA226 功率计常驻服务。
 *
 * 与现状 ina_service 的区别：只产出数值样本，不再格式化字符串
 * （格式化属 UI 决策，搬到 domain::fmt）；采样间隔与重试间隔用
 * domain::Every 表达，时钟从 tick(now_ms) 进来而不是内部调 millis()。
 */
namespace services {

class Ina : public BackgroundService {
public:
    void begin() override;
    void tick(uint32_t now_ms) override;

    const domain::InaSample& sample() const { return sample_; }
    void set_sampling(bool on) { sampling_ = on; }
    bool ready() const { return sample_.valid; }

private:
    bool probe();
    void configure(uint8_t dev);
    void read_once(uint32_t now_ms);

    domain::InaSample sample_{};
    bool sampling_ = true;
    bool bus_ok_ = false;
    uint8_t dev_ = 0;
    domain::Every probe_gate_{3000};    // 没探到设备时的后台重试间隔
    domain::Every sample_gate_{100};    // INA226 转换时间 8.2ms，100ms 采一次足够
};

Ina& ina();

} // namespace services
