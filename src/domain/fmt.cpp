#include "domain/fmt.h"

#include <stdio.h>

namespace domain {
namespace {

// 屏上宽度固定，大数用 2 位、小数用 3 位，避免位数变化导致数字左右跳动。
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
    // 固定 3 位小数，兼顾 0.001 mAh 到数百 mAh 的量级且不跳宽。
    snprintf(out, cap, "%.3f", (double)mah);
}

} // namespace domain
