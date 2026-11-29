#include "services/ina.h"

#include <Arduino.h>

/* 用尖括号而不是引号：引号形式会先在本文件所在目录找，而 Windows 文件系统
 * 大小写不敏感，`INA.h` 会命中同目录下的 `ina.h`（本服务自己的头），
 * 于是库头根本没被包含，报 INA_Class 未定义。尖括号跳过当前目录。 */
#include <INA.h>
#include "domain/fmt.h"
#include "domain/ina_convert.h"
#include "hal/i2c_bus.h"
#include "hal/log.h"

namespace services {
namespace {

INA_Class g_ina;
/* 未接线时 probe() 每 3s 跑一次，只在首次失败时提醒，避免串口被重试刷满。 */
bool g_absent_logged = false;
/* 首次拿到有效读数打印一次实测值：链路是否真的通，看这三个数比看"ready"实在。 */
bool g_first_read_logged = false;

} // namespace

Ina& ina() {
    static Ina svc;
    return svc;
}

void Ina::begin() {
    sample_.valid = false;
    /* 幂等：外壳已经先调过，这里再调一次只是保证单独测这个服务时也能工作。 */
    hal::i2c_bus::ensure();
    bus_ok_ = true;
    /* 只探测一次，不在 begin 里阻塞：没接传感器时也要让开机动画先跑起来
     * （原实现在这里 while(true) 等设备，拔掉 INA 就永远黑屏）。 */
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
    /* 8244 ≈ 8.2ms 转换时间：这是传感器能力上限，采更勤只会重复读到同一个值。 */
    g_ina.setBusConversion(8244, dev);
    g_ina.setShuntConversion(8244, dev);
}

void Ina::tick(uint32_t now_ms) {
    if (!sample_.valid) {
        if (!probe_gate_.due(now_ms)) return;
        if (!probe()) return;   // 还没探到，等下一个 3s 窗口
    }
    if (!sampling_) return;
    if (!sample_gate_.due(now_ms)) return;
    read_once(now_ms);
}

void Ina::read_once(uint32_t now_ms) {
    domain::InaRaw raw;
    raw.bus_mv = (uint32_t)g_ina.getBusMilliVolts(dev_);
    /* getBusMicroAmps 返回微安。库按 maxBusAmps(10A) 算 current_LSB，
     * 而本机实测分流后量程比标称大 5 倍，除以 5 才与旧固件的读数对齐
     * —— 数值不改，只把除法的位置从"显示前"挪到"换算前"。 */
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
