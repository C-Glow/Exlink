#pragma once
#include "app/app.h"
#include "domain/every.h"
#include "domain/ina_sample.h"

/**
 * @file ina.h
 * @brief INA226 功率计常驻服务。
 *
 * 只产出数值样本，不格式化字符串（格式化属 UI 决策，位于 domain::fmt）；
 * 采样与重试间隔用 domain::Every 表达，时钟由 tick(now_ms) 注入。
 */
namespace services {

class Ina : public BackgroundService {
public:
    void begin() override;
    void tick(uint32_t now_ms) override;

    /** @brief 最近一次采样结果；valid 为 false 表示尚无有效读数。 */
    const domain::InaSample& sample() const { return sample_; }
    /** @brief 开关周期采样；离开功率界面时关闭以省电。 */
    void set_sampling(bool on) { sampling_ = on; }
    /** @brief 传感器是否已就绪并产出过有效样本。 */
    bool ready() const { return sample_.valid; }

private:
    /** @brief 探测 INA226 并配置；未找到返回 false。 */
    bool probe();
    /** @brief 配置平均次数与转换时间。 */
    void configure(uint8_t dev);
    /** @brief 读取一次原始值并换算为样本。 */
    void read_once(uint32_t now_ms);

    domain::InaSample sample_{};
    bool sampling_ = true;
    bool bus_ok_ = false;
    uint8_t dev_ = 0;
    domain::Every probe_gate_{3000};    ///< 未探测到设备时的后台重试间隔
    domain::Every sample_gate_{100};    ///< 转换时间 8.2ms，100ms 采样一次足够
};

/** @brief 返回 INA226 服务单例。 */
Ina& ina();

} // namespace services
