#pragma once
#include <cstdint>

/**
 * @file keys.h
 * @brief 三向按键（右/左/按下）驱动。
 *
 * scan(now_ms) 将去抖与长按判定做成可测的纯状态机，独立于 LVGL 读回调。
 */
namespace drivers {
namespace keys {

/** @brief 按键状态。 */
enum class Key : uint8_t { NONE, RIGHT, LEFT, PUSH };

/** @brief 初始化按键 GPIO。 */
void init();

/**
 * @brief 非阻塞扫描按键。
 * @param now_ms 当前毫秒时间戳。
 * @return 本次按键状态；长按 PUSH 到阈值后只返回一次 PUSH，长按事件由
 *         long_pressed() 读取。
 */
Key scan(uint32_t now_ms);

/** @brief 本次 scan 是否检测到长按 PUSH 到达阈值（读后自动复位）。 */
bool long_pressed();

} // namespace keys
} // namespace drivers
