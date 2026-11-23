#pragma once
/**
 * Exlink PC 仿真 —— 布局检查器接口
 */
namespace layout_check {

/**
 * 检查当前屏幕的控件布局。
 * 输出三类问题到 stdout（[LAYOUT] 前缀）：
 *   OUTSIDE  控件超出父容器或屏幕
 *   OVERLAP  同级控件矩形相交
 *   TOPBAR   控件与顶栏（y=0..26）相交，会被标题栏遮住
 * @return 问题总数（0 = 无问题）
 */
int run(const char* screenName);

} // namespace layout_check
