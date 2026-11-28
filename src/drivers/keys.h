#pragma once
#include <cstdint>

/**
 * 三向按键（右/左/按下）驱动。
 *
 * 从 hal/display.cpp 的 keypad_read_cb 抽出来。抽出的关键收益是**去抖与长按
 * 判定变成可测的纯状态机**（scan 接收 now_ms），而不是藏在 LVGL 的读回调里
 * 摸不到 —— 原来那三条"手势误判"的修复注释只能靠人手试。
 */
namespace drivers {
namespace keys {

enum class Key : uint8_t { NONE, RIGHT, LEFT, PUSH };

void init();

/**
 * 非阻塞扫描。
 * @return 本次的按键状态；长按 PUSH 到点后只返回一次 PUSH（内部 long_sent 防重复）。
 *         长按事件本身用 long_pressed() 取，避免调用方自己算时间差。
 */
Key scan(uint32_t now_ms);

/** 本次 scan 是否检测到"长按 PUSH 到达阈值"（读后自动复位）。 */
bool long_pressed();

} // namespace keys
} // namespace drivers
