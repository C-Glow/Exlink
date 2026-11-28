#pragma once

/**
 * 开机动画。
 * 从 main.cpp 搬出来：外壳只保留"初始化顺序"这一件事，画面构造属于外壳的
 * 一个独立职责，混在 main 里会让入口文件看不出主循环的形状。
 */
namespace shell {
namespace boot {

/** 一次性：构建开机画面，2s 闸门结束后导航到主菜单。 */
void run();

} // namespace boot
} // namespace shell
