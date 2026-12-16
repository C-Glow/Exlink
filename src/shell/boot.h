#pragma once

/**
 * @file boot.h
 * @brief 开机动画。
 *
 * 独立于入口文件：外壳只负责初始化顺序，开机画面属于单独的 UI 职责。
 */
namespace shell {
namespace boot {

/** @brief 构建开机画面，2s 后进入主菜单。 */
void run();

} // namespace boot
} // namespace shell
