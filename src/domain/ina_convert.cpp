#include "domain/ina_convert.h"

#include "domain/units.h"

namespace domain {

InaSample convert(const InaRaw& raw, uint32_t now_ms, uint32_t prev_ms,
                  float prev_charge_mah) {
    InaSample s;
    int64_t ua = raw.shunt_ua;
    if (ua > kOverCurrentUa) ua = 0;   // 饱和区读数是噪声，不是大电流

    s.volts  = milli_volts_to_volts(raw.bus_mv);
    s.amps   = micro_amps_to_amps(ua);
    s.watts  = watts(s.volts, s.amps);
    s.valid  = true;
    s.stamp_ms = now_ms;

    /* dt 只在两次采样之间有效：prev_ms == 0 或时间倒流（millis 溢出回绕）
     * 时按 0 累加，宁可少记也不要记出一段负电荷。 */
    uint32_t dt_ms = (prev_ms != 0 && now_ms > prev_ms) ? (now_ms - prev_ms) : 0;
    float mah = prev_charge_mah + s.amps * ((float)dt_ms / 3600000.0f) * 1000.0f;
    s.charge_mah = mah;
    return s;
}

} // namespace domain
