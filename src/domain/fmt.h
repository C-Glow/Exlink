#pragma once
#include <cstddef>

/**
 * @file fmt.h
 * @brief 数值到展示文本的格式化函数。
 *
 * 显示精度由本模块统一决定，服务层只产出数值。
 * 仅使用 newlib 的 %f，不引入 %e 等更重的浮点格式。
 */
namespace domain {

/**
 * @brief 格式化电压：绝对值大于 10 时保留 2 位小数，否则 3 位。
 * @param out 输出缓冲区。
 * @param cap 缓冲区容量（字节）。
 * @param v 电压（V）。
 */
void format_volts(char* out, size_t cap, float v);
/**
 * @brief 格式化电流：绝对值大于 10 时保留 2 位小数，否则 3 位。
 * @param out 输出缓冲区。
 * @param cap 缓冲区容量（字节）。
 * @param a 电流（A）。
 */
void format_amps(char* out, size_t cap, float a);
/**
 * @brief 格式化功率：绝对值大于 10 时保留 2 位小数，否则 3 位。
 * @param out 输出缓冲区。
 * @param cap 缓冲区容量（字节）。
 * @param w 功率（W）。
 */
void format_watts(char* out, size_t cap, float w);
/**
 * @brief 格式化电荷量，固定保留 3 位小数。
 * @param out 输出缓冲区。
 * @param cap 缓冲区容量（字节）。
 * @param mah 电荷量（mAh）。
 */
void format_mah(char* out, size_t cap, float mah);

} // namespace domain
