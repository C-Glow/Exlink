#pragma once
#include "app/app.h"

/**
 * INA226 功率计常驻服务。
 *
 * 原 ina266_task（flag 轮询）改为每帧 tick 采样。
 * 测量结果以字符串形式供 App 读取；App 离开功率计界面时采样继续。
 *
 * 性能：采样不是每帧都做。
 *   INA226 的一次读取 = 1 次 I2C 写(寄存器地址) + 1 次 I2C 读(2 字节)，
 *   在 400kHz 下约 0.1ms；电压/电流/功率三个量就是 3 次 ≈ 0.3ms。
 *   每帧都做会白白吃掉预算，而且 INA226 的转换时间本身就是 8.2ms
 *   （固件里 setBusConversion(8244)），60Hz 读取拿到的多半是同一个值。
 *   因此按 100ms 采样一次，既符合传感器实际能力，也把开销降到 1/6。
 */
struct InaData {
    char voltage[12]; // V
    char current[12]; // A
    char power[12];   // W
    char mAh[16];     // 累计电荷
    bool valid;       // INA 是否已找到
};

class InaService : public BackgroundService {
public:
    void begin() override;              // I2C 初始化 + 首次探测（不阻塞启动）
    void tick() override;               // 未上线时定期重试；上线后按间隔采样 + 格式化

    const InaData& data() const { return data_; }
    void setSampling(bool on) { sampling_ = on; } // 功率计 App 关闭时可停采样省电

private:
    bool probe();                       // 扫描一次 INA226，找到就配置并返回 true
    void initSensor();                  // 对已找到的 dev_ 做配置
    void sample();                      // 读一次电压/电流/功率并格式化

    InaData data_{};
    bool sampling_ = true;
    bool i2cReady_ = false;
    uint8_t dev_ = 0;
    uint32_t lastProbeMs_ = 0;          // 上次探测时间（非阻塞重试节流）
    uint32_t lastSampleMs_ = 0;         // 上次采样时间（采样节流）
    int64_t mahAcc_ = 0;                // 原 mAH

    /* 采样间隔：INA226 的转换时间是 8.2ms，100ms 采样足够，
     * 且把每帧的 I2C 开销降到 1/6。 */
    static constexpr uint32_t kSampleIntervalMs = 100;
};

InaService& ina_service();
