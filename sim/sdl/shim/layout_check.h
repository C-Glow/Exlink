#pragma once
/**
 * @file layout_check.h
 * @brief Exlink PC 仿真的 LVGL 布局检查器。
 */
namespace layout_check {

/**
 * @brief 检查当前屏幕的控件布局，以 `[LAYOUT]` 前缀向 stdout 报告问题。
 *
 * 问题类型：`OUTSIDE` 超出父容器或屏幕、`OVERLAP` 同级控件矩形相交、
 * `TOPBAR` 与顶栏（y=0..26）相交。
 * @param screenName 屏幕名称，仅用于日志标识。
 * @return 问题总数，0 表示无问题。
 */
int run(const char* screenName);

} // namespace layout_check
