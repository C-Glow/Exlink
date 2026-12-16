#include "services/ina.h"

#include <Arduino.h>

// 必须用尖括号：Windows 大小写不敏感，引号会命中同目录的 ina.h，而不是 INA 库头。
#include <INA.h>
#include "domain/fmt.h"
#include "domain/ina_convert.h"
#include "hal/i2c_bus.h"
#include "hal/log.h"

namespace services {
namespace {

INA_Class g_ina;
// 未接线时 probe() 每 3s 重试一次，只在首次失败时告警，避免日志被重试刷满。
bool g_absent_logged = false;
// 首次拿到有效读数打印一次实测值，用于确认通信链路真正通畅。
bool g_first_read_logged = false;

} // namespace

Ina& ina() {
    static Ina svc;
    return svc;
}

void Ina::begin() {
    sample_.valid = false;
    // ensure() 幂等：外壳已先调用，这里再调用一次保证单独运行该服务时也可用。
    hal::i2c_bus::ensure();
    bus_ok_ = true;
    // 只探测一次且不阻塞等待，避免未接传感器时卡死开机流程。
    probe();
}

bool Ina::probe() {
    if (!bus_ok_) return false;
    uint8_t found = g_ina.begin(10, 10000);
    for (uint8_t i = 0; i < found; i++) {
        const char* nm = g_ina.getDeviceName(i);
        if (nm && strcmp(nm, "INA226") == 0) {
            dev_ = i;
            configure(dev_);
            sample_.valid = true;
            g_absent_logged = false;
            hal::log::info("INA", "INA226 ready");
            return true;
        }
    }
    sample_.valid = false;
    if (!g_absent_logged) {
        hal::log::warn("INA", "INA226 not found, retry every 3s");
        g_absent_logged = true;
    }
    return false;
}

void Ina::configure(uint8_t dev) {
    g_ina.reset(dev);
    g_ina.setAveraging(4, dev);
    // 8244 约对应 8.2ms 转换时间，已是传感器上限，更频繁读取只会得到同一个值。
    g_ina.setBusConversion(8244, dev);
    g_ina.setShuntConversion(8244, dev);
}

void Ina::tick(uint32_t now_ms) {
    if (!sample_.valid) {
        if (!probe_gate_.due(now_ms)) return;
        if (!probe()) return;   // 未探测到设备，等待下一个 3s 重试窗口
    }
    if (!sampling_) return;
    if (!sample_gate_.due(now_ms)) return;
    read_once(now_ms);
}

void Ina::read_once(uint32_t now_ms) {
    domain::InaRaw raw;
    raw.bus_mv = (uint32_t)g_ina.getBusMilliVolts(dev_);
    // getBusMicroAmps 返回微安；本机分流后的实际量程是库按 10A 标称计算的 5 倍，需除以 5 校正。
    raw.shunt_ua = (int64_t)g_ina.getBusMicroAmps(dev_) / 5;

    sample_ = domain::convert(raw, now_ms, sample_.stamp_ms, sample_.charge_mah);

    if (!g_first_read_logged && sample_.valid) {
        g_first_read_logged = true;
        char volts[12], amps[12], watts[12];
        domain::format_volts(volts, sizeof(volts), sample_.volts);
        domain::format_amps(amps, sizeof(amps), sample_.amps);
        domain::format_watts(watts, sizeof(watts), sample_.watts);
        hal::log::info("INA", "first read %sV %sA %sW", volts, amps, watts);
    }
}

} // namespace services
