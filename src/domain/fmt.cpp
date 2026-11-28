#include "domain/fmt.h"

#include <stdio.h>

namespace domain {
namespace {

/* 三个量共用同一条"大数两位、小数三位"的规则：屏上宽度固定，
 * 位数一变整行数字就左右跳，看起来像在抖。 */
void format_auto(char* out, size_t cap, float v) {
    if (!out || cap == 0) return;
    snprintf(out, cap, (v > 10.0f || v < -10.0f) ? "%.2f" : "%.3f", (double)v);
}

} // namespace

void format_volts(char* out, size_t cap, float v) { format_auto(out, cap, v); }
void format_amps(char* out, size_t cap, float a)  { format_auto(out, cap, a); }
void format_watts(char* out, size_t cap, float w) { format_auto(out, cap, w); }

void format_mah(char* out, size_t cap, float mah) {
    if (!out || cap == 0) return;
    /* 电荷量级跨度大（0.001 mAh 到几百），固定三位小数够用且不跳宽。 */
    snprintf(out, cap, "%.3f", (double)mah);
}

} // namespace domain
