#pragma once
#include "app/app.h"

/**
 * INA226 功率计常驻服务。
 * 原 ina266_task（flag 轮询）改为每帧 tick 采样。
 * 测量结果以字符串形式供 App 读取；App 离开功率计界面时采样继续。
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
    void begin() override;              // I2C 扫描 + 等待 INA226 上线（阻塞重试）
    void tick() override;               // 采样 + 格式化

    const InaData& data() const { return data_; }
    void setSampling(bool on) { sampling_ = on; } // 功率计 App 关闭时可停采样省电

private:
    InaData data_{};
    bool sampling_ = true;
    uint8_t dev_ = 0;
    int64_t mahAcc_ = 0; // 原 mAH
};

InaService& ina_service();
