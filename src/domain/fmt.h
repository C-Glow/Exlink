#pragma once
#include <cstddef>

/**
 * 数值 → 展示文本。
 *
 * 现状格式化在 ina_service 里做（`v > 10 ? "%0.2f" : "%0.3f"`），于是"显示几位
 * 小数"这条 UI 决策落在服务层。搬到 domain 后服务只产出数值，App 决定怎么显示。
 *
 * 一律不用 %f 之外的浮点格式化扩展（newlib 的 %f 已经够重，别再加 %e）。
 */
namespace domain {

/** >10 用 2 位小数（11.05V 这种量级不需要第三位），否则 3 位。 */
void format_volts(char* out, size_t cap, float v);
void format_amps(char* out, size_t cap, float a);
void format_watts(char* out, size_t cap, float w);
void format_mah(char* out, size_t cap, float mah);

} // namespace domain
